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

#include <algorithm>
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QSet>
#include <QVector>
#include <QtConcurrent>
#include <QtDebug>
#include <akaudioconverter.h>
#include <akaudiopacket.h>
#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
#include <spa/debug/types.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/audio/type-info.h>
#include <spa/utils/result.h>

#include "audiodevpipewire.h"

#ifndef PW_KEY_OBJECT_SERIAL
#define PW_KEY_OBJECT_SERIAL "object.serial"
#endif

// Maximum time to wait for the device enumeration to finish, in seconds.
#define PIPEWIRE_ENUMERATION_TIMEOUT 5

class SampleFormat
{
    public:
        spa_audio_format pwFormat;
        AkAudioCaps::SampleFormat format;
        bool planar;

        static const SampleFormat *table()
        {
            static const SampleFormat pipewireAudioSampleFormatsTable[] = {
                {SPA_AUDIO_FORMAT_S8     , AkAudioCaps::SampleFormat_s8   , false},
                {SPA_AUDIO_FORMAT_U8     , AkAudioCaps::SampleFormat_u8   , false},
                {SPA_AUDIO_FORMAT_S16_LE , AkAudioCaps::SampleFormat_s16le, false},
                {SPA_AUDIO_FORMAT_S16_BE , AkAudioCaps::SampleFormat_s16be, false},
                {SPA_AUDIO_FORMAT_U16_LE , AkAudioCaps::SampleFormat_u16le, false},
                {SPA_AUDIO_FORMAT_U16_BE , AkAudioCaps::SampleFormat_u16be, false},
                {SPA_AUDIO_FORMAT_S32_LE , AkAudioCaps::SampleFormat_s32le, false},
                {SPA_AUDIO_FORMAT_S32_BE , AkAudioCaps::SampleFormat_s32be, false},
                {SPA_AUDIO_FORMAT_U32_LE , AkAudioCaps::SampleFormat_u32le, false},
                {SPA_AUDIO_FORMAT_U32_BE , AkAudioCaps::SampleFormat_u32be, false},
                {SPA_AUDIO_FORMAT_F32_LE , AkAudioCaps::SampleFormat_fltle, false},
                {SPA_AUDIO_FORMAT_F32_BE , AkAudioCaps::SampleFormat_fltbe, false},
                {SPA_AUDIO_FORMAT_F64_LE , AkAudioCaps::SampleFormat_dblle, false},
                {SPA_AUDIO_FORMAT_F64_BE , AkAudioCaps::SampleFormat_dblbe, false},
                //{SPA_AUDIO_FORMAT_S8P    , AkAudioCaps::SampleFormat_s8   , true },
                //{SPA_AUDIO_FORMAT_U8P    , AkAudioCaps::SampleFormat_u8   , true },
                //{SPA_AUDIO_FORMAT_S16P   , AkAudioCaps::SampleFormat_s16  , true },
                //{SPA_AUDIO_FORMAT_S32P   , AkAudioCaps::SampleFormat_s32  , true },
                //{SPA_AUDIO_FORMAT_F32P   , AkAudioCaps::SampleFormat_flt  , true },
                //{SPA_AUDIO_FORMAT_F64P   , AkAudioCaps::SampleFormat_dbl  , true },
                {SPA_AUDIO_FORMAT_UNKNOWN, AkAudioCaps::SampleFormat_none , false},
            };

            return pipewireAudioSampleFormatsTable;
        }

        static const SampleFormat *byFormat(AkAudioCaps::SampleFormat format,
                                            bool planar)
        {
            auto item = table();

            for (; item->format != AkAudioCaps::SampleFormat_none; ++item)
                if (item->format == format && item->planar == planar)
                    return item;

            return item;
        }

        static const SampleFormat *byPwFormat(spa_audio_format pwFormat)
        {
            auto item = table();

            for (; item->format != AkAudioCaps::SampleFormat_none; ++item)
                if (item->pwFormat == pwFormat)
                    return item;

            return item;
        }

        static bool contains(spa_audio_format pwFormat)
        {
            for (auto item = table(); item->format != AkAudioCaps::SampleFormat_none; ++item)
                if (item->pwFormat == pwFormat)
                    return true;

            return false;
        }
};

struct SequenceParam
{
    uint32_t nodeId;
    uint32_t paramId;
};

struct AudioFormat
{
    AkAudioCaps::SampleFormat format;
    AkAudioCaps::ChannelLayout layout;
    bool planar;
};

using AudioFormats = QVector<AudioFormat>;

#ifdef USE_PIPEWIRE_DYNLOAD
using PwContextConnectType = pw_core *(*)(pw_context *context,
                                          pw_properties *properties,
                                          size_t userDataSize);
using PwContextDestroyType = void (*)(pw_context *context);
using PwContextNewType = pw_context *(*)(pw_loop *mainLoop,
                                         pw_properties *props,
                                         size_t userDataSize);
using PwCoreDisconnectType = int (*)(pw_core *core);
using PwDeinitType = void (*)();
using PwInitType = void (*)(int *argc, char **argv[]);
using PwMainLoopDestroyType = void (*)(pw_main_loop *loop);
using PwMainLoopGetLoopType = pw_loop *(*)(pw_main_loop *loop);
using PwMainLoopNewType = pw_main_loop *(*)(const spa_dict *props);
using PwMainLoopQuitType = int (*)(pw_main_loop *loop);
using PwMainLoopRunType = int (*)(pw_main_loop *loop);
using PwPropertiesNewDictType = pw_properties *(*)(const spa_dict *dict);
using PwProxyAddObjectListenerType = void (*)(pw_proxy *proxy,
                                              spa_hook *listener,
                                              const void *funcs,
                                              void *data);
using PwProxyDestroyType = void (*)(pw_proxy *proxy);
using PwStreamAddListenerType = void (*)(pw_stream *stream,
                                         spa_hook *listener,
                                         const pw_stream_events *events,
                                         void *data);
using PwStreamConnectType = int (*)(pw_stream *stream,
                                    pw_direction direction,
                                    uint32_t targetId,
                                    pw_stream_flags flags,
                                    const spa_pod **params,
                                    uint32_t nParams);
using PwStreamDequeueBufferType = pw_buffer *(*)(pw_stream *stream);
using PwStreamDestroyType = void (*)(pw_stream *stream);
using PwStreamDisconnectType = int (*)(pw_stream *stream);
using PwStreamNewType = pw_stream *(*)(pw_core *core,
                                       const char *name,
                                       pw_properties *props);
using PwStreamQueueBufferType = int (*)(pw_stream *stream, pw_buffer *buffer);
using PwThreadLoopDestroyType = void (*)(pw_thread_loop *loop);
using PwThreadLoopGetLoopType = pw_loop *(*)(pw_thread_loop *loop);
using PwThreadLoopLockType = void (*)(pw_thread_loop *loop);
using PwThreadLoopNewType = pw_thread_loop *(*)(const char *name,
                                                const spa_dict *props);
using PwThreadLoopStartType = int (*)(pw_thread_loop *loop);
using PwThreadLoopStopType = void (*)(pw_thread_loop *loop);
using PwThreadLoopUnlockType = void (*)(pw_thread_loop *loop);
#endif

