/* Webcamoid, camera capture application.
 * Copyright (C) 2016  Gonzalo Exequiel Pedone
 *
 * Webcamoid is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Webcamoid is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Webcamoid. If not, see <http://www.gnu.org/licenses/>.
 *
 * Web-Site: http://webcamoid.github.io/
 */

#include <QApplication>
#include <QFileInfo>
#include <QFuture>
#include <QMutex>
#include <QMutexLocker>
#include <QScreen>
#include <QThreadPool>
#include <QWaitCondition>
#include <QWaitCondition>
#include <QtConcurrent>
#include <ak.h>
#include <akcaps.h>

extern "C"
{
    #include <libavcodec/avcodec.h>

#ifdef HAVE_LIBAVDEVICE
    #include <libavdevice/avdevice.h>
#endif
}

#include "mediasourceffmpeg.h"
#include "audiostream.h"
#include "clock.h"
#include "subtitlestream.h"
#include "videostream.h"

using FormatContextPtr = QSharedPointer<AVFormatContext>;
using AbstractStreamPtr = QSharedPointer<AbstractStream>;
using AvMediaTypeAkMap = QMap<AVMediaType, AkCaps::CapsType>;

struct MediaSourceType
{
    AVMediaType ffType;
    AkCaps::CapsType akType;

    static inline const MediaSourceType *byFF(AVMediaType ffType);
    static inline const MediaSourceType *byAk(AkCaps::CapsType akType);
};

static const MediaSourceType multiSourceMediaTypeTable[] {
    {AVMEDIA_TYPE_VIDEO   , AkCaps::CapsVideo   },
    {AVMEDIA_TYPE_AUDIO   , AkCaps::CapsAudio   },
    {AVMEDIA_TYPE_SUBTITLE, AkCaps::CapsSubtitle},
    {AVMEDIA_TYPE_UNKNOWN , AkCaps::CapsUnknown },
};

const MediaSourceType *MediaSourceType::byFF(AVMediaType ffType)
{
    auto type = multiSourceMediaTypeTable;

    for (; type->akType != AkCaps::CapsUnknown; type++)
        if (type->ffType == ffType)
            return type;

    return type;
}

const MediaSourceType *MediaSourceType::byAk(AkCaps::CapsType akType)
{
    auto type = multiSourceMediaTypeTable;

    for (; type->akType != AkCaps::CapsUnknown; type++)
        if (type->akType == akType)
            return type;

    return type;
}

class MediaSourceFFmpegGlobal
{
    public:
        std::atomic<bool> m_isInitialized {false};

        MediaSourceFFmpegGlobal();
        ~MediaSourceFFmpegGlobal();

        void init();
};

Q_GLOBAL_STATIC(MediaSourceFFmpegGlobal, mediaSourceFFmpegGlobal)

class MediaSourceFFmpegPrivate
{
    public:
        MediaSourceFFmpeg *self;
        QString m_media;
        QList<int> m_streams;
        FormatContextPtr m_inputContext;
        qint64 m_maxPacketQueueSize {15 * 1024 * 1024};
        QThreadPool m_threadPool;
        QMutex m_dataMutex;
        QWaitCondition m_packetQueueNotFull;
        QWaitCondition m_packetQueueEmpty;
        QMap<int, AbstractStreamPtr> m_streamsMap;
        Clock m_globalClock;
        qreal m_curClockTime {0.0};
        AkElement::ElementState m_state {AkElement::ElementStateNull};
        bool m_loop {false};
        bool m_sync {true};
        QMutex m_pauseMutex;
        QWaitCondition m_pauseCond;
        bool m_run {false};
        bool m_paused {false};
        bool m_eos {false};
        bool m_showLog {false};
        bool m_changingState {false};
        QMutex m_stateMutex;

        explicit MediaSourceFFmpegPrivate(MediaSourceFFmpeg *self);
        qint64 packetQueueSize() const;
        static void deleteFormatContext(AVFormatContext *context);
        AbstractStreamPtr createStream(int index, bool noModify=false);
        void readPackets();
        void readPacket();
        void unlockQueue();
        int roundDown(int value, int multiply);
        static int interruptCallback(void *userData);
        static void ffmpegLogCallback(void *ptr,
                                      int level,
                                      const char *fmt,
                                      va_list vl);
};

