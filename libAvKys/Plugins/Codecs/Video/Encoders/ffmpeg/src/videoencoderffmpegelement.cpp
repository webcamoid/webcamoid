/* Webcamoid, camera capture application.
 * Copyright (C) 2024  Gonzalo Exequiel Pedone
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

#include <QMutex>
#include <QMutexLocker>
#include <QQueue>
#include <QThread>
#include <QVariant>
#include <QWaitCondition>

#ifdef USE_JNI
#include <QJniObject>
#include <QJniEnvironment>
#endif

#include <akfrac.h>
#include <akpacket.h>
#include <akvideocaps.h>
#include <akcompressedvideocaps.h>
#include <akvideoconverter.h>
#include <akvideopacket.h>
#include <akcompressedvideopacket.h>
#include <iak/akelement.h>

#ifdef HAVE_LIBJPEG_TURBO
#include <turbojpeg.h>
#endif

extern "C" {
    #include <libavcodec/avcodec.h>
    #include <libavutil/imgutils.h>
    #include <libavutil/opt.h>
    #include <libavutil/parseutils.h>
}

#include "videoencoderffmpegelement.h"
#include "videoprobecache.h"

#if 0
// Warning, on my tests, some codecs seems to crash when this mode is enabled
#define ENABLE_MEDIACODEC_VBR
#endif

#define DEFAULT_FRAME_BUFFER_SIZE 5
#define CODEC_COMPLIANCE FF_COMPLIANCE_VERY_STRICT

#define VideoCodecID_ffvp8   AkCompressedVideoCaps::VideoCodecID(AK_MAKE_FOURCC(0xFF, 'V', 'P', '8'))
#define VideoCodecID_ffvp9   AkCompressedVideoCaps::VideoCodecID(AK_MAKE_FOURCC(0xFF, 'V', 'P', '9'))
#define VideoCodecID_ffav1   AkCompressedVideoCaps::VideoCodecID(AK_MAKE_FOURCC(0xFF, 'A', 'V', '1'))
#define VideoCodecID_ffh264  AkCompressedVideoCaps::VideoCodecID(AK_MAKE_FOURCC(0xFF, 'A', 'V', 'C'))
#define VideoCodecID_ffhevc  AkCompressedVideoCaps::VideoCodecID(AK_MAKE_FOURCC(0xFF, 'H', 'E', 'V'))
#define VideoCodecID_ffmjpeg AkCompressedVideoCaps::VideoCodecID(AK_MAKE_FOURCC(0xFF, 'M', 'J', 'P'))

struct FFmpegCodecs
{
    AkVideoEncoderCodecID codecID;
    AVCodecID ffCodecID;
    const char *mimeType;

    static inline const FFmpegCodecs *table()
    {
        static const FFmpegCodecs ffmpegVideoEncCodecsTable[] = {
            {VideoCodecID_ffmjpeg                       , AV_CODEC_ID_MJPEG, "multipart/x-mixed-replace;boundary=boundary_string"},
            {VideoCodecID_ffvp8                         , AV_CODEC_ID_VP8  , "video/x-vnd.on2.vp8"                               },
            {VideoCodecID_ffvp9                         , AV_CODEC_ID_VP9  , "video/x-vnd.on2.vp9"                               },
            {VideoCodecID_ffav1                         , AV_CODEC_ID_AV1  , "video/av01"                                        },
            {VideoCodecID_ffh264                        , AV_CODEC_ID_H264 , "video/avc"                                         },
            {VideoCodecID_ffhevc                        , AV_CODEC_ID_HEVC , "video/hevc"                                        },
            {AkCompressedVideoCaps::VideoCodecID_unknown, AV_CODEC_ID_NONE , ""},
        };

        return ffmpegVideoEncCodecsTable;
    }

    static inline QList<AVCodecID> ffCodecs()
    {
        QList<AVCodecID> ffCodecs;

        for (auto codec = table();
             codec->codecID != AkCompressedVideoCaps::VideoCodecID_unknown;
             codec++) {
            ffCodecs << codec->ffCodecID;
        }

        return ffCodecs;
    }

    static inline const FFmpegCodecs *byCodecID(AkVideoEncoderCodecID codecID)
    {
        auto codec = table();

        for (;
             codec->codecID != AkCompressedVideoCaps::VideoCodecID_unknown;
             codec++) {
            if (codec->codecID == codecID)
                return codec;
        }

        return codec;
    }

    static inline const FFmpegCodecs *byFFCodecID(AVCodecID ffCodecID)
    {
        auto codec = table();

        for (;
             codec->codecID != AkCompressedVideoCaps::VideoCodecID_unknown;
             codec++) {
            if (codec->ffCodecID == ffCodecID)
                return codec;
        }

        return codec;
    }

    static inline const FFmpegCodecs *byMimeType(const QString &mimeType)
    {
        auto codec = table();

        for (;
             codec->codecID != AkCompressedVideoCaps::VideoCodecID_unknown;
             codec++) {
            if (codec->mimeType == mimeType)
                return codec;
        }

        return codec;
    }

    static inline bool isCodecBanned(const QString &codecName)
    {
        static const char *ffmpegVideoEncBannedCodecsTable[] = {
            "libx264rgb",
            "av1_mediacodec", // Very unstable
            nullptr
        };

        for (auto codec = ffmpegVideoEncBannedCodecsTable; *codec; ++codec)
            if (codecName == *codec)
                return true;

        for (auto &codec: QString(DISABLED_VIDEO_ENCODERS).split(','))
            if (codecName == codec.trimmed())
                return true;

        return false;
    }
};

struct CodecInfo
{
    QString name;
    QString description;
    AkVideoEncoderCodecID codecID;
    AkVideoCaps::PixelFormatList formats;
    QVector<AkVideoEncoder::BitrateMode> bitrateModes;
    AkPropertyOptions options;
    bool isHardware {false};
};

struct PixelFormatsTable
{
    AkVideoCaps::PixelFormat format;
    AVPixelFormat ffFormat;

    inline static const PixelFormatsTable *table()
    {
        static const PixelFormatsTable ffmpegEncoderPixelFormatsTable[] {
            {AkVideoCaps::Format_ayuv64     , AV_PIX_FMT_AYUV64   },
            {AkVideoCaps::Format_bgr24      , AV_PIX_FMT_BGR24    },
            {AkVideoCaps::Format_bgra       , AV_PIX_FMT_BGRA     },
            {AkVideoCaps::Format_bgrx       , AV_PIX_FMT_BGR0     },
            {AkVideoCaps::Format_gbrp       , AV_PIX_FMT_GBRP     },
            {AkVideoCaps::Format_gbrp10     , AV_PIX_FMT_GBRP10   },
            {AkVideoCaps::Format_gbrp12     , AV_PIX_FMT_GBRP12   },
            {AkVideoCaps::Format_gbrp16     , AV_PIX_FMT_GBRP16   },
            {AkVideoCaps::Format_nv12       , AV_PIX_FMT_NV12     },
            {AkVideoCaps::Format_nv16       , AV_PIX_FMT_NV16     },
            {AkVideoCaps::Format_nv20       , AV_PIX_FMT_NV20     },
            {AkVideoCaps::Format_nv21       , AV_PIX_FMT_NV21     },
            {AkVideoCaps::Format_nv24       , AV_PIX_FMT_NV24     },
            {AkVideoCaps::Format_p010       , AV_PIX_FMT_P010     },
            {AkVideoCaps::Format_p016       , AV_PIX_FMT_P016     },
            {AkVideoCaps::Format_p210       , AV_PIX_FMT_P210     },
            {AkVideoCaps::Format_p216       , AV_PIX_FMT_P216     },
            {AkVideoCaps::Format_p416       , AV_PIX_FMT_P416     },
            {AkVideoCaps::Format_rgb24      , AV_PIX_FMT_RGB24    },
            {AkVideoCaps::Format_rgba       , AV_PIX_FMT_RGBA     },
            {AkVideoCaps::Format_rgbx       , AV_PIX_FMT_RGB0     },
            {AkVideoCaps::Format_uyvy422    , AV_PIX_FMT_UYVY422  },
            {AkVideoCaps::Format_xbgr       , AV_PIX_FMT_0BGR32   },
            {AkVideoCaps::Format_xbgr2101010, AV_PIX_FMT_X2BGR10  },
            {AkVideoCaps::Format_xrgb       , AV_PIX_FMT_0RGB32   },
            {AkVideoCaps::Format_xrgb2101010, AV_PIX_FMT_X2RGB10  },
            {AkVideoCaps::Format_y10        , AV_PIX_FMT_GRAY10   },
            {AkVideoCaps::Format_y8         , AV_PIX_FMT_GRAY8    },
            {AkVideoCaps::Format_yuv420p    , AV_PIX_FMT_YUV420P  },
            {AkVideoCaps::Format_yuv420p10  , AV_PIX_FMT_YUV420P10},
            {AkVideoCaps::Format_yuv420p12  , AV_PIX_FMT_YUV420P12},
            {AkVideoCaps::Format_yuv422p    , AV_PIX_FMT_YUV422P  },
            {AkVideoCaps::Format_yuv422p10  , AV_PIX_FMT_YUV422P10},
            {AkVideoCaps::Format_yuv422p12  , AV_PIX_FMT_YUV422P12},
            {AkVideoCaps::Format_yuv444p    , AV_PIX_FMT_YUV444P  },
            {AkVideoCaps::Format_yuv444p10  , AV_PIX_FMT_YUV444P10},
            {AkVideoCaps::Format_yuv444p12  , AV_PIX_FMT_YUV444P12},
            {AkVideoCaps::Format_yuva420p   , AV_PIX_FMT_YUVA420P },
            {AkVideoCaps::Format_none       , AV_PIX_FMT_NONE     },
        };

        return ffmpegEncoderPixelFormatsTable;
    }

    inline static const PixelFormatsTable *byFormat(AkVideoCaps::PixelFormat format)
    {
        auto item = table();

        for (; item->format; ++item)
            if (item->format == format)
                return item;

        return item;
    }

    inline static const PixelFormatsTable *byFFFormat(AVPixelFormat format)
    {
        auto item = table();

        for (; item->format; ++item)
            if (item->ffFormat == format)
                return item;

        return item;
    }

    inline static QVector<AVPixelFormat> supportedFFPixelFormats()
    {
        QVector<AVPixelFormat> formats;
        auto item = table();

        for (; item->format; ++item)
            formats << item->ffFormat;

        return formats;
    }

    inline static bool isFFPixelFormatSupported(AVPixelFormat format)
    {
        auto item = table();

        for (; item->format; ++item)
            if (item->ffFormat == format)
                return true;

        return false;
    }
};

using AVCodecParametersPtr = QSharedPointer<AVCodecParameters>;

class VideoEncoderFFmpegElementPrivate
{
    public:
        VideoEncoderFFmpegElement *self;
        AkVideoConverter m_videoConverter;
        AkCompressedVideoCaps m_outputCaps;
        bool m_globalHeaders {true};
        QByteArray m_headers;
        AVCodecParametersPtr m_codecParameters;
        QVector<CodecInfo> m_codecs;
        AVCodecContext *m_context {nullptr};
        QMutex m_mutex;
        qint64 m_id {0};
        int m_index {0};
        bool m_initialized {false};
        bool m_paused {false};
        qint64 m_encodedTimePts {0};

        size_t m_frameBufferSize {DEFAULT_FRAME_BUFFER_SIZE};
        QQueue<AkVideoPacket> m_frameQueue;
        QMutex m_frameQueueMutex;
        QWaitCondition m_frameQueueCondition;
        QThread *m_frameProcessingThread {nullptr};
        bool m_runFrameProcessingLoop {false};

#ifdef HAVE_LIBJPEG_TURBO
        bool m_useTurboJpeg {false};
        tjhandle m_tjHandle {nullptr};
        QByteArray m_tjBuffer;
#endif

        explicit VideoEncoderFFmpegElementPrivate(VideoEncoderFFmpegElement *self);
        ~VideoEncoderFFmpegElementPrivate();
        bool isAvailable(const QString &codec) const;
        void listCodecs();
        void adjustDefaults();
        AkPropertyOption::OptionType optionType(AVOptionType avType) const;
        AVDictionary *readCodecOptions() const;
        bool init();
        void uninit();
        void updateHeaders();
        void updateOutputCaps();
        void encodeFrame(const AkVideoPacket &src);
        void sendFrame(const AVPacket *avPacket) const;
        static void ffmpegLogCallback(void *ptr,
                                      int level,
                                      const char *fmt,
                                      va_list vl);
        void startFrameProcessingThread();
        void stopFrameProcessingThread();
        void frameProcessingLoop();
        void processFrame(const AkVideoPacket &packet);

#ifdef USE_JNI
        QVector<CodecInfo> listNDKCodecsForMime(const AVCodec *codec,
                                                const QString &description,
                                                const AkPropertyOptions &options,
                                                const QVector<AkVideoCaps::PixelFormat> &formats);
#endif

#ifdef HAVE_LIBJPEG_TURBO
        static int akFormatToTjPixelFormat(AkVideoCaps::PixelFormat format);
        bool initTurboJpeg();
        void uninitTurboJpeg();
        bool compressWithTurbo(const AkVideoPacket &src,
                               AVPacket *avPacket);
#endif
};

VideoEncoderFFmpegElement::VideoEncoderFFmpegElement():
    AkVideoEncoder()
{
    this->d = new VideoEncoderFFmpegElementPrivate(this);
    this->d->listCodecs();
    this->d->adjustDefaults();
    auto encoder = avcodec_find_encoder(FFmpegCodecs::ffCodecs().first());

    if (encoder)
        this->setCodec(encoder->name);

    QObject::connect(this,
                     &AkVideoEncoder::codecChanged,
                     [this] () {
        this->d->updateOutputCaps();
        emit this->optionsChanged(this->options());
    });
}

VideoEncoderFFmpegElement::~VideoEncoderFFmpegElement()
{
    this->d->uninit();
    delete this->d;
}

QStringList VideoEncoderFFmpegElement::codecs() const
{
    QStringList codecs;

    for (auto &codec: this->d->m_codecs)
        codecs << codec.name;

    return codecs;
}

AkVideoEncoderCodecID VideoEncoderFFmpegElement::codecID(const QString &codec) const
{
    auto it = std::find_if(this->d->m_codecs.constBegin(),
                           this->d->m_codecs.constEnd(),
                           [&codec] (const CodecInfo &codecInfo) -> bool {
        return codecInfo.name == codec;
    });

    if (it == this->d->m_codecs.constEnd())
        return AkCompressedVideoCaps::VideoCodecID_unknown;

    return it->codecID;
}

QString VideoEncoderFFmpegElement::codecDescription(const QString &codec) const
{
    auto it = std::find_if(this->d->m_codecs.constBegin(),
                           this->d->m_codecs.constEnd(),
                           [&codec] (const CodecInfo &codecInfo) -> bool {
        return codecInfo.name == codec;
    });

    if (it == this->d->m_codecs.constEnd())
        return {};

    return it->description;
}

AkCompressedVideoCaps VideoEncoderFFmpegElement::outputCaps() const
{
    return this->d->m_outputCaps;
}

QByteArray VideoEncoderFFmpegElement::headers() const
{
    return this->d->m_headers;
}

qint64 VideoEncoderFFmpegElement::encodedTimePts() const
{
    return this->d->m_encodedTimePts;
}

bool VideoEncoderFFmpegElement::globalHeaders() const
{
    return this->d->m_globalHeaders;
}

size_t VideoEncoderFFmpegElement::frameBufferSize() const
{
    return this->d->m_frameBufferSize;
}

AkPropertyOptions VideoEncoderFFmpegElement::options() const
{
    auto it = std::find_if(this->d->m_codecs.constBegin(),
                           this->d->m_codecs.constEnd(),
                           [this] (const CodecInfo &codec) -> bool {
        return codec.name == this->codec();
    });

    if (it == this->d->m_codecs.constEnd())
        return {};

    return it->options;
}

bool VideoEncoderFFmpegElement::hasHardwareSupport(const QString &codec) const
{
    auto it = std::find_if(this->d->m_codecs.constBegin(),
                           this->d->m_codecs.constEnd(),
                           [&codec] (const CodecInfo &codecInfo) -> bool {
        return codecInfo.name == codec;
    });

    if (it == this->d->m_codecs.constEnd())
        return false;

    return it->isHardware;
}

bool VideoEncoderFFmpegElement::checkDiscardFrame(const AkVideoPacket &packet) const
{
    return this->discardFrame(packet);
}

void VideoEncoderFFmpegElement::applyRegulateFps(const AkVideoPacket &packet)
{
    this->regulateFps(packet);
}

AkPacket VideoEncoderFFmpegElement::iVideoStream(const AkVideoPacket &packet)
{
    QMutexLocker mutexLocker(&this->d->m_frameQueueMutex);

    if (!this->d->m_runFrameProcessingLoop)
        return {};

    // If the buffer is full, discard the incoming frame instead of
    // blocking the input thread.
    if (size_t(this->d->m_frameQueue.size()) >= this->d->m_frameBufferSize)
        return {};

    this->d->m_frameQueue.enqueue(packet);
    this->d->m_frameQueueCondition.wakeOne();

    return {};
}

void VideoEncoderFFmpegElement::encodeFrame(const AkVideoPacket &packet)
{
    this->d->encodeFrame(packet);
}

void VideoEncoderFFmpegElement::setGlobalHeaders(bool globalHeaders)
{
    if (globalHeaders == this->d->m_globalHeaders)
        return;

    this->d->m_globalHeaders = globalHeaders;
    emit this->globalHeadersChanged(globalHeaders);
}

void VideoEncoderFFmpegElement::setFrameBufferSize(size_t frameBufferSize)
{
    if (frameBufferSize == this->d->m_frameBufferSize)
        return;

    this->d->m_frameBufferSize = frameBufferSize;
    emit this->frameBufferSizeChanged(frameBufferSize);
}

void VideoEncoderFFmpegElement::resetFrameBufferSize()
{
    this->setFrameBufferSize(DEFAULT_FRAME_BUFFER_SIZE);
}

void VideoEncoderFFmpegElement::resetGlobalHeaders()
{
    this->setGlobalHeaders(true);
}

bool VideoEncoderFFmpegElement::setState(ElementState state)
{
    auto curState = this->state();

    switch (curState) {
    case AkElement::ElementStateNull: {
        switch (state) {
        case AkElement::ElementStatePaused:
            this->d->m_paused = state == AkElement::ElementStatePaused;
        case AkElement::ElementStatePlaying:
            if (!this->d->init()) {
                this->d->m_paused = false;

                return false;
            }

            return AkElement::setState(state);
        default:
            break;
        }

        break;
    }
    case AkElement::ElementStatePaused: {
        switch (state) {
        case AkElement::ElementStateNull:
            this->d->uninit();

            return AkElement::setState(state);
        case AkElement::ElementStatePlaying:
            this->d->m_paused = false;

            return AkElement::setState(state);
        default:
            break;
        }

        break;
    }
    case AkElement::ElementStatePlaying: {
        switch (state) {
        case AkElement::ElementStateNull:
            this->d->uninit();

            return AkElement::setState(state);
        case AkElement::ElementStatePaused:
            this->d->m_paused = true;

            return AkElement::setState(state);
        default:
            break;
        }

        break;
    }
    }

    return false;
}

VideoEncoderFFmpegElementPrivate::VideoEncoderFFmpegElementPrivate(VideoEncoderFFmpegElement *self):
    self(self)
{
#ifndef QT_DEBUG
    av_log_set_level(AV_LOG_QUIET);
#endif

#ifdef Q_OS_ANDROID
    static std::once_flag videoEncoderFFmpegElementCallOnce;
    std::call_once(videoEncoderFFmpegElementCallOnce, [] {
        av_log_set_callback(ffmpegLogCallback);
    });
#endif

    this->m_videoConverter.setAspectRatioMode(AkVideoConverter::AspectRatioMode_Fit);

    QObject::connect(self,
                     &AkVideoEncoder::inputCapsChanged,
                     [this] (const AkVideoCaps &inputCaps) {
                        Q_UNUSED(inputCaps)

                        this->updateOutputCaps();
                     });
}

VideoEncoderFFmpegElementPrivate::~VideoEncoderFFmpegElementPrivate()
{

}

bool VideoEncoderFFmpegElementPrivate::isAvailable(const QString &codec) const
{
    qDebug() << "Testing video codec:" << codec;

    static struct
    {
        const char *codec;
        bool isAvailable;
    } ffmpegVideoEncAvailableCodecs[32];

    static size_t ffmpegVideoEncAvailableCodecsSize = 0;

    auto codecStd = codec.toStdString();

    for (size_t i = 0; i < ffmpegVideoEncAvailableCodecsSize; ++i)
        if (strcmp(ffmpegVideoEncAvailableCodecs[i].codec,
                   codecStd.c_str()) == 0) {
            qDebug() << (ffmpegVideoEncAvailableCodecs[i].isAvailable?
                             "Available": "Not available");

            return ffmpegVideoEncAvailableCodecs[i].isAvailable;
        }

    auto encoder = avcodec_find_encoder_by_name(codecStd.c_str());

    if (!encoder) {
        qDebug() << "Not available";

        return false;
    }

    bool cachedAvailable = false;

    if (VideoProbeCache::instance().lookup(codec, &cachedAvailable)) {
        if (ffmpegVideoEncAvailableCodecsSize < 32) {
            auto i = ffmpegVideoEncAvailableCodecsSize++;
            ffmpegVideoEncAvailableCodecs[i].codec = encoder->name;
            ffmpegVideoEncAvailableCodecs[i].isAvailable = cachedAvailable;
        }

        qDebug() << (cachedAvailable? "Available": "Not available") << "(cached)";

        return cachedAvailable;
    }

    bool isAvailable = false;
    auto context = avcodec_alloc_context3(encoder);

    if (context) {
        const AVPixelFormat *avFormats = nullptr;
        int nFormats = 0;

#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
        avcodec_get_supported_config(nullptr,
                                     encoder,
                                     AV_CODEC_CONFIG_PIX_FORMAT,
                                     0,
                                     reinterpret_cast<const void **>(&avFormats),
                                     &nFormats);
#else
        avFormats = encoder->pix_fmts;

        for (auto fmt = encoder->pix_fmts; fmt && *fmt != AV_PIX_FMT_NONE; ++fmt)
            ++nFormats;
#endif

        AVPixelFormat preferredFormat = AV_PIX_FMT_NONE;

        for (int i = 0; i < nFormats; i++)
            if (PixelFormatsTable::isFFPixelFormatSupported(avFormats[i])) {
                preferredFormat = avFormats[i];

                break;
            }

        if (preferredFormat == AV_PIX_FMT_NONE && nFormats > 0)
            preferredFormat = avFormats[0];
        else if (preferredFormat == AV_PIX_FMT_NONE)
            preferredFormat = AV_PIX_FMT_YUV420P;

#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
        const AVColorRange *avRanges = nullptr;
        int nRanges = 0;
        avcodec_get_supported_config(nullptr,
                                     encoder,
                                     AV_CODEC_CONFIG_COLOR_RANGE,
                                     0,
                                     reinterpret_cast<const void **>(&avRanges),
                                     &nRanges);

        if (avRanges && nRanges > 0)
            context->color_range = avRanges[0];
#endif

        context->pix_fmt = preferredFormat;
        context->width = 640;
        context->height = 480;
        context->framerate = {30, 1};
        context->time_base = {context->framerate.den, context->framerate.num};
        context->bit_rate = 1500000;
        context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

        AVBufferRef *hw_device_ctx = nullptr;
        auto codecLower = codec.toLower();

        if (codecLower.contains("_mediacodec"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_MEDIACODEC, nullptr, nullptr, 0);
        else if (codecLower.contains("_mf"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0);
        else if (codecLower.contains("_nvenc"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_CUDA, nullptr, nullptr, 0);
        else if (codecLower.contains("_qsv"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_QSV, nullptr, nullptr, 0);
        else if (codecLower.contains("_vaapi"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0);
        else if (codecLower.contains("_videotoolbox"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_VIDEOTOOLBOX, nullptr, nullptr, 0);
        else if (codecLower.contains("_vulkan"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_VULKAN, nullptr, nullptr, 0);
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(59, 56, 100)
        else if (codecLower.contains("_amf"))
            av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_AMF, nullptr, nullptr, 0);
#endif

        if (hw_device_ctx)
            context->hw_device_ctx = av_buffer_ref(hw_device_ctx);

        isAvailable = avcodec_open2(context, encoder, nullptr) >= 0;

        if (isAvailable) {
            auto frame = av_frame_alloc();

            if (frame) {
                int imgResult = av_image_alloc(frame->data,
                                               frame->linesize,
                                               context->width,
                                               context->height,
                                               preferredFormat,
                                               0);

                if (imgResult >= 0) {
                    frame->format = context->pix_fmt;
                    frame->width = context->width;
                    frame->height = context->height;
                    frame->pts = 0;

#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 30, 100)
                    frame->duration = 1;
#else
                    frame->pkt_duration = 1;
#endif

                    frame->time_base = {context->framerate.den,
                                        context->framerate.num};

                    avcodec_send_frame(context, frame);
                    av_freep(&frame->data[0]);
                }

                av_frame_free(&frame);
            }

            if (avcodec_send_frame(context, nullptr) >= 0) {
                auto packet = av_packet_alloc();

                if (packet) {
                    while (avcodec_receive_packet(context, packet) >= 0) {
                    }

                    av_packet_free(&packet);
                }
            }
        }

        avcodec_free_context(&context);

        if (hw_device_ctx)
            av_buffer_unref(&hw_device_ctx);
    }

    VideoProbeCache::instance().store(codec, isAvailable);

    if (ffmpegVideoEncAvailableCodecsSize < 32) {
        auto i = ffmpegVideoEncAvailableCodecsSize++;
        ffmpegVideoEncAvailableCodecs[i].codec = encoder->name;
        ffmpegVideoEncAvailableCodecs[i].isAvailable = isAvailable;
    }

    qDebug() << (isAvailable? "Available": "Not available");

    return isAvailable;
}

void VideoEncoderFFmpegElementPrivate::listCodecs()
{
    qInfo() << "Listing the available video codecs";

    QVector<CodecInfo> hwCodecs;
    QVector<CodecInfo> swCodecs;

    auto supportedFormats = PixelFormatsTable::supportedFFPixelFormats();
    void *opaqueCdc = nullptr;
    auto supportedCodecs = FFmpegCodecs::ffCodecs();

    while (auto codec = av_codec_iterate(&opaqueCdc)) {
        if (codec->capabilities & AV_CODEC_CAP_EXPERIMENTAL
            && CODEC_COMPLIANCE > FF_COMPLIANCE_EXPERIMENTAL)
            continue;

        if (!supportedCodecs.contains(codec->id) || !av_codec_is_encoder(codec))
            continue;

        if (FFmpegCodecs::isCodecBanned(codec->name))
            continue;

        if (!this->isAvailable(codec->name))
            continue;

        const AVPixelFormat *avFormats = nullptr;
        int nFormats = 0;

#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
        avcodec_get_supported_config(nullptr,
                                     codec,
                                     AV_CODEC_CONFIG_PIX_FORMAT,
                                     0,
                                     reinterpret_cast<const void **>(&avFormats),
                                     &nFormats);
#else
        avFormats = codec->pix_fmts;

        for (auto fmt = codec->pix_fmts; fmt && *fmt != AV_PIX_FMT_NONE; ++fmt)
            ++nFormats;
#endif

        QVector<AkVideoCaps::PixelFormat> formats;

        for (int i = 0; i < nFormats; i++)
            if (supportedFormats.contains(avFormats[i]))
                formats << PixelFormatsTable::byFFFormat(avFormats[i])->format;

        if (formats.isEmpty()) {
            qWarning() << "Failed to list the supported pixel formats for" << codec->name;

            continue;
        }

        AkPropertyOptions options;
        QMap<QString, AkMenu> menu;
        QMap<QString, QString> units;

        if (codec->priv_class)
            for (auto option = codec->priv_class->option;
                 option;
                 option = av_opt_next(&codec->priv_class, option)) {
                if (option->flags & AV_OPT_FLAG_DEPRECATED)
                    continue;

                auto optionType = this->optionType(option->type);

                if (optionType == AkPropertyOption::OptionType_Unknown)
                    continue;

                QVariant value;
                qreal step = 0.0;

                switch (option->type) {
                    case AV_OPT_TYPE_FLAGS:
                    case AV_OPT_TYPE_INT:
                    case AV_OPT_TYPE_INT64:
                    case AV_OPT_TYPE_CONST:
                    case AV_OPT_TYPE_DURATION:
                    case AV_OPT_TYPE_BOOL:
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(59, 17, 100)
                    case AV_OPT_TYPE_UINT:
#endif
                        value = qint64(option->default_val.i64);
                        step = 1.0;
                        break;
                    case AV_OPT_TYPE_DOUBLE:
                    case AV_OPT_TYPE_FLOAT:
                        value = option->default_val.dbl;
                        step = 0.01;
                        break;
                    case AV_OPT_TYPE_STRING:
                        value = option->default_val.str?
                                    QString(option->default_val.str):
                                    QString();
                        break;
                    case AV_OPT_TYPE_IMAGE_SIZE: {
                        int width = 0;
                        int height = 0;

                        if (!option->default_val.str
                            || av_parse_video_size(&width, &height, option->default_val.str) < 0)
                            value = "";
                        else
                            value = QString("%1x%2")
                                        .arg(width)
                                        .arg(height);

                        break;
                    }
                    case AV_OPT_TYPE_VIDEO_RATE: {
                        AVRational rate;

                        if (!option->default_val.str
                            || av_parse_video_rate(&rate, option->default_val.str) < 0)
                            value = "";
                        else
                            value = QString("%1/%2")
                                        .arg(rate.num)
                                        .arg(rate.den);

                        break;
                    }
                    case AV_OPT_TYPE_COLOR: {
                        uint8_t color[4];

                        if (!option->default_val.str
                            || av_parse_color(color,
                                              option->default_val.str,
                                              -1,
                                              nullptr) < 0) {
                            value = qRgba(0, 0, 0, 0);
                        } else {
                            value = qRgba(color[0], color[1], color[2], color[3]);
                        }

                        break;
                    }
                    case AV_OPT_TYPE_RATIONAL:
                        value = QString("%1/%2")
                                    .arg(option->default_val.q.num)
                                    .arg(option->default_val.q.den);
                        break;
                    default:
                        continue;
                }

                if (option->type == AV_OPT_TYPE_CONST) {
                    AkMenuOption menuOption(option->name,
                                            option->name,
                                            option->help,
                                            value);

                    if (menu.contains(option->unit))
                        menu[option->unit] << menuOption;
                    else
                        menu[option->unit] = {menuOption};
                } else {
                    options << AkPropertyOption(option->name,
                                                option->name,
                                                option->help,
                                                optionType,
                                                option->min,
                                                option->max,
                                                step,
                                                value,
                                                {});
                    units[option->name] = option->unit;
                }
            }

        for (auto &option: options)
            if (units.contains(option.name())) {
                option = {option.name(),
                          option.description(),
                          option.help(),
                          option.type(),
                          option.min(),
                          option.max(),
                          option.step(),
                          option.defaultValue(),
                          menu[units[option.name()]]};
            }

#ifdef HAVE_LIBJPEG_TURBO
        if (QString(codec->name) == "mjpeg") {
            options << AkPropertyOption("quality",
                                        "Quality",
                                        "JPEG compression quality (1-100)",
                                        AkPropertyOption::OptionType_Number,
                                        1,   // min
                                        100, // max
                                        1,   // step
                                        75,  // default
                                        {}); // menu
        }
#endif

        QString description = QString(codec->long_name).isEmpty()?
                                QString(codec->name):
                                QString(codec->long_name);

#ifdef USE_JNI
        if (QString(codec->name).contains("mediacodec")) {
            auto ndkCodecs = this->listNDKCodecsForMime(codec,
                                                        description,
                                                        options,
                                                        formats);
            if (ndkCodecs.isEmpty())
                continue;

            for (auto &ndkCodec :ndkCodecs)
                if (ndkCodec.isHardware)
                    hwCodecs << ndkCodec;
                else
                    swCodecs << ndkCodec;

            continue;
        }
#endif

        QVector<AkVideoEncoder::BitrateMode> bitrateModes;

        if (QString(codec->name).contains("mediacodec"))
            bitrateModes << AkVideoEncoder::BitrateMode_CBR;
        else
            bitrateModes << AkVideoEncoder::BitrateMode_VBR
                         << AkVideoEncoder::BitrateMode_CBR;

        if (codec->capabilities & (AV_CODEC_CAP_HARDWARE | AV_CODEC_CAP_HYBRID)) {
            hwCodecs << CodecInfo {QString(codec->name),
                                   description,
                                   FFmpegCodecs::byFFCodecID(codec->id)->codecID,
                                   formats,
                                   bitrateModes,
                                   options,
                                   true};
        } else {
            swCodecs << CodecInfo {QString(codec->name),
                                   description,
                                   FFmpegCodecs::byFFCodecID(codec->id)->codecID,
                                   formats,
                                   bitrateModes,
                                   options,
                                   false};
        }
    }

    this->m_codecs = hwCodecs + swCodecs;

    qInfo() << "Video codecs found:";

    for (auto &info: this->m_codecs)
        qInfo() << QString("    %1 (%2)").arg(info.name).arg(info.description).toStdString().c_str();
}

void VideoEncoderFFmpegElementPrivate::adjustDefaults()
{
    auto setDefaultValue = [] (AkPropertyOption &option,
                               const QVariant &defaultValue) {
        option = {option.name(),
                  option.description(),
                  option.help(),
                  option.type(),
                  option.min(),
                  option.max(),
                  option.step(),
                  defaultValue,
                  option.menu()};
    };

    auto menuOption = [] (const AkMenu &menu, const QString &option) -> QVariant {
        auto it = std::find_if(menu.constBegin(),
                               menu.constEnd(),
                               [&option] (const AkMenuOption &menuOption) {
            return menuOption.name() == option;
        });

        if (it == menu.constEnd())
            return {};

        return it->value();
    };

    auto setMenu = [] (AkPropertyOption &option,
                       const AkMenu &menu) {
        option = {option.name(),
                  option.description(),
                  option.help(),
                  option.type(),
                  option.min(),
                  option.max(),
                  option.step(),
                  option.defaultValue(),
                  menu};
    };

    for (auto &codec: this->m_codecs) {
        if (codec.name == "mjpeg") {
            for (auto &option: codec.options)
                if (option.name() == "huffman")
                    setDefaultValue(option, menuOption(option.menu(), "default"));
                else if (option.name() == "force_duplicated_matrix")
                    setDefaultValue(option, true);
        } else if (codec.name == "libvpx" || codec.name == "libvpx-vp9") {
            for (auto &option: codec.options) {
                if (option.name() == "quality")
                    setDefaultValue(option, menuOption(option.menu(), "realtime"));
                else if (option.name() == "deadline")
                    setDefaultValue(option, menuOption(option.menu(), "realtime"));
                else if (option.name() == "speed")
                    setDefaultValue(option, codec.name == "libvpx"? 16: 9);
            }
        } else if (codec.name == "libaom-av1") {
            for (auto &option: codec.options) {
                if (option.name() == "usage")
                    setDefaultValue(option, menuOption(option.menu(), "realtime"));
            }
        } else if (codec.name == "av1_amf") {
            for (auto &option: codec.options)
                if (option.name() == "usage")
                    setDefaultValue(option, menuOption(option.menu(), "ultralowlatency"));
                else if (option.name() == "quality")
                    setDefaultValue(option, menuOption(option.menu(), "speed"));
                else if (option.name() == "preset")
                    setDefaultValue(option, menuOption(option.menu(), "speed"));
                else if (option.name() == "latency")
                    setDefaultValue(option, menuOption(option.menu(), "real_time"));
        } else if (codec.name == "av1_nvenc") {
            for (auto &option: codec.options)
                if (option.name() == "preset")
                    setDefaultValue(option, menuOption(option.menu(), "fast"));
                else if (option.name() == "tune")
                    setDefaultValue(option, menuOption(option.menu(), "ull"));
        } else if (codec.name == "av1_mf") {
            for (auto &option: codec.options)
                if (option.name() == "scenario")
                    setDefaultValue(option, menuOption(option.menu(), "live_streaming"));
        } else if (codec.name == "libx264"
                   || codec.name == "libx264rgb"
                   || codec.name == "libx265") {
            for (auto &option: codec.options)
                if (option.name() == "preset") {
                    setDefaultValue(option, "ultrafast");

                    if (option.menu().isEmpty()) {
                        static const char *ffx264EncPresets[] = {
                            "ultrafast",
                            "superfast",
                            "veryfast",
                            "faster",
                            "fast",
                            "medium",
                            "slow",
                            "slower",
                            "veryslow",
                            "placebo",
                            nullptr
                        };

                        AkMenu menu;

                        for (auto preset = ffx264EncPresets; *preset; preset++)
                            menu << AkMenuOption(*preset, *preset, "", *preset);

                        setMenu(option, menu);
                    }
                } else if (option.name() == "tune") {
                    setDefaultValue(option, "zerolatency");

                    if (option.menu().isEmpty()) {
                        static const char *ffx264EncTunes[] = {
                            "film",
                            "animation",
                            "grain",
                            "stillimage",
                            "psnr",
                            "ssim",
                            "fastdecode",
                            "zerolatency",
                            nullptr
                        };

                        AkMenu menu;

                        for (auto tune = ffx264EncTunes; *tune; tune++)
                            menu << AkMenuOption(*tune, *tune, "", *tune);

                        setMenu(option, menu);
                    }
                }
        } else if (codec.name == "h264_amf") {
            for (auto &option: codec.options)
                if (option.name() == "usage")
                    setDefaultValue(option, menuOption(option.menu(), "ultralowlatency"));
                else if (option.name() == "quality")
                    setDefaultValue(option, menuOption(option.menu(), "speed"));
                else if (option.name() == "preset")
                    setDefaultValue(option, menuOption(option.menu(), "speed"));
                else if (option.name() == "latency")
                    setDefaultValue(option, true);
        } else if (codec.name == "h264_nvenc") {
            for (auto &option: codec.options)
                if (option.name() == "preset")
                    setDefaultValue(option, menuOption(option.menu(), "fast"));
                else if (option.name() == "tune")
                    setDefaultValue(option, menuOption(option.menu(), "ull"));
        } else if (codec.name == "h264_qsv") {
            for (auto &option: codec.options)
                if (option.name() == "veryfast")
                    setDefaultValue(option, menuOption(option.menu(), "ll"));
                else if (option.name() == "scenario")
                    setDefaultValue(option, menuOption(option.menu(), "livestreaming"));
        } else if (codec.name == "h264_mf") {
            for (auto &option: codec.options)
                if (option.name() == "scenario")
                    setDefaultValue(option, menuOption(option.menu(), "live_streaming"));
        }
    }
}

AkPropertyOption::OptionType VideoEncoderFFmpegElementPrivate::optionType(AVOptionType avType) const
{
    static const struct
    {
        AVOptionType avType;
        AkPropertyOption::OptionType type;
    } ffmpegVideoEncCodecOptionTypes [] = {
        {AV_OPT_TYPE_BOOL      , AkPropertyOption::OptionType_Boolean  },
        {AV_OPT_TYPE_COLOR     , AkPropertyOption::OptionType_Color    },
        {AV_OPT_TYPE_CONST     , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_DOUBLE    , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_DURATION  , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_FLAGS     , AkPropertyOption::OptionType_Flags    },
        {AV_OPT_TYPE_FLOAT     , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_IMAGE_SIZE, AkPropertyOption::OptionType_ImageSize},
        {AV_OPT_TYPE_INT       , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_INT64     , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_RATIONAL  , AkPropertyOption::OptionType_Frac     },
        {AV_OPT_TYPE_STRING    , AkPropertyOption::OptionType_String   },
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(59, 17, 100)
        {AV_OPT_TYPE_UINT      , AkPropertyOption::OptionType_Number   },
#endif
        {AV_OPT_TYPE_UINT64    , AkPropertyOption::OptionType_Number   },
        {AV_OPT_TYPE_VIDEO_RATE, AkPropertyOption::OptionType_Frac     },
        {AVOptionType(0)       , AkPropertyOption::OptionType_Unknown  },
    };

    auto type = ffmpegVideoEncCodecOptionTypes;

    for (; type->type != AkPropertyOption::OptionType_Unknown; ++type)
        if (type->avType == avType)
            return type->type;

    return type->type;
}

AVDictionary *VideoEncoderFFmpegElementPrivate::readCodecOptions() const
{
    AVDictionary *options = nullptr;

    auto codec
            = std::find_if(this->m_codecs.constBegin(),
                           this->m_codecs.constEnd(),
                           [this] (const CodecInfo &codec) -> bool {
        return codec.name == self->codec();
    });

    if (codec == this->m_codecs.constEnd())
        return nullptr;

    for (auto &option: codec->options) {
        if (!self->isOptionSet(option.name()))
            continue;

        auto value = self->optionValue(option.name()).toString();
        av_dict_set(&options,
                    option.name().toStdString().c_str(),
                    value.isEmpty()? nullptr: value.toStdString().c_str(),
                    0);
    }

    return options;
}

bool VideoEncoderFFmpegElementPrivate::init()
{
    this->uninit();

    auto codecName = self->codec();

    qInfo() << "Initilizing" << codecName << "codec";
    auto inputCaps = self->inputCaps();

    if (!inputCaps) {
        qCritical() << "Invalid input format.";

        return false;
    }

    auto encoder =
            avcodec_find_encoder_by_name(codecName.toStdString().c_str());

    if (!encoder) {
        qCritical() << "Encoder not found";

        return false;
    }

    this->m_context = avcodec_alloc_context3(encoder);

    if (!this->m_context) {
        qCritical() << "Context not created";

        return false;
    }

    this->m_context->pix_fmt =
        PixelFormatsTable::byFormat(this->m_videoConverter.outputCaps().format())->ffFormat;
    this->m_context->width = this->m_videoConverter.outputCaps().width();
    this->m_context->height = this->m_videoConverter.outputCaps().height();
    this->m_context->framerate =
        {int(this->m_videoConverter.outputCaps().fps().num()),
         int(this->m_videoConverter.outputCaps().fps().den())};
    this->m_context->time_base = {this->m_context->framerate.den,
                                  this->m_context->framerate.num};

    auto it = std::find_if(this->m_codecs.constBegin(),
                           this->m_codecs.constEnd(),
                           [&codecName] (const CodecInfo &codec) -> bool {
                               return codec.name == codecName;
                           });
    QVector<AkVideoEncoder::BitrateMode> bitrateModes;

    if (it != this->m_codecs.constEnd())
        bitrateModes = it->bitrateModes;

    if (bitrateModes.isEmpty()) {
        qCritical() << "Can't guess the bitrate modes supported by" << codecName;
        avcodec_free_context(&this->m_context);
        this->m_context = nullptr;

        return false;
    }

    auto bitrateMode = self->bitrateMode();

    if (!bitrateModes.contains(bitrateMode))
        bitrateMode = bitrateModes.first();

    switch (bitrateMode) {
        case AkVideoEncoder::BitrateMode_CBR:
            this->m_context->bit_rate     = self->bitrate();
            this->m_context->rc_min_rate  = self->bitrate();
            this->m_context->rc_max_rate  = self->bitrate();
            this->m_context->rc_buffer_size = 2 * self->bitrate(); // buffer = 2s

            break;

        case AkVideoEncoder::BitrateMode_VBR:
        default:
            this->m_context->bit_rate     = self->bitrate();
            this->m_context->rc_min_rate  = 0;
            this->m_context->rc_max_rate  = 0;
            this->m_context->rc_buffer_size = 0;

            break;
    }

    this->m_context->gop_size =
        qMax(self->gop() * this->m_videoConverter.outputCaps().fps().num()
        / (1000 * this->m_videoConverter.outputCaps().fps().den()), 1);

    if (this->m_globalHeaders)
        this->m_context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
    const AVColorRange *avRanges = nullptr;
    int nRanges = 0;
    avcodec_get_supported_config(nullptr,
                                 encoder,
                                 AV_CODEC_CONFIG_COLOR_RANGE,
                                 0,
                                 reinterpret_cast<const void **>(&avRanges),
                                 &nRanges);

    if (avRanges && nRanges > 0)
        this->m_context->color_range = avRanges[0];
#endif

    auto codecLower = codecName.toLower();
    AVBufferRef *hw_device_ctx = nullptr;
    AVBufferRef *hw_frames_ctx = nullptr;
    bool isPureHardware = false;

    if (codecLower.contains("_mediacodec"))
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_MEDIACODEC, nullptr, nullptr, 0);
    else if (codecLower.contains("_mf"))
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0);
    else if (codecLower.contains("_nvenc"))
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_CUDA, nullptr, nullptr, 0);
    else if (codecLower.contains("_qsv"))
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_QSV, nullptr, nullptr, 0);
    else if (codecLower.contains("_vaapi")) {
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0);
        isPureHardware = true;
    } else if (codecLower.contains("_videotoolbox"))
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_VIDEOTOOLBOX, nullptr, nullptr, 0);
    else if (codecLower.contains("_vulkan")) {
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_VULKAN, nullptr, nullptr, 0);
        isPureHardware = true;
    }
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(59, 56, 100)
    else if (codecLower.contains("_amf"))
        av_hwdevice_ctx_create(&hw_device_ctx, AV_HWDEVICE_TYPE_AMF, nullptr, nullptr, 0);
#endif

    if (hw_device_ctx) {
        this->m_context->hw_device_ctx = av_buffer_ref(hw_device_ctx);

        if (isPureHardware) {
            hw_frames_ctx = av_hwframe_ctx_alloc(hw_device_ctx);
            AVHWFramesContext *frames_ctx = (AVHWFramesContext *)hw_frames_ctx->data;
            frames_ctx->format = codecName.contains("_vaapi")?
                                        AV_PIX_FMT_VAAPI:
                                        AV_PIX_FMT_VULKAN;
            frames_ctx->sw_format = this->m_context->pix_fmt;
            frames_ctx->width = this->m_context->width;
            frames_ctx->height = this->m_context->height;
            frames_ctx->initial_pool_size = 10;

            if (av_hwframe_ctx_init(hw_frames_ctx) >= 0) {
                this->m_context->hw_frames_ctx = av_buffer_ref(hw_frames_ctx);
                this->m_context->pix_fmt = frames_ctx->format;
            } else {
                qCritical() << "Failed to init hardware frames context";
                av_buffer_unref(&hw_frames_ctx);
            }
        }
    }

    auto options = this->readCodecOptions();

    if (codecName.contains("mediacodec")) {
        av_dict_set(&options, "ndk_codec", "1", 0);

        if (this->m_context->codec->id == AV_CODEC_ID_H264
            || this->m_context->codec->id == AV_CODEC_ID_HEVC)
            av_dict_set(&options, "ndk_async", "1", 0);
        else
            av_dict_set(&options, "ndk_async", "0", 0);

        if (bitrateMode == AkVideoEncoder::BitrateMode_CBR)
            av_dict_set(&options, "bitrate_mode", "cbr", 0);
        else
            av_dict_set(&options, "bitrate_mode", "vbr", 0);
    }

    int result = avcodec_open2(this->m_context, encoder, &options);
    av_dict_free(&options);

    if (hw_device_ctx)
        av_buffer_unref(&hw_device_ctx);

    if (hw_frames_ctx)
        av_buffer_unref(&hw_frames_ctx);

    if (result < 0) {
        char error[1024];
        av_strerror(result, error, 1024);
        qCritical() << "Failed to open" << codecName << "codec:" << error;
        avcodec_free_context(&this->m_context);
        this->m_context = nullptr;

        return false;
    }

#ifdef HAVE_LIBJPEG_TURBO
    if (self->codec() == "mjpeg") {
        if (!this->initTurboJpeg())
            qWarning() << "TurboJPEG not available, falling back to FFmpeg MJPEG encoder";
    }
#endif

    this->updateHeaders();
    self->restartFpsControl();

    this->m_encodedTimePts = 0;
    this->m_initialized = true;
    this->startFrameProcessingThread();

    return true;
}

void VideoEncoderFFmpegElementPrivate::uninit()
{
    this->stopFrameProcessingThread();

    QMutexLocker mutexLocker(&this->m_mutex);

    if (!this->m_initialized)
        return;

    this->m_initialized = false;

    if (this->m_context) {
        auto result = avcodec_send_frame(this->m_context, nullptr);

        if (result >= 0) {
            auto packet = av_packet_alloc();

            while (avcodec_receive_packet(this->m_context, packet) >= 0)
                this->sendFrame(packet);

            av_packet_free(&packet);
        } else {
            char error[1024];
            av_strerror(result, error, 1024);
            qCritical() << "Failed to encode the frame:" << error;
        }

        if (this->m_context->hw_device_ctx)
            av_buffer_unref(&this->m_context->hw_device_ctx);

        if (this->m_context->hw_frames_ctx)
            av_buffer_unref(&this->m_context->hw_frames_ctx);

        avcodec_free_context(&this->m_context);
        this->m_context = nullptr;
    }

    this->m_codecParameters.clear();
    self->restartFpsControl();

#ifdef HAVE_LIBJPEG_TURBO
    this->uninitTurboJpeg();
#endif

    this->m_paused = false;
}

void VideoEncoderFFmpegElementPrivate::startFrameProcessingThread()
{
    this->stopFrameProcessingThread();

    this->m_runFrameProcessingLoop = true;
    this->m_frameProcessingThread =
            QThread::create([this] () { this->frameProcessingLoop(); });
    this->m_frameProcessingThread->start();
}

void VideoEncoderFFmpegElementPrivate::stopFrameProcessingThread()
{
    if (!this->m_frameProcessingThread)
        return;

    {
        QMutexLocker locker(&this->m_frameQueueMutex);
        this->m_runFrameProcessingLoop = false;
        this->m_frameQueue.clear();
        this->m_frameQueueCondition.wakeAll();
    }

    this->m_frameProcessingThread->wait();
    delete this->m_frameProcessingThread;
    this->m_frameProcessingThread = nullptr;
}

void VideoEncoderFFmpegElementPrivate::frameProcessingLoop()
{
    forever {
        AkVideoPacket packet;

        {
            QMutexLocker locker(&this->m_frameQueueMutex);

            while (this->m_runFrameProcessingLoop && this->m_frameQueue.isEmpty())
                this->m_frameQueueCondition.wait(&this->m_frameQueueMutex);

            if (!this->m_runFrameProcessingLoop && this->m_frameQueue.isEmpty())
                break;

            packet = this->m_frameQueue.dequeue();
        }

        this->processFrame(packet);
    }
}

void VideoEncoderFFmpegElementPrivate::processFrame(const AkVideoPacket &packet)
{
    QMutexLocker mutexLocker(&this->m_mutex);

    if (this->m_paused || !this->m_initialized)
        return;

    if (self->checkDiscardFrame(packet))
        return;

    this->m_videoConverter.begin();
    auto src = this->m_videoConverter.convert(packet);
    this->m_videoConverter.end();

    if (!src)
        return;

    self->applyRegulateFps(src);
}

void VideoEncoderFFmpegElementPrivate::updateHeaders()
{
    QByteArray headers;
    QDataStream ds(&headers, QIODeviceBase::WriteOnly);
    ds << quint64(this->m_context->codec);
    this->m_codecParameters =
            AVCodecParametersPtr(avcodec_parameters_alloc(),
                                 [] (AVCodecParameters *parameters) {
        avcodec_parameters_free(&parameters);
    });
    auto result =
            avcodec_parameters_from_context(this->m_codecParameters.data(),
                                            this->m_context);

    if (result < 0) {
        char error[1024];
        av_strerror(result, error, 1024);
        qCritical() << "Failed to read the codec parameters:" << error;

        return;
    }
    ds.writeRawData(reinterpret_cast<char *>(this->m_codecParameters.data()),
                    sizeof(AVCodecParameters));

    if (this->m_headers == headers)
        return;

    this->m_headers = headers;
    emit self->headersChanged(headers);
}

void VideoEncoderFFmpegElementPrivate::updateOutputCaps()
{
    auto inputCaps = self->inputCaps();

    if (!inputCaps) {
        if (!this->m_outputCaps)
            return;

        this->m_outputCaps = AkCompressedVideoCaps();
        emit self->outputCapsChanged(this->m_outputCaps);

        return;
    }

    auto codecID = self->codecID(self->codec());

    if (codecID == AkCompressedVideoCaps::VideoCodecID_unknown) {
        if (!this->m_outputCaps)
            return;

        this->m_outputCaps = AkCompressedVideoCaps();
        emit self->outputCapsChanged(this->m_outputCaps);

        return;
    }

    auto it = std::find_if(this->m_codecs.constBegin(),
                           this->m_codecs.constEnd(),
                           [this] (const CodecInfo &codec) -> bool {
        return codec.name == self->codec();
    });

    if (it == this->m_codecs.constEnd()) {
        if (!this->m_outputCaps)
            return;

        this->m_outputCaps = AkCompressedVideoCaps();
        emit self->outputCapsChanged(this->m_outputCaps);

        return;
    }

    AkVideoCaps::PixelFormat format =
            it->formats.contains(inputCaps.format())?
                inputCaps.format():
                it->formats.first();

#ifdef HAVE_LIBJPEG_TURBO
    if (self->codec() == "mjpeg")
        format = AkVideoCaps::Format_yuv420p;
#endif

    auto fps = inputCaps.fps();

    if (!fps)
        fps = {30, 1};

    this->m_videoConverter.setOutputCaps({format,
                                          inputCaps.width(),
                                          inputCaps.height(),
                                          fps});
    AkCompressedVideoCaps outputCaps(codecID,
                                     this->m_videoConverter.outputCaps(),
                                     self->bitrate());

    if (this->m_outputCaps == outputCaps)
        return;

    this->m_outputCaps = outputCaps;
    emit self->outputCapsChanged(outputCaps);
}

void VideoEncoderFFmpegElementPrivate::encodeFrame(const AkVideoPacket &src)
{
    this->m_id = src.id();
    this->m_index = src.index();

#ifdef HAVE_LIBJPEG_TURBO
    if (this->m_useTurboJpeg && self->codec() == "mjpeg") {
        AVPacket avPacket = {};
        avPacket.pts = AV_NOPTS_VALUE;
        avPacket.dts = AV_NOPTS_VALUE;
        avPacket.pos = -1;
        avPacket.time_base = av_make_q(0, 1);
        avPacket.data = nullptr;
        avPacket.size = 0;

        if (this->compressWithTurbo(src, &avPacket)) {
            this->sendFrame(&avPacket);
            this->m_encodedTimePts = src.pts() + src.duration();
            emit self->encodedTimePtsChanged(this->m_encodedTimePts);

            return;
        } else {
            qWarning() << "TurboJPEG compression failed, falling back to FFmpeg";
        }
    }
#endif

    AVPixelFormat sw_format = this->m_context->pix_fmt;

    if (this->m_context->hw_frames_ctx)
        sw_format = reinterpret_cast<AVHWFramesContext *>(this->m_context->hw_frames_ctx->data)->sw_format;

    auto sw_frame = av_frame_alloc();

    for (int plane = 0; plane < src.planes(); ++plane) {
        sw_frame->linesize[plane] = src.lineSize(plane);
        sw_frame->data[plane] = const_cast<quint8 *>(src.constPlane(plane));
    }

    sw_frame->format = sw_format;
    sw_frame->width = this->m_context->width;
    sw_frame->height = this->m_context->height;
    sw_frame->pts = src.pts();

#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 30, 100)
    sw_frame->duration = src.duration();
#else
    sw_frame->pkt_duration = src.duration();
#endif

    sw_frame->time_base = this->m_context->time_base;

    AVFrame *frame_to_encode = nullptr;

    if (this->m_context->hw_frames_ctx) {
        frame_to_encode = av_frame_alloc();
        frame_to_encode->format = this->m_context->pix_fmt;
        frame_to_encode->width = this->m_context->width;
        frame_to_encode->height = this->m_context->height;
        frame_to_encode->pts = src.pts();

#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 30, 100)
        frame_to_encode->duration = src.duration();
#else
        frame_to_encode->pkt_duration = src.duration();
#endif

        frame_to_encode->time_base = this->m_context->time_base;

        if (av_hwframe_get_buffer(this->m_context->hw_frames_ctx, frame_to_encode, 0) < 0) {
            qCritical() << "Failed to allocate hardware frame buffer";
            av_frame_free(&frame_to_encode);
            av_frame_free(&sw_frame);

            return;
        }

        if (av_hwframe_transfer_data(frame_to_encode, sw_frame, 0) < 0) {
            qCritical() << "Failed to transfer data to hardware frame";
            av_frame_free(&frame_to_encode);
            av_frame_free(&sw_frame);

            return;
        }
    } else {
        frame_to_encode = sw_frame;
    }

    int send_result = avcodec_send_frame(this->m_context, frame_to_encode);

    if (send_result == AVERROR(EAGAIN)) {
        auto packet = av_packet_alloc();

        while (avcodec_receive_packet(this->m_context, packet) >= 0)
            this->sendFrame(packet);

        av_packet_free(&packet);
        send_result = avcodec_send_frame(this->m_context, frame_to_encode);
    }

    if (frame_to_encode && frame_to_encode != sw_frame)
        av_frame_free(&frame_to_encode);

    av_frame_free(&sw_frame);

    auto packet = av_packet_alloc();

    while (avcodec_receive_packet(this->m_context, packet) >= 0)
        this->sendFrame(packet);

    av_packet_free(&packet);

    if (send_result < 0 && send_result != AVERROR(EAGAIN)) {
        char error[1024];
        av_strerror(send_result, error, 1024);
        qCritical() << "Failed to encode the frame:" << error;
    }

    this->m_encodedTimePts = src.pts() + src.duration();
    emit self->encodedTimePtsChanged(this->m_encodedTimePts);
}

void VideoEncoderFFmpegElementPrivate::sendFrame(const AVPacket *avPacket) const
{
    AkCompressedVideoPacket packet(this->m_outputCaps, avPacket->size);

    if (packet.size() > 0)
        memcpy(packet.data(), avPacket->data, packet.size());

    packet.setFlags(avPacket->flags & AV_PKT_FLAG_KEY?
                        AkCompressedVideoPacket::VideoPacketTypeFlag_KeyFrame:
                        AkCompressedVideoPacket::VideoPacketTypeFlag_None);
    packet.setPts(avPacket->pts);
    packet.setDts(avPacket->dts);
    packet.setDuration(avPacket->duration);
    packet.setTimeBase(this->m_outputCaps.rawCaps().fps().invert());
    packet.setId(this->m_id);
    packet.setIndex(this->m_index);

    emit self->oStream(packet);
}

void VideoEncoderFFmpegElementPrivate::ffmpegLogCallback(void *ptr,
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

#ifdef USE_JNI
QVector<CodecInfo> VideoEncoderFFmpegElementPrivate::listNDKCodecsForMime(const AVCodec *codec,
                                                                          const QString &description,
                                                                          const AkPropertyOptions &options,
                                                                          const QVector<AkVideoCaps::PixelFormat> &formats)
{
    QVector<CodecInfo> result;
    QJniEnvironment env;

    auto codecInfo = FFmpegCodecs::byFFCodecID(codec->id);
    qInfo() << "Getting default MediaCodec for" << codec->name << codecInfo->mimeType;

    // 1. Create a minimum MediaFormat for the requested MIME type
    auto jMimeStr = QJniObject::fromString(codecInfo->mimeType);
    auto mediaFormat =
        QJniObject::callStaticObjectMethod("android/media/MediaFormat",
                                           "createVideoFormat",
                                           "(Ljava/lang/String;II)Landroid/media/MediaFormat;",
                                           jMimeStr.object<jstring>(),
                                           640,
                                           480);

    if (!mediaFormat.isValid()) {
        qWarning() << "Failed to create MediaFormat for" << codecInfo->mimeType;

        return result;
    }

    // 2. Instantiate MediaCodecList with REGULAR_CODECS
    // (filters out invalid internal components)
    auto regularCodecsConst =
        QJniObject::getStaticField<jint>("android/media/MediaCodecList",
                                         "REGULAR_CODECS");
    QJniObject mediaCodecList("android/media/MediaCodecList",
                              "(I)V",
                              regularCodecsConst);

    if (!mediaCodecList.isValid()) {
        qWarning() << "Failed to initialize MediaCodecList";

        return result;
    }

    // 3. Obtain the name of the system's default encoder
    auto jDefaultCodecName =
        mediaCodecList.callObjectMethod("findEncoderForFormat",
                                        "(Landroid/media/MediaFormat;)Ljava/lang/String;",
                                        mediaFormat.object());

    if (!jDefaultCodecName.isValid() || jDefaultCodecName.object() == nullptr) {
        qWarning() << "No default encoder found for mime type:" << codecInfo->mimeType;

        return result;
    }

    auto ndkName = jDefaultCodecName.toString();

    // 4. Obtain the MediaCodecInfo for that default codec to evaluate if it is
    // hardware.
    QJniObject targetCodecInfo;
    auto codecInfos =
        mediaCodecList.callObjectMethod("getCodecInfos",
                                        "()[Landroid/media/MediaCodecInfo;");

    if (codecInfos.isValid()) {
        auto codecArray = static_cast<jobjectArray>(codecInfos.object());
        auto numCodecs = env->GetArrayLength(codecArray);

        for (jsize i = 0; i < numCodecs; ++i) {
            QJniObject codecInfo(env->GetObjectArrayElement(codecArray, i));

            if (codecInfo.isValid()
                && codecInfo.callObjectMethod("getName",
                                              "()Ljava/lang/String;").toString() == ndkName) {
                targetCodecInfo = codecInfo;

                break;
            }
        }
    }

    // 5. Determine if it is hardware accelerated
    bool isHardware = false;
    jint sdkInt = QJniObject::getStaticField<jint>("android/os/Build$VERSION",
                                                   "SDK_INT");

    if (sdkInt >= 29 && targetCodecInfo.isValid()) {
        isHardware =
            targetCodecInfo.callMethod<jboolean>("isHardwareAccelerated",
                                                 "()Z");
    } else {
        isHardware = !ndkName.startsWith("OMX.google.", Qt::CaseInsensitive)
        && !ndkName.startsWith("c2.android.", Qt::CaseInsensitive)
        && !ndkName.startsWith("OMX.SEC.", Qt::CaseInsensitive);
    }

    // 6. Query supported bitrate modes dynamically
    QVector<AkVideoEncoder::BitrateMode> bitrateModes;

    if (targetCodecInfo.isValid()) {
        auto codecCaps = targetCodecInfo.callObjectMethod("getCapabilitiesForType",
                                                          "(Ljava/lang/String;)Landroid/media/MediaCodecInfo$CodecCapabilities;",
                                                          jMimeStr.object<jstring>());

        if (codecCaps.isValid()) {
            auto encoderCaps =
                codecCaps.callObjectMethod("getEncoderCapabilities",
                                           "()Landroid/media/MediaCodecInfo$EncoderCapabilities;");

            if (encoderCaps.isValid()) {
                jint vbrMode = QJniObject::getStaticField<jint>(
                    "android/media/MediaCodecInfo$EncoderCapabilities",
                    "BITRATE_MODE_VBR");
                jint cbrMode = QJniObject::getStaticField<jint>(
                    "android/media/MediaCodecInfo$EncoderCapabilities",
                    "BITRATE_MODE_CBR");

                if (encoderCaps.callMethod<jboolean>("isBitrateModeSupported", "(I)Z", vbrMode))
                    bitrateModes << AkVideoEncoder::BitrateMode_VBR;

                if (encoderCaps.callMethod<jboolean>("isBitrateModeSupported", "(I)Z", cbrMode))
                    bitrateModes << AkVideoEncoder::BitrateMode_CBR;
            }
        }
    }

    if (bitrateModes.isEmpty())
        bitrateModes << AkVideoEncoder::BitrateMode_CBR;

    result << CodecInfo {QString(codec->name),
                         description,
                         FFmpegCodecs::byFFCodecID(codec->id)->codecID,
                         formats,
                         bitrateModes,
                         options,
                         isHardware};

    return result;
}
#endif // USE_JNI

#ifdef HAVE_LIBJPEG_TURBO
int VideoEncoderFFmpegElementPrivate::akFormatToTjPixelFormat(AkVideoCaps::PixelFormat format)
{
    switch (format) {
    case AkVideoCaps::Format_rgb24: return TJPF_RGB;
    case AkVideoCaps::Format_bgr24: return TJPF_BGR;
    case AkVideoCaps::Format_rgba:  return TJPF_RGBA;
    case AkVideoCaps::Format_bgra:  return TJPF_BGRA;
    case AkVideoCaps::Format_rgbx:  return TJPF_RGBX;
    case AkVideoCaps::Format_bgrx:  return TJPF_BGRX;
    case AkVideoCaps::Format_xrgb:  return TJPF_XRGB;
    case AkVideoCaps::Format_xbgr:  return TJPF_XBGR;
    case AkVideoCaps::Format_argb:  return TJPF_ARGB;
    case AkVideoCaps::Format_abgr:  return TJPF_ABGR;
    default:                        return TJPF_RGB;
    }
}

bool VideoEncoderFFmpegElementPrivate::initTurboJpeg()
{
    if (this->m_tjHandle)
        return true;

    this->m_tjHandle = tjInitCompress();

    if (!this->m_tjHandle) {
        qWarning() << "Failed to initialize TurboJPEG compressor";

        return false;
    }

    int width = self->inputCaps().width();
    int height = self->inputCaps().height();
    this->m_tjBuffer.resize(int(tjBufSize(width, height, TJSAMP_420)));

    this->m_useTurboJpeg = true;
    qInfo() << "TurboJPEG initialized for fast MJPEG encoding";

    return true;
}

void VideoEncoderFFmpegElementPrivate::uninitTurboJpeg()
{
    if (this->m_tjHandle) {
        tjDestroy(this->m_tjHandle);
        this->m_tjHandle = nullptr;
    }

    this->m_tjBuffer.clear();
    this->m_useTurboJpeg = false;
}

bool VideoEncoderFFmpegElementPrivate::compressWithTurbo(const AkVideoPacket &src,
                                                          AVPacket *avPacket)
{
    if (!this->m_tjHandle || !src)
        return false;

    auto format = src.caps().format();
    int width = src.caps().width();
    int height = src.caps().height();
    unsigned long jpegSize = 0;
    int rc = -1;
    int quality = qBound(1, self->optionValue("quality").toInt(), 100);

    // Case 1: YUV420P format (the most common)
    if (format == AkVideoCaps::Format_yuv420p && src.planes() >= 3) {
        const unsigned char *yuvPlanes[3] = {
            reinterpret_cast<const unsigned char *>(src.constPlane(0)),
            reinterpret_cast<const unsigned char *>(src.constPlane(1)),
            reinterpret_cast<const unsigned char *>(src.constPlane(2))
        };
        int strides[3] = {
            int(src.lineSize(0)),
            int(src.lineSize(1)),
            int(src.lineSize(2))
        };

        auto dstBuf = reinterpret_cast<unsigned char *>(this->m_tjBuffer.data());

        rc = tjCompressFromYUVPlanes(this->m_tjHandle,
                                      yuvPlanes,
                                      width,
                                      strides,
                                      height,
                                      TJSAMP_420,
                                      &dstBuf,
                                      &jpegSize,
                                      quality,
                                      TJFLAG_FASTDCT | TJFLAG_NOREALLOC);
    }
    // Case 2: RGB/RGBA/etc format
    else {
        int pixelFormat = akFormatToTjPixelFormat(format);
        int pitch = src.lineSize(0);
        const unsigned char *srcBuf = src.constPlane(0);
        auto dstBuf = reinterpret_cast<unsigned char *>(this->m_tjBuffer.data());

        rc = tjCompress2(this->m_tjHandle,
                         srcBuf,
                         width,
                         pitch,
                         height,
                         pixelFormat,
                         &dstBuf,
                         &jpegSize,
                         TJSAMP_420,
                         quality,
                         TJFLAG_FASTDCT | TJFLAG_NOREALLOC);
    }

    if (rc < 0) {
        qWarning() << "TurboJPEG compression failed:" << tjGetErrorStr();

        return false;
    }

    // Fill AVPacket
    avPacket->data = reinterpret_cast<uint8_t *>(this->m_tjBuffer.data());
    avPacket->size = int(jpegSize);
    avPacket->pts = src.pts();
    avPacket->dts = src.pts();
    avPacket->duration = src.duration();
    avPacket->flags = AV_PKT_FLAG_KEY;

    return true;
}
#endif // HAVE_LIBJPEG_TURBO

#include "moc_videoencoderffmpegelement.cpp"