class AudioDevPipeWirePrivate
{
    public:
        AudioDevPipeWire *self;
        QString m_curDevice;
        QString m_error;
        QString m_defaultSink;
        QString m_defaultSource;
        QMap<uint32_t, QString> m_sinks;
        QMap<uint32_t, QString> m_sources;
        QMap<QString, AudioFormats> m_formats;
        QMap<QString, QString> m_pinDescriptionMap;
        QMap<uint32_t, QString> m_deviceIds;
        QMap<uint32_t, pw_node *> m_deviceNodes;
        QMap<int32_t, SequenceParam> m_sequenceParams;
        QMap<uint32_t, spa_hook> m_nodeHooks;
        QMutex m_mutex;
        QMutex m_streamMutex;
        QWaitCondition m_bufferIsNotEmpty;
        QWaitCondition m_bufferIsNotFull;
        QThreadPool m_threadPool;
        pw_main_loop *m_pwDevicesLoop {nullptr};
        pw_thread_loop *m_pwStreamLoop {nullptr};
        pw_context *m_pwStreamContext {nullptr};
        pw_core *m_pwDeviceCore {nullptr};
        pw_core *m_pwStreamCore {nullptr};
        pw_registry *m_pwRegistry {nullptr};
        pw_stream *m_pwStream {nullptr};
        spa_hook m_coreHook;
        spa_hook m_deviceHook;
        spa_hook m_streamHook;
        AkAudioCaps m_deviceCaps;
        QByteArray m_buffers;
        AkAudioConverter m_audioConvert;
        size_t m_maxBufferSize {0};
        bool m_isCapture {false};
        QMap<uint32_t, QString> m_deviceSerials;
        QSet<uint32_t> m_sourceNodes;
        QSet<uint32_t> m_nodesAwaitingInfo;
        QString m_metadataDefaultSink;
        QString m_metadataDefaultSource;
        pw_proxy *m_pwMetadata {nullptr};
        spa_hook m_metadataHook;
        bool m_barrierDone {false};
        int m_outstandingSyncs {0};

        // PipeWire function pointers

#ifdef USE_PIPEWIRE_DYNLOAD
        QLibrary m_pipeWireLib {"pipewire-0.3"};

        PwContextConnectType m_pwContextConnect {nullptr};
        PwContextDestroyType m_pwContextDestroy {nullptr};
        PwContextNewType m_pwContextNew {nullptr};
        PwCoreDisconnectType m_pwCoreDisconnect {nullptr};
        PwDeinitType m_pwDeinit {nullptr};
        PwInitType m_pwInit {nullptr};
        PwMainLoopDestroyType m_pwMainLoopDestroy {nullptr};
        PwMainLoopGetLoopType m_pwMainLoopGetLoop {nullptr};
        PwMainLoopNewType m_pwMainLoopNew {nullptr};
        PwMainLoopQuitType m_pwMainLoopQuit {nullptr};
        PwMainLoopRunType m_pwMainLoopRun {nullptr};
        PwPropertiesNewDictType m_pwPropertiesNewDict {nullptr};
        PwProxyAddObjectListenerType m_pwProxyAddObjectListener {nullptr};
        PwProxyDestroyType m_pwProxyDestroy {nullptr};
        PwStreamAddListenerType m_pwStreamAddListener {nullptr};
        PwStreamConnectType m_pwStreamConnect {nullptr};
        PwStreamDequeueBufferType m_pwStreamDequeueBuffer {nullptr};
        PwStreamDestroyType m_pwStreamDestroy {nullptr};
        PwStreamDisconnectType m_pwStreamDisconnect {nullptr};
        PwStreamNewType m_pwStreamNew {nullptr};
        PwStreamQueueBufferType m_pwStreamQueueBuffer {nullptr};
        PwThreadLoopDestroyType m_pwThreadLoopDestroy {nullptr};
        PwThreadLoopGetLoopType m_pwThreadLoopGetLoop {nullptr};
        PwThreadLoopLockType m_pwThreadLoopLock {nullptr};
        PwThreadLoopNewType m_pwThreadLoopNew {nullptr};
        PwThreadLoopStartType m_pwThreadLoopStart {nullptr};
        PwThreadLoopStopType m_pwThreadLoopStop {nullptr};
        PwThreadLoopUnlockType m_pwThreadLoopUnlock {nullptr};
#endif

        explicit AudioDevPipeWirePrivate(AudioDevPipeWire *self);
        static QStringList uniqueNames(const QMap<uint32_t, QString> &nodes);
        bool isNameInUse(const QString &name) const;
        QString targetObject(const QString &device, bool isCapture) const;
        static void sequenceDone(void *userData, uint32_t id, int seq);
        void readFormats(int seq, const spa_pod *param);
        static void nodeInfoChanged(void *userData,
                                    const struct pw_node_info *info);
        static void nodeParamChanged(void *userData,
                                     int seq,
                                     uint32_t id,
                                     uint32_t index,
                                     uint32_t next,
                                     const struct spa_pod *param);
        static void deviceAdded(void *userData,
                                uint32_t id,
                                uint32_t permissions,
                                const char *type,
                                uint32_t version,
                                const struct spa_dict *props);
        static void deviceRemoved(void *userData, uint32_t id);
        static void onParamChanged(void *userData,
                                   uint32_t id,
                                   const struct spa_pod *param);
        static void onProcess(void *userData);
        static int onMetadataProperty(void *userData,
                                      uint32_t subject,
                                      const char *key,
                                      const char *type,
                                      const char *value);
        static void onEnumerationTimeout(void *userData, uint64_t expirations);
        void bindMetadata(uint32_t id, const char *type, const spa_dict *props);
        void checkEnumerationDone();
        void releaseNodes();
        void updateDevices();
        const spa_pod *buildFormat(struct spa_pod_builder *podBuilder,
                                   spa_audio_format format,
                                   int channels,
                                   int rate) const;

        // PipeWire functions wrappers

        inline pw_core *pwContextConnect(pw_context *context,
                                         pw_properties *properties,
                                         size_t userDataSize) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwContextConnect)
                return this->m_pwContextConnect(context,
                                                properties,
                                                userDataSize);

            return nullptr;
#else
            return pw_context_connect(context, properties, userDataSize);
#endif
        }

        inline void pwContextDestroy(pw_context *context) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwContextDestroy)
                this->m_pwContextDestroy(context);
#else
            pw_context_destroy(context);
#endif
        }

        inline pw_context *pwContextNew(pw_loop *mainLoop,
                                        pw_properties *props,
                                        size_t userDataSize) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwContextNew)
                return this->m_pwContextNew(mainLoop,
                                            props,
                                            userDataSize);

            return nullptr;
#else
            return pw_context_new(mainLoop, props, userDataSize);
#endif
        }

        inline int pwCoreDisconnect(pw_core *core) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwCoreDisconnect)
                return this->m_pwCoreDisconnect(core);

            return 0;
#else
            return pw_core_disconnect(core);
#endif
        }

        inline void pwDeinit() const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwDeinit)
                this->m_pwDeinit();
#else
            pw_deinit();
#endif
        }

        inline void pwInit(int *argc, char **argv[]) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwInit)
                this->m_pwInit(argc, argv);
#else
            pw_init(argc, argv);
#endif
        }

        inline void pwMainLoopDestroy(pw_main_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwMainLoopDestroy)
                this->m_pwMainLoopDestroy(loop);
#else
            pw_main_loop_destroy(loop);
#endif
        }

        inline pw_loop *pwMainLoopGetLoop(pw_main_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwMainLoopGetLoop)
                return this->m_pwMainLoopGetLoop(loop);

            return nullptr;
#else
            return pw_main_loop_get_loop(loop);
#endif
        }

        inline pw_main_loop *pwMainLoopNew(const spa_dict *props) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwMainLoopNew)
                return this->m_pwMainLoopNew(props);

            return nullptr;
#else
            return pw_main_loop_new(props);
#endif
        }

        inline int pwMainLoopQuit(pw_main_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwMainLoopQuit)
                return this->m_pwMainLoopQuit(loop);

            return 0;