MediaSourceFFmpeg::MediaSourceFFmpeg(QObject *parent):
    MediaSource(parent)
{
#ifdef HAVE_LIBAVDEVICE
    avdevice_register_all();
#endif

    mediaSourceFFmpegGlobal->init();

    this->d = new MediaSourceFFmpegPrivate(this);

#ifndef QT_DEBUG
    av_log_set_level(AV_LOG_QUIET);
#endif

    if (this->d->m_threadPool.maxThreadCount() < 4)
        this->d->m_threadPool.setMaxThreadCount(4);
}

MediaSourceFFmpeg::~MediaSourceFFmpeg()
{
    this->setState(AkElement::ElementStateNull);
    delete this->d;
}

QStringList MediaSourceFFmpeg::medias() const
{
    QStringList medias;

    if (!this->d->m_media.isEmpty())
        medias << this->d->m_media;

    return medias;
}

QString MediaSourceFFmpeg::media() const
{
    return this->d->m_media;
}

QList<int> MediaSourceFFmpeg::streams() const
{
    return this->d->m_streams;
}

QList<int> MediaSourceFFmpeg::listTracks(AkCaps::CapsType type)
{
    QList<int> tracks;
    bool clearContext = false;

    if (!this->d->m_inputContext) {
        if (!this->initContext())
            return tracks;

        clearContext = true;
    }

    for (uint stream = 0; stream < this->d->m_inputContext->nb_streams; stream++) {
        auto ffType = this->d->m_inputContext->streams[stream]->codecpar->codec_type;

        if (type == AkCaps::CapsUnknown
            || MediaSourceType::byFF(ffType)->akType == type)
            tracks << int(stream);
    }

    if (clearContext)
        this->d->m_inputContext.clear();

    return tracks;
}

QString MediaSourceFFmpeg::streamLanguage(int stream)
{
    bool clearContext = false;

    if (!this->d->m_inputContext) {
        if (!this->initContext())
            return QString();

        clearContext = true;
    }

    AVDictionary *metadata = this->d->m_inputContext->streams[stream]->metadata;
    AVDictionaryEntry *dicEntry = nullptr;
    QString language;

    while ((dicEntry = av_dict_get(metadata, "", dicEntry, AV_DICT_IGNORE_SUFFIX))) {
        QString key(dicEntry->key);
        QString value(dicEntry->value);

        if (key == "language") {
            language = value;

            break;
        }
    }

    if (clearContext)
        this->d->m_inputContext.clear();

    return language;
}

bool MediaSourceFFmpeg::loop() const
{
    return this->d->m_loop;
}

bool MediaSourceFFmpeg::sync() const
{
    return this->d->m_sync;
}

int MediaSourceFFmpeg::defaultStream(AkCaps::CapsType type)
{
    int stream = -1;
    bool clearContext = false;

    if (!this->d->m_inputContext) {
        if (!this->initContext())
            return stream;

        clearContext = true;
    }

    for (uint i = 0; i < this->d->m_inputContext->nb_streams; i++) {
        auto ffType = this->d->m_inputContext->streams[i]->codecpar->codec_type;

        if (MediaSourceType::byFF(ffType)->akType == type) {
            stream = int(i);

            break;
        }
    }

    if (clearContext)
        this->d->m_inputContext.clear();

    return stream;
}

QString MediaSourceFFmpeg::description(const QString &media) const
{
    if (this->d->m_media != media)
        return {};

    return QFileInfo(media).baseName();
}

AkCaps MediaSourceFFmpeg::caps(int stream)
{
    bool clearContext = false;

    if (!this->d->m_inputContext) {
        if (!this->initContext())
            return AkCaps();

        if (avformat_find_stream_info(this->d->m_inputContext.data(),
                                      nullptr) < 0) {
            this->d->m_inputContext.clear();

            return AkCaps();
        }

        clearContext = true;
    }

    AkCaps caps;

    if (stream >= 0
        && stream < int(this->d->m_inputContext->nb_streams)) {
        AbstractStreamPtr streamPtr = this->d->createStream(stream, true);
        caps = streamPtr->caps();
    }

    if (clearContext)
        this->d->m_inputContext.clear();

    return caps;
}

qint64 MediaSourceFFmpeg::durationMSecs()
{
    bool isStopped = this->d->m_state == AkElement::ElementStateNull;

    if (isStopped)
        this->setState(AkElement::ElementStatePaused);

    qint64 duration = 0;

    if (this->d->m_inputContext)
        duration = 1000 * this->d->m_inputContext->duration / AV_TIME_BASE;

    if (isStopped)
        this->setState(AkElement::ElementStateNull);

    return duration;
}