#else
            return pw_main_loop_quit(loop);
#endif
        }

        inline int pwMainLoopRun(pw_main_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwMainLoopRun)
                return this->m_pwMainLoopRun(loop);

            return 0;
#else
            return pw_main_loop_run(loop);
#endif
        }

        inline pw_properties *pwPropertiesNewDict(const spa_dict *dict) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwPropertiesNewDict)
                return this->m_pwPropertiesNewDict(dict);

            return nullptr;
#else
            return pw_properties_new_dict(dict);
#endif
        }

        inline void pwProxyAddObjectListener(pw_proxy *proxy,
                                             spa_hook *listener,
                                             const void *funcs,
                                             void *data) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwProxyAddObjectListener)
                this->m_pwProxyAddObjectListener(proxy, listener, funcs, data);
#else
            pw_proxy_add_object_listener(proxy, listener, funcs, data);
#endif
        }

        inline void pwProxyDestroy(pw_proxy *proxy) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwProxyDestroy)
                this->m_pwProxyDestroy(proxy);
#else
            pw_proxy_destroy(proxy);
#endif
        }

        inline void pwStreamAddListener(pw_stream *stream,
                                        spa_hook *listener,
                                        const pw_stream_events *events,
                                        void *data) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamAddListener)
                this->m_pwStreamAddListener(stream,
                                            listener,
                                            events,
                                            data);
#else
            pw_stream_add_listener(stream, listener, events, data);
#endif
        }

        inline int pwStreamConnect(pw_stream *stream,
                                   pw_direction direction,
                                   uint32_t targetId,
                                   pw_stream_flags flags,
                                   const spa_pod **params,
                                   uint32_t nParams) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamConnect)
                return this->m_pwStreamConnect(stream,
                                               direction,
                                               targetId,
                                               flags,
                                               params,
                                               nParams);

            return 0;
#else
            return pw_stream_connect(stream,
                                     direction,
                                     targetId,
                                     flags,
                                     params,
                                     nParams);
#endif
        }

        inline pw_buffer *pwStreamDequeueBuffer(pw_stream *stream) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamDequeueBuffer)
                return this->m_pwStreamDequeueBuffer(stream);

            return nullptr;
#else
            return pw_stream_dequeue_buffer(stream);
#endif
        }

        inline void pwStreamDestroy(pw_stream *stream) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamDestroy)
                this->m_pwStreamDestroy(stream);
#else
            pw_stream_destroy(stream);
#endif
        }

        inline int pwStreamDisconnect(pw_stream *stream) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamDisconnect)
                return this->m_pwStreamDisconnect(stream);

            return 0;
#else
            return pw_stream_disconnect(stream);
#endif
        }

        inline pw_stream *pwStreamNew(pw_core *core,
                                      const char *name,
                                      pw_properties *props) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamNew)
                return this->m_pwStreamNew(core, name, props);

            return nullptr;
#else
            return pw_stream_new(core, name, props);
#endif
        }

        inline int pwStreamQueueBuffer(pw_stream *stream,
                                       pw_buffer *buffer) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamQueueBuffer)
                return this->m_pwStreamQueueBuffer(stream, buffer);

            return 0;
#else
            return pw_stream_queue_buffer(stream, buffer);
#endif
        }

        inline void pwThreadLoopDestroy(pw_thread_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopDestroy)
                this->m_pwThreadLoopDestroy(loop);
#else
            pw_thread_loop_destroy(loop);
#endif
        }

        inline pw_loop *pwThreadLoopGetLoop(pw_thread_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopGetLoop)
                return this->m_pwThreadLoopGetLoop(loop);

            return nullptr;
#else
            return pw_thread_loop_get_loop(loop);
#endif
        }

        inline void pwThreadLoopLock(pw_thread_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopLock)
                this->m_pwThreadLoopLock(loop);
#else
            pw_thread_loop_lock(loop);
#endif
        }

        inline pw_thread_loop *pwThreadLoopNew(const char *name,
                                               const spa_dict *props) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopNew)
                return this->m_pwThreadLoopNew(name, props);

            return nullptr;
#else
            return pw_thread_loop_new(name, props);
#endif
        }

        inline int pwThreadLoopStart(pw_thread_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopStart)
                return this->m_pwThreadLoopStart(loop);

            return 0;
#else
            return pw_thread_loop_start(loop);
#endif
        }

        inline void pwThreadLoopStop(pw_thread_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopStop)
                this->m_pwThreadLoopStop(loop);
#else
            pw_thread_loop_stop(loop);
#endif
        }

        inline void pwThreadLoopUnlock(pw_thread_loop *loop) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwThreadLoopUnlock)
                this->m_pwThreadLoopUnlock(loop);
#else
            pw_thread_loop_unlock(loop);
#endif
        }
};

static const struct pw_core_events pipewireAudioCoreEvents = {
    .version = PW_VERSION_CORE_EVENTS               ,
    .done    = AudioDevPipeWirePrivate::sequenceDone,
};

static const struct pw_metadata_events pipewireAudioMetadataEvents = {
    .version  = PW_VERSION_METADATA_EVENTS                   ,
    .property = AudioDevPipeWirePrivate::onMetadataProperty  ,
};

static const struct pw_node_events pipewireAudioNodeEvents = {
    .version = PW_VERSION_NODE_EVENTS                   ,
    .info    = AudioDevPipeWirePrivate::nodeInfoChanged ,
    .param   = AudioDevPipeWirePrivate::nodeParamChanged,
};

static const struct pw_registry_events pipewireAudioDeviceEvents = {
    .version       = PW_VERSION_REGISTRY_EVENTS            ,
    .global        = AudioDevPipeWirePrivate::deviceAdded  ,
    .global_remove = AudioDevPipeWirePrivate::deviceRemoved,
};

static const struct pw_stream_events pipewireAudioStreamEvents = {
    .version       = PW_VERSION_STREAM_EVENTS               ,
    .param_changed = AudioDevPipeWirePrivate::onParamChanged,
    .process       = AudioDevPipeWirePrivate::onProcess     ,
};

AudioDevPipeWire::AudioDevPipeWire(QObject *parent):
    AudioDev(parent)
{
    this->d = new AudioDevPipeWirePrivate(this);

    auto binDir = QDir(BINDIR).absolutePath();
    QDir appDir = QCoreApplication::applicationDirPath();
    auto pwModulesDir = QDir(PIPEWIRE_MODULES_PATH).absolutePath();
    auto relPwModulesDir = QDir(binDir).relativeFilePath(pwModulesDir);

    if (appDir.cd(relPwModulesDir)) {
        auto path = appDir.absolutePath();
        path.replace("/", QDir::separator());

        if (QFileInfo::exists(path)
            && qEnvironmentVariableIsEmpty("PIPEWIRE_MODULE_DIR"))
            qputenv("PIPEWIRE_MODULE_DIR", path.toLocal8Bit());
    }

    auto spaPluginsDir = QDir(PIPEWIRE_SPA_PLUGINS_PATH).absolutePath();
    auto relSpaPluginsDir = QDir(binDir).relativeFilePath(spaPluginsDir);

    if (appDir.cd(relSpaPluginsDir)) {
        auto path = appDir.absolutePath();
        path.replace("/", QDir::separator());

        if (QFileInfo::exists(path)
            && qEnvironmentVariableIsEmpty("SPA_PLUGIN_DIR"))
            qputenv("SPA_PLUGIN_DIR", path.toLocal8Bit());
    }

    this->d->pwInit(nullptr, nullptr);
    this->d->updateDevices();
}

AudioDevPipeWire::~AudioDevPipeWire()
{
    this->uninit();
    this->d->pwDeinit();
    delete this->d;
}