qint64 MediaSourceFFmpeg::currentTimeMSecs()
{
    return qRound64(1e3 * this->d->m_globalClock.clock());
}

qint64 MediaSourceFFmpeg::maxPacketQueueSize() const
{
    return this->d->m_maxPacketQueueSize;
}

bool MediaSourceFFmpeg::showLog() const
{
    return this->d->m_showLog;
}

AkElement::ElementState MediaSourceFFmpeg::state() const
{
    return this->d->m_state;
}

void MediaSourceFFmpeg::seek(qint64 mSecs,
                             SeekPosition position)
{
    if (this->d->m_state == AkElement::ElementStateNull)
        return;

    int64_t pts = mSecs;

    switch (position) {
    case SeekCur:
        pts += this->currentTimeMSecs();

        break;

    case SeekEnd:
        pts += this->durationMSecs();

        break;

    default:
        break;
    }

    pts = qBound(0, qint64(pts), this->durationMSecs()) * AV_TIME_BASE / 1000;

    {
        QMutexLocker mutexLocker(&this->d->m_dataMutex);

        for (auto &stream: this->d->m_streamsMap)
            stream->flush();
    }

    av_seek_frame(this->d->m_inputContext.data(), -1, pts, 0);
    this->d->m_globalClock.setClock(qreal(pts) / AV_TIME_BASE);
}

void MediaSourceFFmpeg::setMedia(const QString &media)
{
    if (media == this->d->m_media)
        return;

    auto state = this->d->m_state;
    this->setState(AkElement::ElementStateNull);
    this->d->m_media = media;

    if (!this->d->m_media.isEmpty())
        this->setState(state);

    emit this->mediaChanged(media);
    emit this->mediasChanged(this->medias());
    emit this->durationMSecsChanged(this->durationMSecs());
    emit this->streamsChanged(this->d->m_streams);
    emit this->mediaLoaded(media);
}

void MediaSourceFFmpeg::setStreams(const QList<int> &streams)
{
    if (this->d->m_streams == streams)
        return;

    this->d->m_streams = streams;
    emit this->streamsChanged(streams);
}

void MediaSourceFFmpeg::setMaxPacketQueueSize(qint64 maxPacketQueueSize)
{
    if (this->d->m_maxPacketQueueSize == maxPacketQueueSize)
        return;

    this->d->m_maxPacketQueueSize = maxPacketQueueSize;
    emit this->maxPacketQueueSizeChanged(maxPacketQueueSize);
}

void MediaSourceFFmpeg::setShowLog(bool showLog)
{
    if (this->d->m_showLog == showLog)
        return;

    this->d->m_showLog = showLog;
    emit this->showLogChanged(showLog);
}

void MediaSourceFFmpeg::setLoop(bool loop)
{
    if (this->d->m_loop == loop)
        return;

    this->d->m_loop = loop;
    emit this->loopChanged(loop);
}

void MediaSourceFFmpeg::setSync(bool sync)
{
    if (this->d->m_sync == sync)
        return;

    this->d->m_sync = sync;
    emit this->syncChanged(sync);

    {
        QMutexLocker mutexLocker(&this->d->m_dataMutex);

        for (auto &stream: this->d->m_streamsMap)
            stream->setSync(sync);
    }
}

void MediaSourceFFmpeg::resetMedia()
{
    this->setMedia("");
}

void MediaSourceFFmpeg::resetStreams()
{
    if  (this->d->m_streams.isEmpty())
        return;

    this->d->m_streams.clear();
    emit this->streamsChanged(this->d->m_streams);
}

void MediaSourceFFmpeg::resetMaxPacketQueueSize()
{
    this->setMaxPacketQueueSize(15 * 1024 * 1024);
}

void MediaSourceFFmpeg::resetShowLog()
{
    this->setShowLog(false);
}

void MediaSourceFFmpeg::resetLoop()
{
    this->setLoop(false);
}

void MediaSourceFFmpeg::resetSync()
{
    this->setSync(true);
}