QString AudioDevPipeWire::error() const
{
    return this->d->m_error;
}

QString AudioDevPipeWire::defaultInput()
{
    QMutexLocker locker(&this->d->m_mutex);
    auto defaultSource = this->d->m_defaultSource;

    if (defaultSource.isEmpty())
        defaultSource = this->d->m_sources.values().value(0);

    return defaultSource;
}

QString AudioDevPipeWire::defaultOutput()
{
    QMutexLocker locker(&this->d->m_mutex);
    auto defaultSink = this->d->m_defaultSink;

    if (defaultSink.isEmpty())
        defaultSink = this->d->m_sinks.values().value(0);

    return defaultSink;
}

QStringList AudioDevPipeWire::inputs()
{
    QMutexLocker locker(&this->d->m_mutex);

    return AudioDevPipeWirePrivate::uniqueNames(this->d->m_sources);
}

QStringList AudioDevPipeWire::outputs()
{
    QMutexLocker locker(&this->d->m_mutex);

    return AudioDevPipeWirePrivate::uniqueNames(this->d->m_sinks);
}

QString AudioDevPipeWire::description(const QString &device)
{
    QMutexLocker locker(&this->d->m_mutex);

    return this->d->m_pinDescriptionMap.value(device);
}

AkAudioCaps AudioDevPipeWire::preferredFormat(const QString &device)
{
    auto sampleFormats = this->supportedFormats(device);

    if (sampleFormats.isEmpty())
        return {};

    auto format = sampleFormats.contains(AkAudioCaps::SampleFormat_s16)?
                      AkAudioCaps::SampleFormat_s16:
                      sampleFormats.first();

    auto channelLayouts = this->supportedChannelLayouts(device);

    if (channelLayouts.isEmpty())
        return {};

    AkAudioCaps caps;

    {
        QMutexLocker locker(&this->d->m_mutex);

        if (this->d->m_sinks.values().contains(device)) {
            auto layout = channelLayouts.contains(AkAudioCaps::Layout_stereo)?
                              AkAudioCaps::Layout_stereo:
                              channelLayouts.first();
            caps = {format, layout, false, 48000};
        } else if (this->d->m_sources.values().contains(device)) {
            auto layout = channelLayouts.contains(AkAudioCaps::Layout_mono)?
                              AkAudioCaps::Layout_mono:
                              channelLayouts.first();
            caps = {format, layout, false, 48000};
        }
    }

    return caps;
}

QList<AkAudioCaps::SampleFormat> AudioDevPipeWire::supportedFormats(const QString &device)
{
    QList<AkAudioCaps::SampleFormat> formats;

    {
        QMutexLocker locker(&this->d->m_mutex);

        for (auto &format: this->d->m_formats.value(device))
            if (!formats.contains(format.format))
                formats << format.format;
    }

    return formats;
}

QList<AkAudioCaps::ChannelLayout> AudioDevPipeWire::supportedChannelLayouts(const QString &device)
{
    QList<AkAudioCaps::ChannelLayout> layouts;

    {
        QMutexLocker locker(&this->d->m_mutex);

        for (auto &format: this->d->m_formats.value(device))
            if (!layouts.contains(format.layout))
                layouts << format.layout;
    }

    return layouts;
}

QList<int> AudioDevPipeWire::supportedSampleRates(const QString &device)
{
    Q_UNUSED(device)

    return this->commonSampleRates().toList();
}

bool AudioDevPipeWire::init(const QString &device, const AkAudioCaps &caps)
{
    this->uninit();
    auto pwFormat = SampleFormat::byFormat(caps.format(), caps.planar());

    if (!pwFormat)
        return false;

    this->d->m_curDevice = device;

    {
        QMutexLocker locker(&this->d->m_mutex);
        this->d->m_isCapture = std::find(this->d->m_sources.cbegin(),
                                         this->d->m_sources.cend(),
                                         device) != this->d->m_sources.cend();
    }

    this->d->m_pwStreamLoop =
        this->d->pwThreadLoopNew("PipeWire audio loop", nullptr);

    if (!this->d->m_pwStreamLoop) {
        this->uninit();
        qCritical() << "Error creating PipeWire audio thread loop:" << strerror(errno);

        return false;
    }

    this->d->m_pwStreamContext =
        this->d->pwContextNew(this->d->pwThreadLoopGetLoop(this->d->m_pwStreamLoop),
                              nullptr,
                              0);

    if (!this->d->m_pwStreamContext) {
        this->uninit();
        qCritical() << "Error creating PipeWire context";

        return false;
    }

    if (this->d->pwThreadLoopStart(this->d->m_pwStreamLoop) < 0) {
        this->uninit();
        qCritical() << "Error starting PipeWire main loop";

        return false;
    }

    this->d->pwThreadLoopLock(this->d->m_pwStreamLoop);

    this->d->m_pwStreamCore =
        this->d->pwContextConnect(this->d->m_pwStreamContext, nullptr, 0);

    if (!this->d->m_pwStreamCore) {
        this->d->pwThreadLoopUnlock(this->d->m_pwStreamLoop);
        this->uninit();
        qCritical() << "Error connecting to the PipeWire file descriptor:" << strerror(errno);

        return false;
    }

#if PW_CHECK_VERSION(0, 3, 44)
    QString target;

    {
        QMutexLocker locker(&this->d->m_mutex);
        target = this->d->targetObject(this->d->m_curDevice,
                                       this->d->m_isCapture);
    }

    char cCurDev[2048];
    snprintf(cCurDev, 2048, "%s", target.toStdString().c_str());
#endif

    spa_dict_item items[] = {
        {PW_KEY_MEDIA_TYPE, "Audio"},
        {PW_KEY_MEDIA_CATEGORY, this->d->m_isCapture? "Capture": "Playback"},
        {PW_KEY_MEDIA_ROLE, "Music"},
#if PW_CHECK_VERSION(0, 3, 44)
        {PW_KEY_TARGET_OBJECT, cCurDev},
#endif
    };

    spa_dict dict = {SPA_DICT_FLAG_SORTED,
                     sizeof(items) / sizeof(items[0]),
                     items};

    this->d->m_pwStream =
            this->d->pwStreamNew(this->d->m_pwStreamCore,
                                 this->d->m_isCapture?
                                     "Webcamoid Audio Capture":
                                     "Webcamoid Audio Playback",
                                 this->d->pwPropertiesNewDict(&dict));
    this->d->pwStreamAddListener(this->d->m_pwStream,
                                 &this->d->m_streamHook,
                                 &pipewireAudioStreamEvents,
                                 this->d);

    QVector<const spa_pod *>params;
    static const size_t bufferSize = 4096;
    uint8_t buffer[bufferSize];
    auto podBuilder = SPA_POD_BUILDER_INIT(buffer, bufferSize);

    params << this->d->buildFormat(&podBuilder,
                                   pwFormat->pwFormat,
                                   caps.channels(),
                                   caps.rate());

    this->d->pwStreamConnect(this->d->m_pwStream,
                             this->d->m_isCapture?
                                 PW_DIRECTION_INPUT:
                                 PW_DIRECTION_OUTPUT,
                             PW_ID_ANY,
                             pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT
                                             | PW_STREAM_FLAG_MAP_BUFFERS
                                             | PW_STREAM_FLAG_RT_PROCESS),
                             params.data(),
                             params.size());
    this->d->pwThreadLoopUnlock(this->d->m_pwStreamLoop);

    return true;
}

AkAudioCaps AudioDevPipeWire::negotiatedCaps() const
{
    return this->d->m_deviceCaps;
}