bool MediaSourceFFmpeg::setState(AkElement::ElementState state)
{
    {
        QMutexLocker locker(&this->d->m_stateMutex);

        if (this->d->m_changingState)
            return false;

        this->d->m_changingState = true;
    }

    struct StateChangeGuard {
        MediaSourceFFmpegPrivate *d;
        StateChangeGuard(MediaSourceFFmpegPrivate *d): d(d) {}
        ~StateChangeGuard()
        {
            QMutexLocker locker(&d->m_stateMutex);
            d->m_changingState = false;
        }
    } guard(this->d);

    switch (this->d->m_state) {
    case AkElement::ElementStateNull: {
        if (state == AkElement::ElementStatePaused
            || state == AkElement::ElementStatePlaying) {
            if (!this->initContext())
                return false;

            if (avformat_find_stream_info(this->d->m_inputContext.data(),
                                          nullptr) < 0) {
                this->d->m_inputContext.clear();

                return false;
            }

            QString uri = this->d->m_media;
            av_dump_format(this->d->m_inputContext.data(),
                           0,
                           uri.toStdString().c_str(),
                           false);

            QList<int> filterStreams;

            if (this->d->m_streams.isEmpty())
                filterStreams << this->defaultStream(AkCaps::CapsAudio)
                              << this->defaultStream(AkCaps::CapsVideo);
            else
                filterStreams = this->d->m_streams;

            for (auto &i: filterStreams) {
                auto stream = this->d->createStream(i);

                if (!stream)
                    continue;

                this->d->m_streamsMap[i] = stream;

                QObject::connect(stream.data(),
                                 SIGNAL(oStream(AkPacket)),
                                 this,
                                 SIGNAL(oStream(AkPacket)),
                                 Qt::DirectConnection);
                QObject::connect(stream.data(),
                                 SIGNAL(notify()),
                                 this,
                                 SLOT(packetConsumed()));
                QObject::connect(stream.data(),
                                 SIGNAL(oStream(AkPacket)),
                                 this,
                                 SLOT(log()));
                QObject::connect(stream.data(),
                                 SIGNAL(eof()),
                                 this,
                                 SLOT(doLoop()));

                stream->setState(state);
            }

            this->d->m_curClockTime = 0.0;
            this->d->m_globalClock.setClock(0.0);

            bool hasAudio = false;
            bool hasVideo = false;

            for (auto &stream: this->d->m_streamsMap) {
                if (stream->mediaType() == AVMEDIA_TYPE_AUDIO)
                    hasAudio = true;
                else if (stream->mediaType() == AVMEDIA_TYPE_VIDEO)
                    hasVideo = true;
            }

            bool avSync = hasAudio && hasVideo;

            for (auto &stream: this->d->m_streamsMap)
                stream->setHasAudioRef(avSync);

            this->d->m_run = true;
            this->d->m_paused = state == AkElement::ElementStatePaused;
            this->d->m_eos = false;
            auto result = QtConcurrent::run(&this->d->m_threadPool,
                                            &MediaSourceFFmpegPrivate::readPackets,
                                            this->d);
            Q_UNUSED(result)
            this->d->m_state = state;
            emit this->stateChanged(state);

            return true;
        }

        break;
    }
    case AkElement::ElementStatePaused: {
        switch (state) {
        case AkElement::ElementStateNull: {
            this->d->m_run = false;

            {
                QMutexLocker pauseLocker(&this->d->m_pauseMutex);
                this->d->m_pauseCond.wakeAll();
            }

            {
                QMutexLocker mutexLocker(&this->d->m_dataMutex);

                this->d->m_packetQueueNotFull.wakeAll();
                this->d->m_packetQueueEmpty.wakeAll();
            }

            this->d->m_threadPool.waitForDone();

            {
                QMutexLocker mutexLocker(&this->d->m_dataMutex);

                for (auto &stream: this->d->m_streamsMap)
                    stream->setState(state);

                this->d->m_streamsMap.clear();
            }

            this->d->m_inputContext.clear();
            this->d->m_state = state;
            emit this->stateChanged(state);

            return true;
        }
        case AkElement::ElementStatePlaying: {
            this->d->m_globalClock.setClock(this->d->m_curClockTime);

            for (auto &stream: this->d->m_streamsMap)
                stream->setState(state);

            this->d->m_paused = false;

            {
                QMutexLocker pauseLocker(&this->d->m_pauseMutex);
                this->d->m_pauseCond.wakeAll();
            }

            this->d->m_state = state;
            emit this->stateChanged(state);

            return true;
        }
        case AkElement::ElementStatePaused:
            break;
        }

        break;
    }
    case AkElement::ElementStatePlaying: {
        switch (state) {
        case AkElement::ElementStateNull: {
            this->d->m_run = false;

            {
                QMutexLocker pauseLocker(&this->d->m_pauseMutex);
                this->d->m_pauseCond.wakeAll();
            }

            {
                QMutexLocker mutexLocker(&this->d->m_dataMutex);

                this->d->m_packetQueueNotFull.wakeAll();
                this->d->m_packetQueueEmpty.wakeAll();
            }

            this->d->m_threadPool.waitForDone();

            {
                QMutexLocker mutexLocker(&this->d->m_dataMutex);

                for (auto &stream: this->d->m_streamsMap)
                    stream->setState(state);

                this->d->m_streamsMap.clear();
            }

            this->d->m_inputContext.clear();
            this->d->m_state = state;
            emit this->stateChanged(state);

            return true;
        }
        case AkElement::ElementStatePaused: {
            this->d->m_curClockTime = this->d->m_globalClock.clock();
            this->d->m_paused = true;

            for (auto &stream: this->d->m_streamsMap)
                stream->setState(state);

            this->d->m_state = state;
            emit this->stateChanged(state);

            break;
        }
        case AkElement::ElementStatePlaying:
            break;
        }

        break;
    }
    }

    return false;
}