QByteArray AudioDevPipeWire::read()
{
    QMutexLocker mutexLocker(&this->d->m_mutex);

    if (!this->d->m_pwStream)
        return {};

    if (this->d->m_buffers.isEmpty())
        if (!this->d->m_bufferIsNotEmpty.wait(&this->d->m_mutex, 1000))
            return {};

    auto buffers = this->d->m_buffers;
    this->d->m_buffers.clear();

    return buffers;
}

bool AudioDevPipeWire::write(const AkAudioPacket &packet)
{
    if (!packet)
        return false;

    QMutexLocker mutexLocker(&this->d->m_mutex);

    if (!this->d->m_pwStream)
        return false;

    if (this->d->m_buffers.size() >= this->d->m_maxBufferSize)
        if (!this->d->m_bufferIsNotFull.wait(&this->d->m_mutex, 1000))
            return false;

    auto audioPacket = this->d->m_audioConvert.convert(packet);

    if (!audioPacket)
        return false;

    this->d->m_buffers += QByteArray(audioPacket.constData(),
                                     audioPacket.size());

    return true;
}

bool AudioDevPipeWire::uninit()
{
    if (this->d->m_pwStreamLoop)
        this->d->pwThreadLoopStop(this->d->m_pwStreamLoop);

    if (this->d->m_pwStream) {
        this->d->pwStreamDisconnect(this->d->m_pwStream);
        this->d->pwStreamDestroy(this->d->m_pwStream);
        this->d->m_pwStream = nullptr;
    }

    if (this->d->m_pwStreamContext) {
        this->d->pwContextDestroy(this->d->m_pwStreamContext);
        this->d->m_pwStreamContext = nullptr;
    }

    if (this->d->m_pwStreamLoop) {
        this->d->pwThreadLoopDestroy(this->d->m_pwStreamLoop);
        this->d->m_pwStreamLoop = nullptr;
    }

    this->d->m_buffers.clear();

    return true;
}

void AudioDevPipeWire::updateDevices()
{
    this->d->updateDevices();
}

AudioDevPipeWirePrivate::AudioDevPipeWirePrivate(AudioDevPipeWire *self):
    self(self)
{
#ifdef USE_PIPEWIRE_DYNLOAD
        if (this->m_pipeWireLib.load()) {
            this->m_pwContextConnect = reinterpret_cast<PwContextConnectType>(this->m_pipeWireLib.resolve("pw_context_connect"));
            this->m_pwContextDestroy = reinterpret_cast<PwContextDestroyType>(this->m_pipeWireLib.resolve("pw_context_destroy"));
            this->m_pwContextNew = reinterpret_cast<PwContextNewType>(this->m_pipeWireLib.resolve("pw_context_new"));
            this->m_pwCoreDisconnect = reinterpret_cast<PwCoreDisconnectType>(this->m_pipeWireLib.resolve("pw_core_disconnect"));
            this->m_pwDeinit = reinterpret_cast<PwDeinitType>(this->m_pipeWireLib.resolve("pw_deinit"));
            this->m_pwInit = reinterpret_cast<PwInitType>(this->m_pipeWireLib.resolve("pw_init"));
            this->m_pwMainLoopDestroy = reinterpret_cast<PwMainLoopDestroyType>(this->m_pipeWireLib.resolve("pw_main_loop_destroy"));
            this->m_pwMainLoopGetLoop = reinterpret_cast<PwMainLoopGetLoopType>(this->m_pipeWireLib.resolve("pw_main_loop_get_loop"));
            this->m_pwMainLoopNew = reinterpret_cast<PwMainLoopNewType>(this->m_pipeWireLib.resolve("pw_main_loop_new"));
            this->m_pwMainLoopQuit = reinterpret_cast<PwMainLoopQuitType>(this->m_pipeWireLib.resolve("pw_main_loop_quit"));
            this->m_pwMainLoopRun = reinterpret_cast<PwMainLoopRunType>(this->m_pipeWireLib.resolve("pw_main_loop_run"));
            this->m_pwPropertiesNewDict = reinterpret_cast<PwPropertiesNewDictType>(this->m_pipeWireLib.resolve("pw_properties_new_dict"));
            this->m_pwProxyAddObjectListener = reinterpret_cast<PwProxyAddObjectListenerType>(this->m_pipeWireLib.resolve("pw_proxy_add_object_listener"));
            this->m_pwProxyDestroy = reinterpret_cast<PwProxyDestroyType>(this->m_pipeWireLib.resolve("pw_proxy_destroy"));
            this->m_pwStreamAddListener = reinterpret_cast<PwStreamAddListenerType>(this->m_pipeWireLib.resolve("pw_stream_add_listener"));
            this->m_pwStreamConnect = reinterpret_cast<PwStreamConnectType>(this->m_pipeWireLib.resolve("pw_stream_connect"));
            this->m_pwStreamDequeueBuffer = reinterpret_cast<PwStreamDequeueBufferType>(this->m_pipeWireLib.resolve("pw_stream_dequeue_buffer"));
            this->m_pwStreamDestroy = reinterpret_cast<PwStreamDestroyType>(this->m_pipeWireLib.resolve("pw_stream_destroy"));
            this->m_pwStreamDisconnect = reinterpret_cast<PwStreamDisconnectType>(this->m_pipeWireLib.resolve("pw_stream_disconnect"));
            this->m_pwStreamNew = reinterpret_cast<PwStreamNewType>(this->m_pipeWireLib.resolve("pw_stream_new"));
            this->m_pwStreamQueueBuffer = reinterpret_cast<PwStreamQueueBufferType>(this->m_pipeWireLib.resolve("pw_stream_queue_buffer"));
            this->m_pwThreadLoopDestroy = reinterpret_cast<PwThreadLoopDestroyType>(this->m_pipeWireLib.resolve("pw_thread_loop_destroy"));
            this->m_pwThreadLoopGetLoop = reinterpret_cast<PwThreadLoopGetLoopType>(this->m_pipeWireLib.resolve("pw_thread_loop_get_loop"));
            this->m_pwThreadLoopLock = reinterpret_cast<PwThreadLoopLockType>(this->m_pipeWireLib.resolve("pw_thread_loop_lock"));
            this->m_pwThreadLoopNew = reinterpret_cast<PwThreadLoopNewType>(this->m_pipeWireLib.resolve("pw_thread_loop_new"));
            this->m_pwThreadLoopStart = reinterpret_cast<PwThreadLoopStartType>(this->m_pipeWireLib.resolve("pw_thread_loop_start"));
            this->m_pwThreadLoopStop = reinterpret_cast<PwThreadLoopStopType>(this->m_pipeWireLib.resolve("pw_thread_loop_stop"));
            this->m_pwThreadLoopUnlock = reinterpret_cast<PwThreadLoopUnlockType>(this->m_pipeWireLib.resolve("pw_thread_loop_unlock"));
        }
#endif
}

/* Several nodes can share the same node.name (for example, two audio
 * streams from the same browser), so the lists given to the
 * application must not repeat names.
 */
QStringList AudioDevPipeWirePrivate::uniqueNames(const QMap<uint32_t, QString> &nodes)
{
    QStringList names;

    for (auto &name: nodes)
        if (!names.contains(name))
            names << name;

    return names;
}

/* Data keyed by node.name is shared by every node with that name, so
 * it must live until the last of them disappears.
 */
bool AudioDevPipeWirePrivate::isNameInUse(const QString &name) const
{
    return std::find(this->m_deviceIds.cbegin(),
                     this->m_deviceIds.cend(),
                     name) != this->m_deviceIds.cend();
}

/* Value for PW_KEY_TARGET_OBJECT. The node.name is used when it is
 * unique; when several nodes share it, the object.serial of the
 * first one is used instead, so the choice is deterministic.
 */