void MediaSourceFFmpeg::doLoop()
{
    {
        QMutexLocker locker(&this->d->m_stateMutex);

        if (this->d->m_changingState)
            return;
    }

    this->setState(AkElement::ElementStateNull);

    if (this->d->m_loop)
        this->setState(AkElement::ElementStatePlaying);
}

void MediaSourceFFmpeg::packetConsumed()
{
    auto result = QtConcurrent::run(&this->d->m_threadPool,
                                    &MediaSourceFFmpegPrivate::unlockQueue,
                                    this->d);
    Q_UNUSED(result)
}

void MediaSourceFFmpeg::log()
{
    if (!this->d->m_showLog)
        return;

    AbstractStreamPtr audioStream;
    AbstractStreamPtr videoStream;

    {
        QMutexLocker mutexLocker(&this->d->m_dataMutex);

        for (auto &stream: this->d->m_streamsMap) {
            auto mediaType = stream->mediaType();

            if (mediaType == AVMEDIA_TYPE_AUDIO && !audioStream)
                audioStream = stream;

            if (mediaType == AVMEDIA_TYPE_VIDEO && !videoStream)
                videoStream = stream;

            if (audioStream && videoStream)
                break;
        }
    }

    QString diffType;
    qreal diff;
    qint64 audioQueueSize = 0;
    qint64 videoQueueSize = 0;

    if (audioStream && videoStream) {
        diffType = "A-V";
        diff = audioStream->clockDiff() - videoStream->clockDiff();
        audioQueueSize = audioStream->queueSize();
        videoQueueSize = videoStream->queueSize();
    } else if (audioStream) {
        diffType = "M-A";
        diff = -audioStream->clockDiff();
        audioQueueSize = audioStream->queueSize();
    } else if (videoStream) {
        diffType = "M-V";
        diff = -videoStream->clockDiff();
        videoQueueSize = videoStream->queueSize();
    } else
        return;

    QString logFmt("%1 %2: %3 aq=%4KB vq=%5KB");
    QString log = logFmt.arg(this->d->m_globalClock.clock(), 7, 'f', 2)
                        .arg(diffType)
                        .arg(diff, 7, 'f', 3)
                        .arg(audioQueueSize / 1024, 5)
                        .arg(videoQueueSize / 1024, 5);
    qDebug() << log.toStdString().c_str();
}