QString AudioDevPipeWirePrivate::targetObject(const QString &device, bool isCapture) const
{
    auto &nodes = isCapture? this->m_sources: this->m_sinks;
    int count = 0;
    QString serial;

    for (auto it = nodes.cbegin(); it != nodes.cend(); ++it)
        if (it.value() == device) {
            count++;

            if (serial.isEmpty())
                serial = this->m_deviceSerials.value(it.key());
        }

    return count > 1 && !serial.isEmpty()? serial: device;
}

void AudioDevPipeWirePrivate::sequenceDone(void *userData, uint32_t id, int seq)
{
    Q_UNUSED(id)

    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);
    self->m_sequenceParams.remove(seq - 1);

    // The first sync is the barrier sent right after creating the registry:
    // the server answers it after sending every existing global, so once it
    // is done we know that all the nodes have been bound. Every other sync
    // belongs to a request that updateDevices() is waiting for.
    if (!self->m_barrierDone)
        self->m_barrierDone = true;
    else
        self->m_outstandingSyncs--;

    self->checkEnumerationDone();
}

void AudioDevPipeWirePrivate::checkEnumerationDone()
{
    // The enumeration is complete when the barrier is done, every bound node
    // has reported its info and every EnumFormat request has been answered.
    if (this->m_barrierDone
        && this->m_nodesAwaitingInfo.isEmpty()
        && this->m_outstandingSyncs <= 0
        && this->m_pwDevicesLoop)
        this->pwMainLoopQuit(this->m_pwDevicesLoop);
}

void AudioDevPipeWirePrivate::onEnumerationTimeout(void *userData,
                                                   uint64_t expirations)
{
    Q_UNUSED(expirations)

    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);
    qWarning() << "PipeWire device enumeration timed out";

    if (self->m_pwDevicesLoop)
        self->pwMainLoopQuit(self->m_pwDevicesLoop);
}

int AudioDevPipeWirePrivate::onMetadataProperty(void *userData,
                                                uint32_t subject,
                                                const char *key,
                                                const char *type,
                                                const char *value)
{
    Q_UNUSED(type)

    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);

    if (subject != PW_ID_CORE || !key)
        return 0;

    QString *target = nullptr;

    if (!strcmp(key, "default.audio.sink"))
        target = &self->m_metadataDefaultSink;
    else if (!strcmp(key, "default.audio.source"))
        target = &self->m_metadataDefaultSource;
    else
        return 0;

    // The value is a JSON object like {"name":"<node.name>"}.
    if (value)
        *target = QJsonDocument::fromJson(QByteArray(value))
                      .object()
                      .value("name")
                      .toString();
    else
        target->clear();

    return 0;
}

void AudioDevPipeWirePrivate::bindMetadata(uint32_t id,
                                           const char *type,
                                           const spa_dict *props)
{
    if (this->m_pwMetadata || !props)
        return;

    auto name = spa_dict_lookup(props, PW_KEY_METADATA_NAME);

    if (!name || strcmp(name, "default"))
        return;

    this->m_pwMetadata =
        reinterpret_cast<pw_proxy *>(pw_registry_bind(this->m_pwRegistry,
                                                      id,
                                                      type,
                                                      PW_VERSION_METADATA,
                                                      0));

    if (!this->m_pwMetadata)
        return;

    memset(&this->m_metadataHook, 0, sizeof(spa_hook));
    this->pwProxyAddObjectListener(this->m_pwMetadata,
                                   &this->m_metadataHook,
                                   &pipewireAudioMetadataEvents,
                                   this);

    // The current properties are sent right after binding; wait for them.
    this->m_outstandingSyncs++;
    pw_core_sync(this->m_pwDeviceCore, PW_ID_CORE, 0);
}

void AudioDevPipeWirePrivate::releaseNodes()
{
    for (auto it = this->m_deviceNodes.begin();
         it != this->m_deviceNodes.end();
         ++it) {
        if (this->m_nodeHooks.contains(it.key()))
            spa_hook_remove(&this->m_nodeHooks[it.key()]);

        if (it.value())
            this->pwProxyDestroy(reinterpret_cast<pw_proxy *>(it.value()));
    }

    this->m_deviceNodes.clear();
    this->m_nodeHooks.clear();

    if (this->m_pwMetadata) {
        spa_hook_remove(&this->m_metadataHook);
        this->pwProxyDestroy(this->m_pwMetadata);
        this->m_pwMetadata = nullptr;
    }
}

void AudioDevPipeWirePrivate::readFormats(int seq, const spa_pod *param)
{
    if (SPA_POD_TYPE(param) != SPA_TYPE_Object)
        return;

    spa_media_subtype mediaSubtype = SPA_MEDIA_SUBTYPE_unknown;
    spa_audio_format format = SPA_AUDIO_FORMAT_UNKNOWN;
    int32_t channels = 0;

    if (spa_pod_parse_object(param,
                             SPA_TYPE_OBJECT_Format   , nullptr,
                             SPA_FORMAT_mediaSubtype  , SPA_POD_Id(&mediaSubtype),
                             SPA_FORMAT_AUDIO_format  , SPA_POD_Id(&format),
                             SPA_FORMAT_AUDIO_channels, SPA_POD_Int(&channels)) < 0) {
        return;
    }

    if (!SampleFormat::contains(format))
        return;

    auto &nodeId = this->m_sequenceParams[seq].nodeId;
    auto &deviceId = this->m_deviceIds[nodeId];

    auto fmt = SampleFormat::byPwFormat(format);

    AudioFormat supportedFormat = {
        fmt->format,
        AkAudioCaps::defaultChannelLayout(channels),
        fmt->planar,
    };

    if (this->m_formats.contains(deviceId))
        this->m_formats[deviceId] << supportedFormat;
    else
        this->m_formats[deviceId] = {supportedFormat};
}

void AudioDevPipeWirePrivate::nodeInfoChanged(void *userData,
                                              const pw_node_info *info)
{
    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);

    for (uint32_t i = 0; i < info->n_params; i++) {
        if (!(info->params[i].flags & SPA_PARAM_INFO_READ))
            continue;

        auto &id = info->params[i].id;

        switch (id) {
        case SPA_PARAM_EnumFormat: {
            auto node = self->m_deviceNodes.value(info->id);

            if (!node)
                break;

            auto &deviceId = self->m_deviceIds[info->id];

            if (!self->m_formats.contains(deviceId))
                self->m_formats[deviceId] = {};

            auto seq = pw_node_enum_params(node,
                                           0,
                                           id,
                                           0,
                                           -1,
                                           nullptr);
            self->m_sequenceParams[seq] = {info->id, id};
            pw_core_sync(self->m_pwDeviceCore, PW_ID_CORE, seq);
            self->m_outstandingSyncs++;

            break;
        }

        default:
            break;
        }
    }

    // First info of the node: it has no more work to report to the
    // enumeration, either because it requested its formats above or because
    // it has none to request.
    if (self->m_nodesAwaitingInfo.remove(info->id))
        self->checkEnumerationDone();
}

void AudioDevPipeWirePrivate::nodeParamChanged(void *userData,
                                               int seq,
                                               uint32_t id,
                                               uint32_t index,
                                               uint32_t next,
                                               const spa_pod *param)
{
    Q_UNUSED(id)
    Q_UNUSED(index)
    Q_UNUSED(next)

    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);

    switch (self->m_sequenceParams[seq].paramId) {
    case SPA_PARAM_EnumFormat:
        self->readFormats(seq, param);

        break;

    default:
        break;
    }
}

void AudioDevPipeWirePrivate::deviceAdded(void *userData,
                                          uint32_t id,
                                          uint32_t permissions,
                                          const char *type,
                                          uint32_t version,
                                          const spa_dict *props)
{
    Q_UNUSED(permissions)
    Q_UNUSED(version)

    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);

    if (QString(type) == PW_TYPE_INTERFACE_Metadata) {
        self->bindMetadata(id, type, props);

        return;
    }

    if (QString(type) != PW_TYPE_INTERFACE_Node)
        return;

    if (!props)
        return;

    auto mediaClass = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);

    if (!mediaClass)
        return;

    static const char *pipewireAudioSupportedClasses[] = {
        "Stream/Output/Audio",
        "Stream/Input/Audio/Internal",
        "Audio/Source",
        "Audio/Sink",
        nullptr
    };

    bool classSupported = false;

    for (auto cls = pipewireAudioSupportedClasses; *cls; ++cls)
        if (!strncmp(mediaClass, *cls, 1024)) {
            classSupported = true;

            break;
        }

    if (!classSupported)
        return;

    // A node without name cannot be identified by the application.
    auto nodeName = spa_dict_lookup(props, PW_KEY_NODE_NAME);

    if (!nodeName)
        return;

    auto node =
        reinterpret_cast<pw_node *>(pw_registry_bind(self->m_pwRegistry,
                                                     id,
                                                     type,
                                                     PW_VERSION_NODE,
                                                     0));

    if (!node)
        return;

    auto description = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
    auto serial = spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL);
    bool isSink = QString(mediaClass) == "Audio/Sink";

    if (isSink)
        self->m_sinks[id] = nodeName;
    else
        self->m_sources[id] = nodeName;

    self->m_pinDescriptionMap[nodeName] = description;

    // Nodes sharing a node.name also share their format list: do not discard
    // what a previous node with the same name has already reported.
    if (!self->m_formats.contains(nodeName))
        self->m_formats[nodeName] = {};

    self->m_deviceIds[id] = nodeName;
    self->m_deviceNodes[id] = node;
    self->m_deviceSerials[id] = serial? QString(serial): QString();

    if (QString(mediaClass) == "Audio/Source")
        self->m_sourceNodes << id;

    // Key the listener hook by the node's global id, not by its name: a hook
    // still linked into another proxy's listener list must never be reused,
    // or that list gets corrupted and the next event crashes.
    if (self->m_nodeHooks.contains(id))
        spa_hook_remove(&self->m_nodeHooks[id]);

    self->m_nodeHooks[id] = {};
    auto &hook = self->m_nodeHooks[id];
    self->pwProxyAddObjectListener(reinterpret_cast<pw_proxy *>(node),
                                   &hook,
                                   &pipewireAudioNodeEvents,
                                   self);
    // updateDevices() waits until the node reports its info and, if it has
    // formats to enumerate, until those are received.
    self->m_nodesAwaitingInfo << id;
}

void AudioDevPipeWirePrivate::deviceRemoved(void *userData, uint32_t id)
{
    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);
    auto name = self->m_deviceIds.value(id);

    if (name.isEmpty())
        return;

    bool isSink = self->m_sinks.contains(id);

    if (isSink)
        self->m_sinks.remove(id);
    else
        self->m_sources.remove(id);

    auto node = self->m_deviceNodes.take(id);
    self->m_deviceIds.remove(id);
    self->m_deviceSerials.remove(id);
    self->m_sourceNodes.remove(id);
    self->m_nodesAwaitingInfo.remove(id);

    if (self->m_nodeHooks.contains(id)) {
        spa_hook_remove(&self->m_nodeHooks[id]);
        self->m_nodeHooks.remove(id);
    }

    // The proxy created by pw_registry_bind() is owned by us.
    if (node)
        self->pwProxyDestroy(reinterpret_cast<pw_proxy *>(node));

    // Another node may share this name: keep the shared data for it.
    if (!self->isNameInUse(name)) {
        self->m_pinDescriptionMap.remove(name);
        self->m_formats.remove(name);
    }

    // The lists and the default devices are published when the enumeration
    // ends, see updateDevices().
    self->checkEnumerationDone();
}

void AudioDevPipeWirePrivate::onParamChanged(void *userData,
                                             uint32_t id,
                                             const spa_pod *param)
{
    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);

    if (!param)
        return;

    switch (id) {
    case SPA_PARAM_Format: {
        uint32_t mediaType = 0;
        uint32_t mediaSubtype = 0;

        if (spa_format_parse(param,
                             &mediaType,
                             &mediaSubtype) < 0)
            return;

        if (mediaType != SPA_MEDIA_TYPE_audio ||
            mediaSubtype != SPA_MEDIA_SUBTYPE_raw)
            return;

        spa_audio_info_raw info;

        if (spa_format_audio_raw_parse(param, &info) < 0)
            return;

        auto fmt = SampleFormat::byPwFormat(info.format);
        self->m_deviceCaps = {fmt->format,
                              AkAudioCaps::defaultChannelLayout(info.channels),
                              fmt->planar,
                              int(info.rate)};
        self->m_maxBufferSize = self->self->latency()
                                * self->m_deviceCaps.bps()
                                * info.channels
                                * info.rate
                                / 4000;
        self->m_audioConvert.setOutputCaps(self->m_deviceCaps);
        self->m_audioConvert.reset();

        emit self->self->negotiatedCapsChanged(self->m_deviceCaps);

        break;
    }

    default:
        break;
    }
}

void AudioDevPipeWirePrivate::onProcess(void *userData)
{
    auto self = reinterpret_cast<AudioDevPipeWirePrivate *>(userData);
    auto buffer = self->pwStreamDequeueBuffer(self->m_pwStream);

    if (!buffer)
        return;

    if (!buffer->buffer->datas[0].data)
        return;

    auto data = reinterpret_cast<quint8 *>(buffer->buffer->datas[0].data);

    QMutexLocker mutexLocker(&self->m_mutex);

    if (self->m_isCapture) {
        auto dataSize = buffer->buffer->datas[0].chunk->size;
        QByteArray buffer(reinterpret_cast<char *>(data), dataSize);

        if (dataSize >= self->m_maxBufferSize) {
            self->m_buffers = buffer;
        } else {
            auto totalSize = qMin<size_t>(self->m_buffers.size() + dataSize,
                                          self->m_maxBufferSize);
            auto prevSize = totalSize - dataSize;
            self->m_buffers =
                    self->m_buffers.mid(self->m_buffers.size() - int(prevSize),
                                        int(prevSize))
                    + buffer;
        }

        self->m_bufferIsNotEmpty.wakeAll();
    } else {
        auto dataSize = buffer->buffer->datas[0].maxsize;
        auto copySize = qMin<qsizetype>(dataSize, self->m_buffers.size());

        if (copySize > 0)
            memcpy(data, self->m_buffers.constData(), copySize);

        auto remainingSize = self->m_buffers.size() - copySize;

        if (remainingSize > 0) {
            self->m_buffers = self->m_buffers.mid(copySize, remainingSize);
        } else {
            self->m_buffers.clear();
            self->m_bufferIsNotFull.wakeAll();
        }

        if (self->m_buffers.size() < self->m_maxBufferSize)
            self->m_bufferIsNotFull.wakeAll();

        if (copySize > 0) {
            auto chunk = buffer->buffer->datas[0].chunk;
            chunk->offset = 0;
            chunk->stride = self->m_deviceCaps.bps() * self->m_deviceCaps.channels() / 8;
            chunk->size = copySize;
        }
    }

    self->pwStreamQueueBuffer(self->m_pwStream, buffer);
}