bool MediaSourceFFmpeg::initContext()
{
    QString uri = this->d->m_media;

    if (uri.isEmpty())
        return false;

    const AVInputFormat *inputFormat = nullptr;
    AVDictionary *inputOptions = nullptr;

    if (QRegularExpression("^/dev/video\\d*$").match(uri).hasMatch()) {
        inputFormat = av_find_input_format("v4l2");
    } else if (QRegularExpression(R"(^:\d+\.\d+(?:\+\d+,\d+)?$)").match(uri).hasMatch()) {
        inputFormat = av_find_input_format("x11grab");
        auto screen = QGuiApplication::primaryScreen();
        int width = this->d->roundDown(screen->geometry().width(), 4);
        int height = this->d->roundDown(screen->geometry().height(), 4);

        av_dict_set(&inputOptions,
                    "video_size",
                    QString("%1x%2").arg(width)
                                    .arg(height)
                                    .toStdString().c_str(),
                    0);

        // draw_mouse (int)
    }
    else if (uri == "pulse" ||
             QRegularExpression("^hw:\\d+$").match(uri).hasMatch())
        inputFormat = av_find_input_format("alsa");
    else if (uri == "/dev/dsp")
        inputFormat = av_find_input_format("oss");
    else if (uri.startsWith("udp://"))
        av_dict_set(&inputOptions, "timeout", "3000", 0);
    else if (uri.startsWith("rtsp://") || uri.startsWith("rtsps://")) {
        // Live streams: avoid buffering more than needed, otherwise the
        // latency can reach several seconds (issue #611).

        // Do not buffer packets inside the demuxer.
        av_dict_set(&inputOptions, "fflags", "nobuffer", 0);

        // Ask the decoder to output frames as soon as possible.
        av_dict_set(&inputOptions, "flags", "low_delay", 0);

        // avformat_find_stream_info() keeps the packets it reads while probing
        // and they are played later, so the probing time becomes latency.
        // The SDP already describes the streams, so a short probe is enough.
        av_dict_set(&inputOptions, "probesize", "500000", 0);
        av_dict_set(&inputOptions, "analyzeduration", "500000", 0);
    }

    AVFormatContext *inputContext = nullptr;

    QStringList mmsSchemes;
    mmsSchemes << "mms://" << "mmsh://" << "mmst://";
    auto uriScheme = QUrl(uri).scheme() + "://";

    if (mmsSchemes.contains(uriScheme)) {
        for (auto &scheme: mmsSchemes) {
            QString uriCopy = uri;
            uriCopy.replace(QRegularExpression("^" + uriScheme), scheme);
            inputContext = nullptr;

            if (avformat_open_input(&inputContext,
                                    uriCopy.toStdString().c_str(),
#if LIBAVFORMAT_VERSION_INT >= AV_VERSION_INT(59, 16, 100)
                                    inputFormat,
#else
                                    const_cast<AVInputFormat *>(inputFormat),
#endif
                                    &inputOptions) >= 0)
                break;
        }
    } else {
        avformat_open_input(&inputContext,
                            uri.toStdString().c_str(),
#if LIBAVFORMAT_VERSION_INT >= AV_VERSION_INT(59, 16, 100)
                            inputFormat,
#else
                            const_cast<AVInputFormat *>(inputFormat),
#endif
                            &inputOptions);
    }

    if (inputOptions)
        av_dict_free(&inputOptions);

    if (!inputContext) {
        emit this->error(QString("Can't open \"%1\" stream.").arg(uri));

        return false;
    }

    inputContext->interrupt_callback.opaque = this->d;
    inputContext->interrupt_callback.callback =
            &MediaSourceFFmpegPrivate::interruptCallback;

    this->d->m_inputContext =
            FormatContextPtr(inputContext, this->d->deleteFormatContext);

    return true;
}

MediaSourceFFmpegGlobal::MediaSourceFFmpegGlobal()
{
    this->init();
}

MediaSourceFFmpegGlobal::~MediaSourceFFmpegGlobal()
{
    if (this->m_isInitialized)
        avformat_network_deinit();
}

void MediaSourceFFmpegGlobal::init()
{
    if (!this->m_isInitialized) {
        avformat_network_init();
        this->m_isInitialized = true;
    }
}

MediaSourceFFmpegPrivate::MediaSourceFFmpegPrivate(MediaSourceFFmpeg *self):
    self(self)
{
#ifdef Q_OS_ANDROID
    static std::once_flag mediaSourceFFmpegCallOnce;
    std::call_once(mediaSourceFFmpegCallOnce, [] {
        av_log_set_callback(ffmpegLogCallback);
    });
#endif
}

qint64 MediaSourceFFmpegPrivate::packetQueueSize() const
{
    qint64 size = 0;

    for (auto &stream: this->m_streamsMap)
        size += stream->queueSize();

    return size;
}

void MediaSourceFFmpegPrivate::deleteFormatContext(AVFormatContext *context)
{
    avformat_close_input(&context);
}

AbstractStreamPtr MediaSourceFFmpegPrivate::createStream(int index,
                                                         bool noModify)
{
    auto type = AbstractStream::type(this->m_inputContext.data(), uint(index));
    auto id = Ak::id();

    switch (type) {
    case AVMEDIA_TYPE_VIDEO:
        return AbstractStreamPtr(new VideoStream(this->m_inputContext.data(),
                                                 uint(index),
                                                 id,
                                                 &this->m_globalClock,
                                                 this->m_sync,
                                                 noModify));

    case AVMEDIA_TYPE_AUDIO:
        return AbstractStreamPtr(new AudioStream(this->m_inputContext.data(),
                                                 uint(index),
                                                 id,
                                                 &this->m_globalClock,
                                                 this->m_sync,
                                                 noModify));

    case AVMEDIA_TYPE_SUBTITLE:
        return AbstractStreamPtr(new SubtitleStream(this->m_inputContext.data(),
                                                    uint(index),
                                                    id,
                                                    &this->m_globalClock,
                                                    this->m_sync,
                                                    noModify));

    default:
        break;
    }

    return AbstractStreamPtr(new AbstractStream(this->m_inputContext.data(),
                                                uint(index),
                                                id,
                                                &this->m_globalClock,
                                                this->m_sync,
                                                noModify));
}

void MediaSourceFFmpegPrivate::readPackets()
{
    while (this->m_run) {
        if (this->m_paused) {
            // Sleep on a condition so stopping a paused source is immediate.
            QMutexLocker locker(&this->m_pauseMutex);

            if (this->m_paused && this->m_run)
                this->m_pauseCond.wait(&this->m_pauseMutex, ulong(500));

            continue;
        }

        this->readPacket();
    }
}

void MediaSourceFFmpegPrivate::readPacket()
{
    {
        QMutexLocker mutexLocker(&this->m_dataMutex);

        if (this->m_eos || this->packetQueueSize() >= this->m_maxPacketQueueSize)
            return;
    }

    auto packet = av_packet_alloc();
    int r = av_read_frame(this->m_inputContext.data(), packet);

    {
        QMutexLocker mutexLocker(&this->m_dataMutex);

        if (r < 0) {
            for (auto &stream: this->m_streamsMap)
                stream->packetEnqueue(nullptr);

            this->m_eos = true;
        } else {
            if (this->m_streamsMap.contains(packet->stream_index)) {
                this->m_streamsMap[packet->stream_index]->packetEnqueue(packet);
                packet = nullptr;
            }
        }
    }

    if (packet)
        av_packet_free(&packet);
}

void MediaSourceFFmpegPrivate::unlockQueue()
{
    QMutexLocker mutexLocker(&this->m_dataMutex);
    auto queueSize = this->packetQueueSize();

    if (queueSize < this->m_maxPacketQueueSize)
        this->m_packetQueueNotFull.wakeAll();

    if (queueSize < 1)
        this->m_packetQueueEmpty.wakeAll();
}

int MediaSourceFFmpegPrivate::roundDown(int value, int multiply)
{
    return value - value % multiply;
}

int MediaSourceFFmpegPrivate::interruptCallback(void *userData)
{
    Q_UNUSED(userData)

    return 1;
}

void MediaSourceFFmpegPrivate::ffmpegLogCallback(void *ptr,
                                                 int level,
                                                 const char *fmt,
                                                 va_list vl)
{
    if (level > av_log_get_level())
        return;

    char line[4096];
    int printPrefix = 1;
    av_log_format_line(ptr, level, fmt, vl, line, sizeof(line), &printPrefix);

    auto message = QString::fromUtf8(line).trimmed();

    if (message.isEmpty())
        return;

    switch (level) {
        case AV_LOG_PANIC:
        case AV_LOG_FATAL:
        case AV_LOG_ERROR:
            qCritical() << "FFmpeg:" << message;
            break;

        case AV_LOG_WARNING:
            qWarning() << "FFmpeg:" << message;
            break;

        case AV_LOG_INFO:
            qInfo() << "FFmpeg:" << message;
            break;

        default: // AV_LOG_VERBOSE, AV_LOG_DEBUG, AV_LOG_TRACE
            qDebug() << "FFmpeg:" << message;
            break;
    }
}

#include "moc_mediasourceffmpeg.cpp"