void AudioDevPipeWirePrivate::updateDevices()
{
    this->m_pwDevicesLoop = this->pwMainLoopNew(nullptr);

    if (!this->m_pwDevicesLoop)
        return;

    auto pwContext =
        this->pwContextNew(this->pwMainLoopGetLoop(this->m_pwDevicesLoop),
                       nullptr,
                       0);

    if (!pwContext) {
        this->pwMainLoopDestroy(this->m_pwDevicesLoop);
        this->m_pwDevicesLoop = nullptr;

        return;
    }

    this->m_pwDeviceCore = this->pwContextConnect(pwContext, nullptr, 0);

    if (!this->m_pwDeviceCore) {
        this->pwContextDestroy(pwContext);
        this->pwMainLoopDestroy(this->m_pwDevicesLoop);
        this->m_pwDevicesLoop = nullptr;

        return;
    }

    memset(&this->m_coreHook, 0, sizeof(spa_hook));
    pw_core_add_listener(this->m_pwDeviceCore,
                            &this->m_coreHook,
                            &pipewireAudioCoreEvents,
                            this);
    this->m_pwRegistry =
            pw_core_get_registry(this->m_pwDeviceCore,
                                 PW_VERSION_REGISTRY,
                                 0);

    if (!this->m_pwRegistry) {
        this->pwCoreDisconnect(this->m_pwDeviceCore);
        this->pwContextDestroy(pwContext);
        this->pwMainLoopDestroy(this->m_pwDevicesLoop);
        this->m_pwDevicesLoop = nullptr;

        return;
    }

    // The enumeration starts from scratch, so the devices that disappeared
    // since the last time are dropped. The previous state is kept to notify
    // only what changed.
    QStringList oldInputs;
    QStringList oldOutputs;
    QString oldDefaultSource;
    QString oldDefaultSink;

    {
        QMutexLocker locker(&this->m_mutex);
        oldInputs = uniqueNames(this->m_sources);
        oldOutputs = uniqueNames(this->m_sinks);
        oldDefaultSource = this->m_defaultSource;
        oldDefaultSink = this->m_defaultSink;
        this->m_sinks.clear();
        this->m_sources.clear();
        this->m_formats.clear();
        this->m_pinDescriptionMap.clear();
        this->m_deviceIds.clear();
        this->m_deviceSerials.clear();
        this->m_sourceNodes.clear();
        this->m_sequenceParams.clear();
        this->m_defaultSource.clear();
        this->m_defaultSink.clear();
    }

    this->m_nodesAwaitingInfo.clear();
    this->m_metadataDefaultSink.clear();
    this->m_metadataDefaultSource.clear();
    this->m_barrierDone = false;
    this->m_outstandingSyncs = 0;

    memset(&this->m_deviceHook, 0, sizeof(spa_hook));
    pw_registry_add_listener(this->m_pwRegistry,
                             &this->m_deviceHook,
                             &pipewireAudioDeviceEvents,
                             this);

    // The server answers this sync after sending all the existing globals.
    // Without it the loop would never end if there is nothing to wait for.
    pw_core_sync(this->m_pwDeviceCore, PW_ID_CORE, 0);

    // Never block forever if the server does not answer as expected.
    auto loop = this->pwMainLoopGetLoop(this->m_pwDevicesLoop);
    auto timer = pw_loop_add_timer(loop,
                                   AudioDevPipeWirePrivate::onEnumerationTimeout,
                                   this);

    if (timer) {
        timespec timeout {PIPEWIRE_ENUMERATION_TIMEOUT, 0};
        pw_loop_update_timer(loop, timer, &timeout, nullptr, false);
    }

    this->pwMainLoopRun(this->m_pwDevicesLoop);

    if (timer)
        pw_loop_destroy_source(loop, timer);

    this->releaseNodes();
    this->pwProxyDestroy((struct pw_proxy *) this->m_pwRegistry);
    this->m_pwRegistry = nullptr;
    this->pwCoreDisconnect(this->m_pwDeviceCore);
    this->m_pwDeviceCore = nullptr;
    this->pwContextDestroy(pwContext);
    this->pwMainLoopDestroy(this->m_pwDevicesLoop);
    this->m_pwDevicesLoop = nullptr;

    // Choose the default devices: the ones PipeWire reports, or else the
    // first available.
    QStringList inputs;
    QStringList outputs;

    {
        QMutexLocker locker(&this->m_mutex);
        inputs = uniqueNames(this->m_sources);
        outputs = uniqueNames(this->m_sinks);

        if (!this->m_metadataDefaultSink.isEmpty()
            && outputs.contains(this->m_metadataDefaultSink)) {
            this->m_defaultSink = this->m_metadataDefaultSink;
        } else {
            this->m_defaultSink = outputs.value(0);
        }

        if (!this->m_metadataDefaultSource.isEmpty()
            && inputs.contains(this->m_metadataDefaultSource)) {
            this->m_defaultSource = this->m_metadataDefaultSource;
        } else if (!this->m_sourceNodes.isEmpty()) {
            auto firstSource = *std::min_element(this->m_sourceNodes.cbegin(),
                                                 this->m_sourceNodes.cend());
            this->m_defaultSource = this->m_sources.value(firstSource);
        }
    }

    if (inputs != oldInputs)
        emit this->self->inputsChanged(inputs);

    if (outputs != oldOutputs)
        emit this->self->outputsChanged(outputs);

    if (this->m_defaultSource != oldDefaultSource)
        emit this->self->defaultInputChanged(this->m_defaultSource);

    if (this->m_defaultSink != oldDefaultSink)
        emit this->self->defaultOutputChanged(this->m_defaultSink);
}

const spa_pod *AudioDevPipeWirePrivate::buildFormat(spa_pod_builder *podBuilder,
                                                    spa_audio_format format,
                                                    int channels,
                                                    int rate) const
{
    struct spa_pod_frame podFrame[2];
    spa_pod_builder_push_object(podBuilder,
                                &podFrame[0],
                                SPA_TYPE_OBJECT_Format,
                                SPA_PARAM_EnumFormat);
    spa_pod_builder_add(podBuilder,
                        SPA_FORMAT_mediaType,
                        SPA_POD_Id(SPA_MEDIA_TYPE_audio),
                        0);
    spa_pod_builder_add(podBuilder,
                        SPA_FORMAT_mediaSubtype,
                        SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
                        0);
    spa_pod_builder_add(podBuilder,
                        SPA_FORMAT_AUDIO_format,
                        SPA_POD_Id(format),
                        0);
    spa_pod_builder_push_choice(podBuilder, &podFrame[1], SPA_CHOICE_Enum, 0);

    int i = 0;

    for (auto fmt = SampleFormat::table(); fmt->format != AkAudioCaps::SampleFormat_none; ++fmt, ++i) {
        if (i == 0)
             spa_pod_builder_id(podBuilder, fmt->pwFormat);

        spa_pod_builder_id(podBuilder, fmt->pwFormat);
    }

    spa_pod_builder_pop(podBuilder, &podFrame[1]);
    spa_pod_builder_add(podBuilder, SPA_FORMAT_AUDIO_channels,
                        SPA_POD_CHOICE_RANGE_Int(
                            channels,
                            1,
                            2),
                        0);
    auto sampleRates = self->commonSampleRates();
    spa_pod_builder_add(podBuilder, SPA_FORMAT_AUDIO_rate,
                        SPA_POD_CHOICE_RANGE_Int(
                            rate,
                            sampleRates.first(),
                            sampleRates.last()),
                        0);
    auto pod = spa_pod_builder_pop(podBuilder, &podFrame[0]);

    return reinterpret_cast<const spa_pod *>(pod);
}

#include "moc_audiodevpipewire.cpp"
