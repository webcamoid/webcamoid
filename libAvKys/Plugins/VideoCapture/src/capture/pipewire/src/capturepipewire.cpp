/* Webcamoid, camera capture application.
 * Copyright (C) 2023  Gonzalo Exequiel Pedone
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
#include <QDebug>
#include <QMap>
#include <QVariant>
#include <QVector>
#include <QtConcurrent>
#include <ak.h>
#include <akfrac.h>
#include <akcaps.h>
#include <akpacket.h>
#include <akvideocaps.h>
#include <akvideoformatspec.h>
#include <akvideopacket.h>
#include <akcompressedvideocaps.h>
#include <akcompressedvideopacket.h>
#include <pipewire/pipewire.h>
#include <spa/debug/types.h>
#include <spa/param/buffers.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/type-info.h>
#include <spa/utils/result.h>

#include "capturepipewire.h"

#ifndef PW_KEY_OBJECT_SERIAL
#define PW_KEY_OBJECT_SERIAL "object.serial"
#endif

using SpaFmtToAkFmtMap = QMap<spa_video_format, AkVideoCaps::PixelFormat>;

inline SpaFmtToAkFmtMap initSpaFmtToAkFmt()
{
    SpaFmtToAkFmtMap spaFmtToAkFmt {
        {SPA_VIDEO_FORMAT_UNKNOWN   , AkVideoCaps::Format_none         },
        {SPA_VIDEO_FORMAT_I420      , AkVideoCaps::Format_yuv420p      },
        {SPA_VIDEO_FORMAT_YV12      , AkVideoCaps::Format_yvu420p      },
        {SPA_VIDEO_FORMAT_YUY2      , AkVideoCaps::Format_yuyv422      },
        {SPA_VIDEO_FORMAT_UYVY      , AkVideoCaps::Format_uyvy422      },
        {SPA_VIDEO_FORMAT_AYUV      , AkVideoCaps::Format_ayuv         },
        {SPA_VIDEO_FORMAT_RGBx      , AkVideoCaps::Format_rgbx         },
        {SPA_VIDEO_FORMAT_BGRx      , AkVideoCaps::Format_bgrx         },
        {SPA_VIDEO_FORMAT_xRGB      , AkVideoCaps::Format_xrgb         },
        {SPA_VIDEO_FORMAT_xBGR      , AkVideoCaps::Format_xbgr         },
        {SPA_VIDEO_FORMAT_RGBA      , AkVideoCaps::Format_rgba         },
        {SPA_VIDEO_FORMAT_BGRA      , AkVideoCaps::Format_bgra         },
        {SPA_VIDEO_FORMAT_ARGB      , AkVideoCaps::Format_argb         },
        {SPA_VIDEO_FORMAT_ABGR      , AkVideoCaps::Format_abgr         },
        {SPA_VIDEO_FORMAT_RGB       , AkVideoCaps::Format_rgb24        },
        {SPA_VIDEO_FORMAT_BGR       , AkVideoCaps::Format_bgr24        },
        {SPA_VIDEO_FORMAT_Y41B      , AkVideoCaps::Format_yuv411p      },
        {SPA_VIDEO_FORMAT_Y42B      , AkVideoCaps::Format_yuv422p      },
        {SPA_VIDEO_FORMAT_YVYU      , AkVideoCaps::Format_yvyu422      },
        {SPA_VIDEO_FORMAT_Y444      , AkVideoCaps::Format_yuv444p      },
        {SPA_VIDEO_FORMAT_v210      , AkVideoCaps::Format_v210         },
        {SPA_VIDEO_FORMAT_v216      , AkVideoCaps::Format_v216         },
        {SPA_VIDEO_FORMAT_NV12      , AkVideoCaps::Format_nv12         },
        {SPA_VIDEO_FORMAT_NV21      , AkVideoCaps::Format_nv21         },
        {SPA_VIDEO_FORMAT_GRAY8     , AkVideoCaps::Format_y8           },
        {SPA_VIDEO_FORMAT_GRAY16_BE , AkVideoCaps::Format_y16be        },
        {SPA_VIDEO_FORMAT_GRAY16_LE , AkVideoCaps::Format_y16le        },
        {SPA_VIDEO_FORMAT_v308      , AkVideoCaps::Format_v308         },
        {SPA_VIDEO_FORMAT_RGB16     , AkVideoCaps::Format_rgb565       },
        {SPA_VIDEO_FORMAT_BGR16     , AkVideoCaps::Format_bgr565       },
        {SPA_VIDEO_FORMAT_RGB15     , AkVideoCaps::Format_rgb555       },
        {SPA_VIDEO_FORMAT_BGR15     , AkVideoCaps::Format_bgr555       },
        {SPA_VIDEO_FORMAT_UYVP      , AkVideoCaps::Format_v210         },
        {SPA_VIDEO_FORMAT_A420      , AkVideoCaps::Format_yuva420p     },
        {SPA_VIDEO_FORMAT_YUV9      , AkVideoCaps::Format_yuv410p      },
        {SPA_VIDEO_FORMAT_YVU9      , AkVideoCaps::Format_yvu410p      },
        {SPA_VIDEO_FORMAT_ARGB64    , AkVideoCaps::Format_argb64       },
        {SPA_VIDEO_FORMAT_AYUV64    , AkVideoCaps::Format_ayuv64       },
        {SPA_VIDEO_FORMAT_r210      , AkVideoCaps::Format_xrgb2101010  },
        {SPA_VIDEO_FORMAT_I420_10BE , AkVideoCaps::Format_yuv420p10be  },
        {SPA_VIDEO_FORMAT_I420_10LE , AkVideoCaps::Format_yuv420p10le  },
        {SPA_VIDEO_FORMAT_I422_10BE , AkVideoCaps::Format_yuv422p10be  },
        {SPA_VIDEO_FORMAT_I422_10LE , AkVideoCaps::Format_yuv422p10le  },
        {SPA_VIDEO_FORMAT_Y444_10BE , AkVideoCaps::Format_yuv444p10be  },
        {SPA_VIDEO_FORMAT_Y444_10LE , AkVideoCaps::Format_yuv444p10le  },
        {SPA_VIDEO_FORMAT_GBR       , AkVideoCaps::Format_gbr24p       },
        {SPA_VIDEO_FORMAT_GBR_10BE  , AkVideoCaps::Format_gbrp10be     },
        {SPA_VIDEO_FORMAT_GBR_10LE  , AkVideoCaps::Format_gbrp10le     },
        {SPA_VIDEO_FORMAT_NV16      , AkVideoCaps::Format_nv16         },
        {SPA_VIDEO_FORMAT_NV24      , AkVideoCaps::Format_nv24         },
        {SPA_VIDEO_FORMAT_A420_10BE , AkVideoCaps::Format_yuva420p10be },
        {SPA_VIDEO_FORMAT_A420_10LE , AkVideoCaps::Format_yuva420p10le },
        {SPA_VIDEO_FORMAT_A422_10BE , AkVideoCaps::Format_yuva422p10be },
        {SPA_VIDEO_FORMAT_A422_10LE , AkVideoCaps::Format_yuva422p10le },
        {SPA_VIDEO_FORMAT_A444_10BE , AkVideoCaps::Format_yuva444p10be },
        {SPA_VIDEO_FORMAT_A444_10LE , AkVideoCaps::Format_yuva444p10le },
        {SPA_VIDEO_FORMAT_NV61      , AkVideoCaps::Format_nv61         },
        {SPA_VIDEO_FORMAT_P010_10BE , AkVideoCaps::Format_p010be       },
        {SPA_VIDEO_FORMAT_P010_10LE , AkVideoCaps::Format_p010le       },
        {SPA_VIDEO_FORMAT_VYUY      , AkVideoCaps::Format_vyuy422      },
        {SPA_VIDEO_FORMAT_GBRA      , AkVideoCaps::Format_gbrap        },
        {SPA_VIDEO_FORMAT_GBRA_10BE , AkVideoCaps::Format_gbrap10be    },
        {SPA_VIDEO_FORMAT_GBRA_10LE , AkVideoCaps::Format_gbrap10le    },
        {SPA_VIDEO_FORMAT_GBR_12BE  , AkVideoCaps::Format_gbrp12be     },
        {SPA_VIDEO_FORMAT_GBR_12LE  , AkVideoCaps::Format_gbrp12le     },
        {SPA_VIDEO_FORMAT_GBRA_12BE , AkVideoCaps::Format_gbrap12be    },
        {SPA_VIDEO_FORMAT_GBRA_12LE , AkVideoCaps::Format_gbrap12le    },
        {SPA_VIDEO_FORMAT_I420_12BE , AkVideoCaps::Format_yuv420p12be  },
        {SPA_VIDEO_FORMAT_I420_12LE , AkVideoCaps::Format_yuv420p12le  },
        {SPA_VIDEO_FORMAT_I422_12BE , AkVideoCaps::Format_yuv422p12be  },
        {SPA_VIDEO_FORMAT_I422_12LE , AkVideoCaps::Format_yuv422p12le  },
        {SPA_VIDEO_FORMAT_Y444_12BE , AkVideoCaps::Format_yuv444p12be  },
        {SPA_VIDEO_FORMAT_Y444_12LE , AkVideoCaps::Format_yuv444p12le  },
#if PW_CHECK_VERSION(0, 3, 41)
        {SPA_VIDEO_FORMAT_xRGB_210LE, AkVideoCaps::Format_xrgb2101010le},
        {SPA_VIDEO_FORMAT_xBGR_210LE, AkVideoCaps::Format_xbgr2101010le},
        {SPA_VIDEO_FORMAT_RGBx_102LE, AkVideoCaps::Format_rgbx1010102le},
        {SPA_VIDEO_FORMAT_BGRx_102LE, AkVideoCaps::Format_bgrx1010102le},
        {SPA_VIDEO_FORMAT_ARGB_210LE, AkVideoCaps::Format_argb2101010le},
        {SPA_VIDEO_FORMAT_ABGR_210LE, AkVideoCaps::Format_abgr2101010le},
        {SPA_VIDEO_FORMAT_RGBA_102LE, AkVideoCaps::Format_rgba1010102le},
        {SPA_VIDEO_FORMAT_BGRA_102LE, AkVideoCaps::Format_bgra1010102le},
#endif
    };

    return spaFmtToAkFmt;
}

Q_GLOBAL_STATIC_WITH_ARGS(SpaFmtToAkFmtMap,
                          spaFmtToAkFmt,
                          (initSpaFmtToAkFmt()))

using SpaCompressedToStrMap = QMap<spa_media_subtype, AkCompressedVideoCaps::VideoCodecID>;

inline SpaCompressedToStrMap initSpaCompressedToStrMap()
{
    SpaCompressedToStrMap spaCompressedToStrMap {
        {SPA_MEDIA_SUBTYPE_h264   , AkCompressedVideoCaps::VideoCodecID_h264 },
        {SPA_MEDIA_SUBTYPE_mjpg   , AkCompressedVideoCaps::VideoCodecID_mjpeg},
        {SPA_MEDIA_SUBTYPE_mpeg1  , AkCompressedVideoCaps::VideoCodecID_mpeg1},
        {SPA_MEDIA_SUBTYPE_mpeg2  , AkCompressedVideoCaps::VideoCodecID_mpeg2},
        {SPA_MEDIA_SUBTYPE_mpeg4  , AkCompressedVideoCaps::VideoCodecID_mpeg4},
        {SPA_MEDIA_SUBTYPE_xvid   , AkCompressedVideoCaps::VideoCodecID_mpeg4},
        {SPA_MEDIA_SUBTYPE_vp8    , AkCompressedVideoCaps::VideoCodecID_vp8  },
        {SPA_MEDIA_SUBTYPE_vp9    , AkCompressedVideoCaps::VideoCodecID_vp9  },
        {SPA_MEDIA_SUBTYPE_jpeg   , AkCompressedVideoCaps::VideoCodecID_jpeg },
    };

    return spaCompressedToStrMap;
}

Q_GLOBAL_STATIC_WITH_ARGS(SpaCompressedToStrMap,
                          spaCompressedToStrMap,
                          (initSpaCompressedToStrMap()))

struct DeviceControl
{
    uint32_t id;
    QString description;
    QString type;
    qreal min;
    qreal max;
    qreal step;
    qreal def;
    qreal value;
    QStringList menu;
};

using DeviceControls = QVector<DeviceControl>;

struct SequenceParam
{
    uint32_t nodeId;
    uint32_t paramId;
};

using ResolutionRange = QPair<int, int>;
using FrameRateRange = QPair<AkFrac, AkFrac>;
using SpaSubTypesList = QVector<spa_media_subtype>;
using SpaFormatsList = QVector<spa_video_format>;

class DeviceSpaFormat
{
    public:
        AkCaps caps;
        spa_media_subtype subType {SPA_MEDIA_SUBTYPE_unknown};
        spa_video_format format {SPA_VIDEO_FORMAT_UNKNOWN};

        DeviceSpaFormat(const AkCaps &caps,
                        spa_media_subtype subType,
                        spa_video_format format):
              caps(caps),
              subType(subType),
              format(format)
        {

        }
};

using SpaFormats = QVector<DeviceSpaFormat>;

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
using PwStreamUpdateParamsType = int (*)(pw_stream *stream,
                                         const spa_pod **params,
                                         uint32_t nParams);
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

class CapturePipeWirePrivate
{
    public:
        CapturePipeWire *self;
        QString m_curDevice;
        QString m_device;
        QList<int> m_streams;
        QStringList m_devices;
        QMap<QString, QString> m_descriptions;
        QMap<QString, SpaFormats> m_devicesCaps;
        QMap<QString, SpaFormatsList> m_rawFormats;
        QMap<QString, SpaSubTypesList> m_encodedFormats;
        QMap<QString, ResolutionRange> m_widthRange;
        QMap<QString, ResolutionRange> m_heightRange;
        QMap<QString, FrameRateRange> m_frameRateRange;
        QMap<QString, DeviceControls> m_devicesControls;
        QMap<uint32_t, QString> m_deviceIds;
        QMap<uint32_t, QString> m_deviceSerials;
        QMap<uint32_t, pw_node *> m_deviceNodes;
        QMap<int32_t, SequenceParam> m_sequenceParams;
        QMap<uint32_t, spa_hook> m_nodeHooks;
        QReadWriteLock m_controlsMutex;
        QVariantList m_globalImageControls;
        QVariantList m_globalCameraControls;
        QVariantMap m_localImageControls;
        QVariantMap m_localCameraControls;
        QReadWriteLock m_mutex;
        AkPacket m_curPacket;
        QWaitCondition m_waitCondition;
        pw_thread_loop *m_pwLoop {nullptr};
        pw_context *m_pwContext {nullptr};
        pw_core *m_pwCore {nullptr};
        pw_registry *m_pwRegistry {nullptr};
        pw_stream *m_pwStream {nullptr};
        spa_hook m_coreHook;
        spa_hook m_deviceHook;
        spa_hook m_streamHook;
        QThreadPool m_threadPool;
        AkVideoCaps m_curCaps;
        qint64 m_id {-1};
        int m_nBuffers {32};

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
        PwStreamUpdateParamsType m_pwStreamUpdateParams {nullptr};
        PwThreadLoopDestroyType m_pwThreadLoopDestroy {nullptr};
        PwThreadLoopGetLoopType m_pwThreadLoopGetLoop {nullptr};
        PwThreadLoopLockType m_pwThreadLoopLock {nullptr};
        PwThreadLoopNewType m_pwThreadLoopNew {nullptr};
        PwThreadLoopStartType m_pwThreadLoopStart {nullptr};
        PwThreadLoopStopType m_pwThreadLoopStop {nullptr};
        PwThreadLoopUnlockType m_pwThreadLoopUnlock {nullptr};
#endif

        explicit CapturePipeWirePrivate(CapturePipeWire *self);
        ~CapturePipeWirePrivate();
        bool isNameInUse(const QString &name) const;
        QString targetObject(const QString &device) const;
        static void sequenceDone(void *userData, uint32_t id, int seq);
        void readPropInfo(int seq, const spa_pod *param);
        void readProps(int seq, const spa_pod *param);
        QVector<AkFrac> readFrameRates(const spa_pod_prop *param) const;
        AkCaps videoCapsFromSpaFormat(spa_media_subtype mediaSubtype,
                                      spa_video_format format,
                                      const spa_rectangle &size,
                                      const AkFrac &fps);
        void readFormats(int seq, const spa_pod *param);
        void updateControl(DeviceControls &deviceControls,
                           const DeviceControl &control) const;
        void updateControlValue(DeviceControls &deviceControls,
                                const DeviceControl &control) const;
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
        static void onStreamStateChanged(void *userData,
                                         enum pw_stream_state old,
                                         enum pw_stream_state state,
                                         const char *error);
        static void onParamChanged(void *userData,
                                   uint32_t id,
                                   const struct spa_pod *param);
        static void onProcess(void *userData);
        QVariantMap controlStatus(const QVariantList &controls) const;
        QVariantMap mapDiff(const QVariantMap &map1,
                            const QVariantMap &map2) const;
        void setControls(const QVariantMap &controls);
        const spa_pod *buildFormat(struct spa_pod_builder *podBuilder,
                                   spa_media_subtype mediaSubtype,
                                   spa_video_format format,
                                   int width,
                                   int height,
                                   const AkFrac &fps) const;
        void subTypeAndFormatFromCaps(const QString &device,
                                      const AkCaps &caps,
                                      spa_media_subtype &subType,
                                      spa_video_format &format) const;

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

        inline int pwStreamUpdateParams(pw_stream *stream,
                                        const spa_pod **params,
                                        uint32_t nParams) const
        {
#ifdef USE_PIPEWIRE_DYNLOAD
            if (this->m_pwStreamUpdateParams)
                return this->m_pwStreamUpdateParams(stream, params, nParams);

            return 0;
#else
            return pw_stream_update_params(stream, params, nParams);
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

// The device tables are written by the PipeWire thread loop with its lock
// held, so any other thread must take the same lock to read them. The lock is
// recursive, so it is safe to use it from code that already holds it.
class PwLoopLocker
{
    public:
        explicit PwLoopLocker(const CapturePipeWirePrivate *d):
            m_d(d),
            m_loop(d->m_pwLoop)
        {
            if (this->m_loop)
                this->m_d->pwThreadLoopLock(this->m_loop);
        }

        PwLoopLocker(const PwLoopLocker &) = delete;
        PwLoopLocker &operator =(const PwLoopLocker &) = delete;

        ~PwLoopLocker()
        {
            if (this->m_loop)
                this->m_d->pwThreadLoopUnlock(this->m_loop);
        }

    private:
        const CapturePipeWirePrivate *m_d;
        pw_thread_loop *m_loop;
};

static const struct pw_core_events pipewireCameraCoreEvents = {
    .version = PW_VERSION_CORE_EVENTS              ,
    .done    = CapturePipeWirePrivate::sequenceDone,
};

static const struct pw_node_events pipewireCameraNodeEvents = {
    .version = PW_VERSION_NODE_EVENTS                  ,
    .info    = CapturePipeWirePrivate::nodeInfoChanged ,
    .param   = CapturePipeWirePrivate::nodeParamChanged,
};

static const struct pw_registry_events pipewireCameraDeviceEvents = {
    .version       = PW_VERSION_REGISTRY_EVENTS           ,
    .global        = CapturePipeWirePrivate::deviceAdded  ,
    .global_remove = CapturePipeWirePrivate::deviceRemoved,
};

static const struct pw_stream_events pipewireCameraStreamEvents = {
    .version       = PW_VERSION_STREAM_EVENTS                    ,
    .state_changed = CapturePipeWirePrivate::onStreamStateChanged,
    .param_changed = CapturePipeWirePrivate::onParamChanged      ,
    .process       = CapturePipeWirePrivate::onProcess           ,
};

CapturePipeWire::CapturePipeWire(QObject *parent):
    Capture(parent)
{
    this->d = new CapturePipeWirePrivate(this);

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

    this->d->m_pwLoop = this->d->pwThreadLoopNew("PipeWire", nullptr);

    if (!this->d->m_pwLoop) {
        qCritical() << "Failed to create PipeWire thread loop";
        this->d->pwDeinit();

        return;
    }

    if (this->d->pwThreadLoopStart(this->d->m_pwLoop) < 0) {
        qCritical() << "Failed to start PipeWire thread loop";
        this->d->pwThreadLoopDestroy(this->d->m_pwLoop);
        this->d->m_pwLoop = nullptr;
        this->d->pwDeinit();

        return;
    }

    this->d->pwThreadLoopLock(this->d->m_pwLoop);

    this->d->m_pwContext =
        this->d->pwContextNew(this->d->pwThreadLoopGetLoop(this->d->m_pwLoop),
                              nullptr,
                              0);

    if (this->d->m_pwContext) {
        this->d->m_pwCore = this->d->pwContextConnect(this->d->m_pwContext,
                                                      nullptr,
                                                      0);

        if (this->d->m_pwCore) {
            memset(&this->d->m_coreHook, 0, sizeof(spa_hook));
            pw_core_add_listener(this->d->m_pwCore,
                                 &this->d->m_coreHook,
                                 &pipewireCameraCoreEvents,
                                 this->d);

            this->d->m_pwRegistry = pw_core_get_registry(this->d->m_pwCore,
                                                         PW_VERSION_REGISTRY,
                                                         0);

            if (this->d->m_pwRegistry) {
                memset(&this->d->m_deviceHook, 0, sizeof(spa_hook));
                pw_registry_add_listener(this->d->m_pwRegistry,
                                         &this->d->m_deviceHook,
                                         &pipewireCameraDeviceEvents,
                                         this->d);
            }
        }
    }

    this->d->pwThreadLoopUnlock(this->d->m_pwLoop);
}

CapturePipeWire::~CapturePipeWire()
{
    this->uninit();

    if (this->d->m_pwLoop) {
        this->d->pwThreadLoopStop(this->d->m_pwLoop);

        this->d->pwThreadLoopLock(this->d->m_pwLoop);

        if (this->d->m_pwRegistry) {
            this->d->pwProxyDestroy(reinterpret_cast<pw_proxy *>(this->d->m_pwRegistry));
            this->d->m_pwRegistry = nullptr;
        }

        if (this->d->m_pwCore) {
            this->d->pwCoreDisconnect(this->d->m_pwCore);
            this->d->m_pwCore = nullptr;
        }

        if (this->d->m_pwContext) {
            this->d->pwContextDestroy(this->d->m_pwContext);
            this->d->m_pwContext = nullptr;
        }

        auto loop = this->d->m_pwLoop;
        this->d->m_pwLoop = nullptr;

        this->d->pwThreadLoopUnlock(loop);
        this->d->pwThreadLoopDestroy(loop);
    }

    this->d->pwDeinit();
    delete this->d;
}

QStringList CapturePipeWire::webcams() const
{
    PwLoopLocker locker(this->d);

    return this->d->m_devices;
}

QString CapturePipeWire::device() const
{
    return this->d->m_device;
}

QList<int> CapturePipeWire::streams()
{
    PwLoopLocker locker(this->d);

    if (!this->d->m_streams.isEmpty())
        return this->d->m_streams;

    auto caps = this->d->m_devicesCaps.value(this->d->m_device);

    if (caps.isEmpty())
        return {};

    return {0};
}

QList<int> CapturePipeWire::listTracks(AkCaps::CapsType type)
{
    if (type != AkCaps::CapsVideo && type != AkCaps::CapsUnknown)
        return {};

    PwLoopLocker locker(this->d);
    auto caps = this->d->m_devicesCaps.value(this->d->m_device);
    QList<int> streams;

    for (int i = 0; i < caps.count(); i++)
        streams << i;

    return streams;
}

QString CapturePipeWire::ioMethod() const
{
    return {};
}

int CapturePipeWire::nBuffers() const
{
    return this->d->m_nBuffers;
}

QString CapturePipeWire::description(const QString &webcam) const
{
    PwLoopLocker locker(this->d);

    return this->d->m_descriptions.value(webcam);
}

AkCapsList CapturePipeWire::caps(const QString &webcam) const
{
    AkCapsList caps;
    PwLoopLocker locker(this->d);

    for (auto &format: this->d->m_devicesCaps.value(webcam))
        caps << format.caps;

    return caps;
}

QVariantList CapturePipeWire::imageControls() const
{
    return this->d->m_globalImageControls;
}

bool CapturePipeWire::setImageControls(const QVariantMap &imageControls)
{
    this->d->m_controlsMutex.lockForRead();
    auto globalImageControls = this->d->m_globalImageControls;
    this->d->m_controlsMutex.unlock();

    for (int i = 0; i < globalImageControls.count(); i++) {
        auto control = globalImageControls[i].toList();
        auto controlName = control[0].toString();

        if (imageControls.contains(controlName)) {
            control[6] = imageControls[controlName];
            globalImageControls[i] = control;
        }
    }

    this->d->m_controlsMutex.lockForWrite();

    if (this->d->m_globalImageControls == globalImageControls) {
        this->d->m_controlsMutex.unlock();

        return false;
    }

    this->d->m_globalImageControls = globalImageControls;
    this->d->m_controlsMutex.unlock();

    emit this->imageControlsChanged(imageControls);

    return true;
}

bool CapturePipeWire::resetImageControls()
{
    QVariantMap controls;

    for (auto &control: this->imageControls()) {
        QVariantList params = control.toList();
        controls[params[0].toString()] = params[5].toInt();
    }

    return this->setImageControls(controls);
}

QVariantList CapturePipeWire::cameraControls() const
{
    return this->d->m_globalCameraControls;
}

bool CapturePipeWire::setCameraControls(const QVariantMap &cameraControls)
{
    this->d->m_controlsMutex.lockForRead();
    auto globalCameraControls = this->d->m_globalCameraControls;
    this->d->m_controlsMutex.unlock();

    for (int i = 0; i < globalCameraControls.count(); i++) {
        QVariantList control = globalCameraControls[i].toList();
        QString controlName = control[0].toString();

        if (cameraControls.contains(controlName)) {
            control[6] = cameraControls[controlName];
            globalCameraControls[i] = control;
        }
    }

    this->d->m_controlsMutex.lockForWrite();

    if (this->d->m_globalCameraControls == globalCameraControls) {
        this->d->m_controlsMutex.unlock();

        return false;
    }

    this->d->m_globalCameraControls = globalCameraControls;
    this->d->m_controlsMutex.unlock();
    emit this->cameraControlsChanged(cameraControls);

    return true;
}

bool CapturePipeWire::resetCameraControls()
{
    QVariantMap controls;

    for (auto &control: this->cameraControls()) {
        auto params = control.toList();
        controls[params[0].toString()] = params[5].toInt();
    }

    return this->setCameraControls(controls);
}

AkPacket CapturePipeWire::readFrame()
{
    this->d->m_controlsMutex.lockForRead();
    auto imageControls = this->d->controlStatus(this->d->m_globalImageControls);
    this->d->m_controlsMutex.unlock();

    if (this->d->m_localImageControls != imageControls) {
        auto controls = this->d->mapDiff(this->d->m_localImageControls,
                                         imageControls);
        this->d->setControls(controls);
        this->d->m_localImageControls = imageControls;
    }

    this->d->m_controlsMutex.lockForRead();
    auto cameraControls = this->d->controlStatus(this->d->m_globalCameraControls);
    this->d->m_controlsMutex.unlock();

    if (this->d->m_localCameraControls != cameraControls)
        this->d->m_localCameraControls = cameraControls;

    AkPacket packet;

    this->d->m_mutex.lockForWrite();

    if (!this->d->m_curPacket)
        this->d->m_waitCondition.wait(&this->d->m_mutex, 1000);

    if (this->d->m_curPacket) {
        packet = this->d->m_curPacket;
        this->d->m_curPacket = {};
    }

    this->d->m_mutex.unlock();

    return packet;
}

bool CapturePipeWire::init()
{
    this->d->m_localImageControls.clear();
    this->d->m_localCameraControls.clear();
    this->uninit();

    if (!this->d->m_pwLoop || !this->d->m_pwCore) {
        qCritical() << "PipeWire not initialized";

        return false;
    }

    qDebug() << "Initializing PipeWire for camera capture";

    spa_media_subtype subType;
    spa_video_format format;
    int width = 0;
    int height = 0;
    AkFrac fps;

    this->d->m_curDevice = this->d->m_device;
    auto streams = this->streams();

    if (streams.isEmpty()) {
        this->uninit();

        return false;
    }

    auto supportedCaps = this->caps(this->d->m_curDevice);
    auto caps = supportedCaps[streams[0]];
    this->d->subTypeAndFormatFromCaps(this->d->m_curDevice,
                                      caps,
                                      subType,
                                      format);

    if (caps.type() == AkCaps::CapsVideo) {
        AkVideoCaps videoCaps(caps);
        width = videoCaps.width();
        height = videoCaps.height();
        fps = videoCaps.fps();
    } else {
        AkCompressedVideoCaps videoCaps(caps);
        width = videoCaps.rawCaps().width();
        height = videoCaps.rawCaps().height();
        fps = videoCaps.rawCaps().fps();
    }

    this->d->pwThreadLoopLock(this->d->m_pwLoop);

#if PW_CHECK_VERSION(0, 3, 44)
    QString target = this->d->targetObject(this->d->m_curDevice);
    char cCurDev[2048];
    snprintf(cCurDev, 2048, "%s", target.toStdString().c_str());
#endif

    spa_dict_item items[] = {
        {PW_KEY_MEDIA_TYPE, "Video"},
        {PW_KEY_MEDIA_CATEGORY, "Capture"},
        {PW_KEY_MEDIA_ROLE, "Camera"},
#if PW_CHECK_VERSION(0, 3, 44)
        {PW_KEY_TARGET_OBJECT, cCurDev},
#endif
    };

    spa_dict dict = {SPA_DICT_FLAG_SORTED,
                     sizeof(items) / sizeof(items[0]),
                     items};

    this->d->m_pwStream =
            this->d->pwStreamNew(this->d->m_pwCore,
                                 "Webcamoid Camera Capture",
                                 this->d->pwPropertiesNewDict(&dict));

    this->d->pwStreamAddListener(this->d->m_pwStream,
                                  &this->d->m_streamHook,
                                  &pipewireCameraStreamEvents,
                                  this->d);

    QVector<const spa_pod *> params;
    static const size_t bufferSize = 4096;
    uint8_t buffer[bufferSize];
    auto podBuilder = SPA_POD_BUILDER_INIT(buffer, bufferSize);

    if (caps.type() == AkCaps::CapsVideo) {
        if (!this->d->m_rawFormats.value(this->d->m_curDevice).isEmpty())
            params << this->d->buildFormat(&podBuilder,
                                           subType,
                                           format,
                                           width,
                                           height,
                                           fps);

        for (auto &subType: this->d->m_encodedFormats[this->d->m_curDevice])
            params << this->d->buildFormat(&podBuilder,
                                           subType,
                                           SPA_VIDEO_FORMAT_ENCODED,
                                           width,
                                           height,
                                           fps);
    } else {
        params << this->d->buildFormat(&podBuilder,
                                       subType,
                                       SPA_VIDEO_FORMAT_ENCODED,
                                       width,
                                       height,
                                       fps);

        for (auto &subType_: this->d->m_encodedFormats[this->d->m_curDevice])
            if (subType_ != subType)
                params << this->d->buildFormat(&podBuilder,
                                               subType_,
                                               SPA_VIDEO_FORMAT_ENCODED,
                                               width,
                                               height,
                                               fps);

        if (!this->d->m_rawFormats.value(this->d->m_curDevice).isEmpty()) {
            auto &rawFormats = this->d->m_rawFormats[this->d->m_curDevice];
            params << this->d->buildFormat(&podBuilder,
                                           SPA_MEDIA_SUBTYPE_raw,
                                           rawFormats.first(),
                                           width,
                                           height,
                                           fps);
        }
    }

    this->d->pwStreamConnect(this->d->m_pwStream,
                             PW_DIRECTION_INPUT,
                             PW_ID_ANY,
                             pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT
                                             | PW_STREAM_FLAG_MAP_BUFFERS),
                             params.data(),
                             params.size());

    this->d->pwThreadLoopUnlock(this->d->m_pwLoop);

    this->d->m_id = Ak::id();

    qDebug() << "PipeWire initialized for camera capture";

    return true;
}

void CapturePipeWire::uninit()
{
    qDebug() << "Uninitializing PipeWire for camera capture";

    if (!this->d->m_pwLoop)
        return;

    this->d->pwThreadLoopLock(this->d->m_pwLoop);

    if (this->d->m_pwStream) {
        this->d->pwStreamDisconnect(this->d->m_pwStream);
        this->d->pwStreamDestroy(this->d->m_pwStream);
        this->d->m_pwStream = nullptr;
    }

    this->d->pwThreadLoopUnlock(this->d->m_pwLoop);

    qDebug() << "PipeWire uninitialized for camera capture";
}

void CapturePipeWire::setDevice(const QString &device)
{
    if (this->d->m_device == device)
        return;

    this->d->m_device = device;

    if (device.isEmpty()) {
        this->d->m_controlsMutex.lockForWrite();
        this->d->m_globalImageControls.clear();
        this->d->m_globalCameraControls.clear();
        this->d->m_controlsMutex.unlock();
    } else {
        PwLoopLocker loopLocker(this->d);
        this->d->m_controlsMutex.lockForWrite();

        if (this->d->m_devicesControls.contains(device)) {
            QVariantList controls;

            for (auto &control: this->d->m_devicesControls[device])
                controls << QVariant(QVariantList {
                    control.description,
                    control.type,
                    control.min,
                    control.max,
                    control.step,
                    control.def,
                    control.value,
                    control.menu
                });

            this->d->m_globalImageControls = controls;
        }

        this->d->m_controlsMutex.unlock();
    }

    this->d->m_controlsMutex.lockForRead();
    auto imageStatus = this->d->controlStatus(this->d->m_globalImageControls);
    auto cameraStatus = this->d->controlStatus(this->d->m_globalCameraControls);
    this->d->m_controlsMutex.unlock();

    emit this->deviceChanged(device);
    emit this->imageControlsChanged(imageStatus);
    emit this->cameraControlsChanged(cameraStatus);
}

void CapturePipeWire::setStreams(const QList<int> &streams)
{
    if (streams.isEmpty())
        return;

    int stream = streams[0];

    if (stream < 0)
        return;

    SpaFormats supportedCaps;

    {
        PwLoopLocker locker(this->d);
        supportedCaps = this->d->m_devicesCaps.value(this->d->m_device);
    }

    if (stream >= supportedCaps.length())
        return;

    QList<int> inputStreams {stream};

    if (this->streams() == inputStreams)
        return;

    this->d->m_streams = inputStreams;
    emit this->streamsChanged(inputStreams);
}

void CapturePipeWire::setIoMethod(const QString &ioMethod)
{
    Q_UNUSED(ioMethod)
}

void CapturePipeWire::setNBuffers(int nBuffers)
{
    if (this->d->m_nBuffers == nBuffers)
        return;

    this->d->m_nBuffers = nBuffers;
    emit this->nBuffersChanged(nBuffers);
}

void CapturePipeWire::resetDevice()
{
    this->setDevice("");
}

void CapturePipeWire::resetStreams()
{
    SpaFormats supportedCaps;

    {
        PwLoopLocker locker(this->d);
        supportedCaps = this->d->m_devicesCaps.value(this->d->m_device);
    }

    QList<int> streams;

    if (!supportedCaps.isEmpty())
        streams << 0;

    this->setStreams(streams);
}

void CapturePipeWire::resetIoMethod()
{
    this->setIoMethod("any");
}

void CapturePipeWire::resetNBuffers()
{
    this->setNBuffers(32);
}

void CapturePipeWire::reset()
{
    this->resetStreams();
    this->resetImageControls();
    this->resetCameraControls();
}

void CapturePipeWire::updateDevices()
{
}

CapturePipeWirePrivate::CapturePipeWirePrivate(CapturePipeWire *self):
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
            this->m_pwStreamUpdateParams = reinterpret_cast<PwStreamUpdateParamsType>(this->m_pipeWireLib.resolve("pw_stream_update_params"));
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

CapturePipeWirePrivate::~CapturePipeWirePrivate()
{
}

/* Several nodes can share the same node.name. The application
 * identifies a webcam by that name, so the data keyed by it is shared
 * by all of them and must live until the last one disappears.
 */
bool CapturePipeWirePrivate::isNameInUse(const QString &name) const
{
    return std::find(this->m_deviceIds.cbegin(),
                     this->m_deviceIds.cend(),
                     name) != this->m_deviceIds.cend();
}

/* Value for PW_KEY_TARGET_OBJECT. The node.name is used when it is
 * unique; when several nodes share it, the object.serial of the
 * first one is used instead, so the choice is deterministic.
 */
QString CapturePipeWirePrivate::targetObject(const QString &device) const
{
    int count = 0;
    QString serial;

    for (auto it = this->m_deviceIds.cbegin();
         it != this->m_deviceIds.cend();
         ++it)
        if (it.value() == device) {
            count++;

            if (serial.isEmpty())
                serial = this->m_deviceSerials.value(it.key());
        }

    return count > 1 && !serial.isEmpty()? serial: device;
}

void CapturePipeWirePrivate::sequenceDone(void *userData, uint32_t id, int seq)
{
    Q_UNUSED(id)

    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);
    self->m_sequenceParams.remove(seq - 1);
}

void CapturePipeWirePrivate::readPropInfo(int seq, const spa_pod *param)
{
    if (SPA_POD_TYPE(param) != SPA_TYPE_Object)
        return;

    uint32_t propertyID = 0;
    const char *propertyDescription = nullptr;
    const struct spa_pod *type = nullptr;
    const struct spa_pod *labels = nullptr;

    if (spa_pod_parse_object(param,
                             SPA_TYPE_OBJECT_PropInfo , nullptr,
                             SPA_PROP_INFO_id         , SPA_POD_Id(&propertyID),
#if PW_CHECK_VERSION(0, 3, 41)
                             SPA_PROP_INFO_description, SPA_POD_String(&propertyDescription),
#else
                             SPA_PROP_INFO_name       , SPA_POD_String(&propertyDescription),
#endif
                             SPA_PROP_INFO_type       , SPA_POD_PodChoice(&type),
                             SPA_PROP_INFO_labels     , SPA_POD_OPT_PodStruct(&labels)) < 0) {
        return;
    }

    uint32_t nValues = 0;
    uint32_t choice = 0;
    auto values = spa_pod_get_values(type, &nValues, &choice);

    if (!values)
        return;

    switch (SPA_POD_TYPE(values)) {
    case SPA_TYPE_Int: {
        switch (choice) {
        case SPA_CHOICE_Step: {
            auto vals = reinterpret_cast<int32_t *>(SPA_POD_BODY(values));

            DeviceControl control {
                propertyID,
                propertyDescription,
                "integer",
                qreal(vals[1]),
                qreal(vals[2]),
                qreal(vals[3]),
                qreal(vals[0]),
                qreal(vals[0]),
                QStringList()
            };

            auto &nodeId = this->m_sequenceParams[seq].nodeId;
            auto &deviceId = this->m_deviceIds[nodeId];
            this->updateControl(this->m_devicesControls[deviceId], control);

            break;
        }

        case SPA_CHOICE_Enum: {
            if (!labels)
                return;

            struct spa_pod_parser podParser;
            struct spa_pod_frame podFrame;
            spa_pod_parser_pod(&podParser, labels);

            if (spa_pod_parser_push_struct(&podParser, &podFrame) < 0)
                return;

            auto vals = reinterpret_cast<int32_t *>(SPA_POD_BODY(values));

            QStringList menu;
            int32_t minMenu = std::numeric_limits<int32_t>::max();
            int32_t maxMenu = 0;

            forever {
                int32_t val = 0;
                const char *desc = nullptr;

                if (spa_pod_parser_get_int(&podParser, &val) < 0
                    || spa_pod_parser_get_string(&podParser, &desc) < 0)
                    break;

                menu << desc;
                minMenu = qMin(minMenu, val);
                maxMenu = qMax(maxMenu, val);
            }

            DeviceControl control {
                propertyID,
                propertyDescription,
                "menu",
                qreal(minMenu),
                qreal(maxMenu),
                1.0,
                qreal(vals[0]),
                qreal(vals[0]),
                menu
            };

            auto &nodeId = this->m_sequenceParams[seq].nodeId;
            auto &deviceId = this->m_deviceIds[nodeId];
            this->updateControl(this->m_devicesControls[deviceId], control);

            break;
        }

        default:
            break;
        }

        break;
    }

    case SPA_TYPE_Float: {
        auto vals = reinterpret_cast<float *>(SPA_POD_BODY(values));
        qreal step = qAbs(vals[2] - vals[1]) / 100.0;

        DeviceControl control {
            propertyID,
            propertyDescription,
            "float",
            vals[1],
            vals[2],
            step,
            vals[0],
            vals[0],
            QStringList()
        };

        auto &nodeId = this->m_sequenceParams[seq].nodeId;
        auto &deviceId = this->m_deviceIds[nodeId];
        this->updateControl(this->m_devicesControls[deviceId], control);

        break;
    }

    case SPA_TYPE_Bool: {
        auto vals = reinterpret_cast<int32_t *>(SPA_POD_BODY(values));

        DeviceControl control {
            propertyID,
            propertyDescription,
            "boolean",
            0.0,
            1.0,
            1.0,
            qreal(vals[0]),
            qreal(vals[0]),
            QStringList()
        };

        auto &nodeId = this->m_sequenceParams[seq].nodeId;
        auto &deviceId = this->m_deviceIds[nodeId];
        this->updateControl(this->m_devicesControls[deviceId], control);

        break;
    }

    default:
        break;
    }
}

void CapturePipeWirePrivate::readProps(int seq, const spa_pod *param)
{
    if (SPA_POD_TYPE(param) != SPA_TYPE_Object)
        return;

    static const QVector<spa_prop> pipewireCameraSupportedProperties {
        SPA_PROP_brightness,
        SPA_PROP_contrast,
        SPA_PROP_saturation,
        SPA_PROP_hue,
        SPA_PROP_gamma,
        SPA_PROP_exposure,
        SPA_PROP_gain,
        SPA_PROP_sharpness,
    };

    struct spa_pod_prop *prop = nullptr;

    SPA_POD_OBJECT_FOREACH(reinterpret_cast<const spa_pod_object *>(param), prop) {
        if (pipewireCameraSupportedProperties.contains(spa_prop(prop->key))
            || prop->key > SPA_PROP_START_CUSTOM) {
            switch (SPA_POD_TYPE(&prop->value)) {
            case SPA_TYPE_Bool: {
                auto value = SPA_POD_VALUE(spa_pod_bool, &prop->value);

                DeviceControl control {
                    prop->key,
                    "",
                    "",
                    0.0,
                    1.0,
                    1.0,
                    qreal(value),
                    qreal(value),
                    QStringList()
                };

                auto &nodeId = this->m_sequenceParams[seq].nodeId;
                auto &deviceId = this->m_deviceIds[nodeId];
                this->updateControlValue(this->m_devicesControls[deviceId], control);

                break;
            }

            case SPA_TYPE_Int: {
                auto value = SPA_POD_VALUE(spa_pod_int, &prop->value);

                DeviceControl control {
                    prop->key,
                    "",
                    "",
                    0.0,
                    1.0,
                    1.0,
                    qreal(value),
                    qreal(value),
                    QStringList()
                };
                auto &nodeId = this->m_sequenceParams[seq].nodeId;
                auto &deviceId = this->m_deviceIds[nodeId];
                this->updateControlValue(this->m_devicesControls[deviceId], control);

                break;
            }

            case SPA_TYPE_Float: {
                auto value = SPA_POD_VALUE(spa_pod_float, &prop->value);

                DeviceControl control {
                    prop->key,
                    "",
                    "",
                    0.0,
                    1.0,
                    1.0,
                    qreal(value),
                    qreal(value),
                    QStringList()
                };
                auto &nodeId = this->m_sequenceParams[seq].nodeId;
                auto &deviceId = this->m_deviceIds[nodeId];
                this->updateControlValue(this->m_devicesControls[deviceId], control);

                break;
            }

            default:
                break;
            }
        }
    }
}

QVector<AkFrac> CapturePipeWirePrivate::readFrameRates(const spa_pod_prop *param) const
{
    uint32_t nValues = 0;
    uint32_t choice = 0;
    auto values = spa_pod_get_values(&param->value, &nValues, &choice);

    if (!values || values->type != SPA_TYPE_Fraction)
        return {};

    auto fract = reinterpret_cast<spa_fraction *>(SPA_POD_BODY(values));
    QVector<AkFrac> frameRates;

    switch (choice) {
    case SPA_CHOICE_None:
        frameRates << AkFrac(fract[0].num, fract[0].denom);

        break;

    case SPA_CHOICE_Range:
    case SPA_CHOICE_Step:
    case SPA_CHOICE_Enum:
        for (uint32_t i = 0; i < nValues; i++) {
            AkFrac frameRate(fract[i].num, fract[i].denom);

            if (!frameRate.isNull() && !frameRates.contains(frameRate))
                frameRates << frameRate;
        }

        break;

    default:
        break;
    }

    return frameRates;
}

AkCaps CapturePipeWirePrivate::videoCapsFromSpaFormat(spa_media_subtype mediaSubtype,
                                                      spa_video_format format,
                                                      const spa_rectangle &size,
                                                      const AkFrac &fps)
{
    if (mediaSubtype == SPA_MEDIA_SUBTYPE_raw) {
        return AkVideoCaps(spaFmtToAkFmt->value(format),
                           size.width,
                           size.height,
                           fps);
    }

    return AkCompressedVideoCaps(spaCompressedToStrMap->value(mediaSubtype),
                                 {AkVideoCaps::Format_yuv420p,
                                  int(size.width),
                                  int(size.height),
                                  fps});
}

void CapturePipeWirePrivate::readFormats(int seq, const spa_pod *param)
{
    if (SPA_POD_TYPE(param) != SPA_TYPE_Object)
        return;

    spa_media_subtype mediaSubtype = SPA_MEDIA_SUBTYPE_unknown;
    spa_video_format format = SPA_VIDEO_FORMAT_UNKNOWN;
    spa_rectangle size;

    if (spa_pod_parse_object(param,
                             SPA_TYPE_OBJECT_Format , nullptr,
                             SPA_FORMAT_mediaSubtype, SPA_POD_Id(&mediaSubtype),
                             SPA_FORMAT_VIDEO_format, SPA_POD_Id(&format),
                             SPA_FORMAT_VIDEO_size  , SPA_POD_Rectangle(&size)) < 0) {
        return;
    }

    if (mediaSubtype == SPA_MEDIA_SUBTYPE_raw) {
        if (!spaFmtToAkFmt->contains(format))
            return;
    } else {
        if (!spaCompressedToStrMap->contains(mediaSubtype))
            return;
    }

    QVector<AkFrac> frameRates;
    auto frameRate = spa_pod_object_find_prop(reinterpret_cast<const spa_pod_object *>(param),
                                              nullptr,
                                              SPA_FORMAT_VIDEO_framerate);

    if (frameRate)
        frameRates << this->readFrameRates(frameRate);

    if (frameRates.isEmpty())
        frameRates << AkFrac(30, 1);

    auto &nodeId = this->m_sequenceParams[seq].nodeId;
    auto &deviceId = this->m_deviceIds[nodeId];
    auto &rawFormats = this->m_rawFormats[deviceId];
    auto &encodedFormats = this->m_encodedFormats[deviceId];
    auto &widthRange = this->m_widthRange[deviceId];
    auto &heightRange = this->m_heightRange[deviceId];
    auto &fpsRange = this->m_frameRateRange[deviceId];
    auto &deviceCaps = this->m_devicesCaps[deviceId];

    for (auto &fps: frameRates) {
        auto caps =
            this->videoCapsFromSpaFormat(mediaSubtype, format, size, fps);
        auto it = std::find_if(deviceCaps.begin(),
                               deviceCaps.end(),
                               [&caps] (const DeviceSpaFormat &devCaps) {
                                   return devCaps.caps == caps;
                               });

        if (it != deviceCaps.end())
            continue;

        deviceCaps << DeviceSpaFormat(caps, mediaSubtype, format);
        widthRange.first = qMin(widthRange.first, int(size.width));
        widthRange.second = qMax(widthRange.second, int(size.width));
        heightRange.first = qMin(heightRange.first, int(size.height));
        heightRange.second = qMax(heightRange.second, int(size.height));
        fpsRange.first = qMin(fpsRange.first, fps);
        fpsRange.second = qMax(fpsRange.second, fps);
    }

    if (mediaSubtype == SPA_MEDIA_SUBTYPE_raw)
        if (!rawFormats.contains(format))
            rawFormats << format;

    if (mediaSubtype != SPA_MEDIA_SUBTYPE_raw)
        if (!encodedFormats.contains(mediaSubtype))
            encodedFormats << mediaSubtype;

    this->m_widthRange[deviceId] = widthRange;
    this->m_heightRange[deviceId] = heightRange;
    this->m_frameRateRange[deviceId] = fpsRange;
}

void CapturePipeWirePrivate::updateControl(DeviceControls &deviceControls,
                                           const DeviceControl &control) const
{
    for (auto &control_: deviceControls)
        if (control_.id == control.id) {
            control_.description = control.description;
            control_.type = control.type;
            control_.min = control.min;
            control_.max = control.max;
            control_.step = control.step;
            control_.def = control.def;
            control_.menu = control.menu;

            return;
        }

    deviceControls << control;
}

void CapturePipeWirePrivate::updateControlValue(DeviceControls &deviceControls,
                                                const DeviceControl &control) const
{
    for (auto &control_: deviceControls)
        if (control_.id == control.id) {
            control_.value = control.value;

            return;
        }

    deviceControls << control;
}

void CapturePipeWirePrivate::nodeInfoChanged(void *userData,
                                             const pw_node_info *info)
{
    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);

    for (uint32_t i = 0; i < info->n_params; i++) {
        if (!(info->params[i].flags & SPA_PARAM_INFO_READ))
            continue;

        auto &id = info->params[i].id;

        switch (id) {
        case SPA_PARAM_PropInfo: {
            auto node = self->m_deviceNodes.value(info->id);

            if (!node)
                return;

            auto &deviceId = self->m_deviceIds[info->id];

            if (!self->m_devicesControls.contains(deviceId))
                self->m_devicesControls[deviceId] = {};

            auto seq = pw_node_enum_params(node,
                                           0,
                                           id,
                                           0,
                                           -1,
                                           nullptr);
            self->m_sequenceParams[seq] = {info->id, id};
            pw_core_sync(self->m_pwCore, PW_ID_CORE, seq);

            break;
        }

        case SPA_PARAM_Props: {
            auto node = self->m_deviceNodes.value(info->id);

            if (!node)
                return;

            auto &deviceId = self->m_deviceIds[info->id];

            if (!self->m_devicesControls.contains(deviceId))
                self->m_devicesControls[deviceId] = {};

            auto seq = pw_node_enum_params(node,
                                           0,
                                           id,
                                           0,
                                           -1,
                                           nullptr);
            self->m_sequenceParams[seq] = {info->id, id};
            pw_core_sync(self->m_pwCore, PW_ID_CORE, seq);

            break;
        }

        case SPA_PARAM_EnumFormat: {
            auto node = self->m_deviceNodes.value(info->id);

            if (!node)
                return;

            auto &deviceId = self->m_deviceIds[info->id];

            if (!self->m_devicesCaps.contains(deviceId))
                self->m_devicesCaps[deviceId] = {};

            if (!self->m_rawFormats.contains(deviceId))
                self->m_rawFormats[deviceId] = {};

            if (!self->m_encodedFormats.contains(deviceId))
                self->m_encodedFormats[deviceId] = {};

            if (!self->m_widthRange.contains(deviceId))
                self->m_widthRange[deviceId] =
                    {std::numeric_limits<int>::max(), 0};

            if (!self->m_heightRange.contains(deviceId))
                self->m_heightRange[deviceId] =
                    {std::numeric_limits<int>::max(), 0};

            if (!self->m_frameRateRange.contains(deviceId))
                self->m_frameRateRange[deviceId] =
                    {{std::numeric_limits<qint64>::max(), 1},
                     {0, 1}};

            auto seq = pw_node_enum_params(node,
                                           0,
                                           id,
                                           0,
                                           -1,
                                           nullptr);
            self->m_sequenceParams[seq] = {info->id, id};
            pw_core_sync(self->m_pwCore, PW_ID_CORE, seq);

            break;
        }

        default:
            break;
        }
    }
}

void CapturePipeWirePrivate::nodeParamChanged(void *userData,
                                              int seq,
                                              uint32_t id,
                                              uint32_t index,
                                              uint32_t next,
                                              const spa_pod *param)
{
    Q_UNUSED(id)
    Q_UNUSED(index)
    Q_UNUSED(next)

    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);

    switch (self->m_sequenceParams[seq].paramId) {
    case SPA_PARAM_PropInfo:
        self->readPropInfo(seq, param);

        break;

    case SPA_PARAM_Props:
        self->readProps(seq, param);

        break;

    case SPA_PARAM_EnumFormat:
        self->readFormats(seq, param);

        break;

    default:
        break;
    }
}

void CapturePipeWirePrivate::deviceAdded(void *userData,
                                         uint32_t id,
                                         uint32_t permissions,
                                         const char *type,
                                         uint32_t version,
                                         const spa_dict *props)
{
    Q_UNUSED(permissions)
    Q_UNUSED(version)

    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);

    if (QString(type) != PW_TYPE_INTERFACE_Node)
        return;

    if (!props)
        return;

    auto mediaClass = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
    auto mediaRole = spa_dict_lookup(props, PW_KEY_MEDIA_ROLE);

    if (QString(mediaClass) != "Video/Source"
        || QString(mediaRole) != "Camera") {
        return;
    }

    auto path = spa_dict_lookup(props, PW_KEY_OBJECT_PATH);

    if (!path)
        return;

    // A node without name cannot be identified by the application.
    auto name = spa_dict_lookup(props, PW_KEY_NODE_NAME);

    if (!name)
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

    if (!self->m_devices.contains(name))
        self->m_devices << name;

    self->m_descriptions[name] = description;
    self->m_deviceIds[id] = name;
    self->m_deviceSerials[id] = serial? QString(serial): QString();
    self->m_deviceNodes[id] = node;

    // Key the listener hook by the node's global id, not by its name: a hook
    // still linked into another proxy's listener list must never be reused,
    // or that list gets corrupted and the next event crashes.
    if (self->m_nodeHooks.contains(id))
        spa_hook_remove(&self->m_nodeHooks[id]);

    self->m_nodeHooks[id] = {};
    auto &hook = self->m_nodeHooks[id];
    self->pwProxyAddObjectListener(reinterpret_cast<pw_proxy *>(node),
                                   &hook,
                                   &pipewireCameraNodeEvents,
                                   self);
    emit self->self->webcamsChanged(self->m_devices);
}

void CapturePipeWirePrivate::deviceRemoved(void *userData, uint32_t id)
{
    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);
    auto name = self->m_deviceIds.value(id);

    if (name.isEmpty())
        return;

    auto node = self->m_deviceNodes.take(id);
    self->m_deviceIds.remove(id);
    self->m_deviceSerials.remove(id);

    if (self->m_nodeHooks.contains(id)) {
        spa_hook_remove(&self->m_nodeHooks[id]);
        self->m_nodeHooks.remove(id);
    }

    // The proxy created by pw_registry_bind() is owned by us.
    if (node)
        self->pwProxyDestroy(reinterpret_cast<pw_proxy *>(node));

    // Another node may share this name: the webcam stays, with its data.
    if (self->isNameInUse(name))
        return;

    self->m_devices.removeAll(name);
    self->m_descriptions.remove(name);
    self->m_devicesCaps.remove(name);
    self->m_rawFormats.remove(name);
    self->m_encodedFormats.remove(name);
    self->m_widthRange.remove(name);
    self->m_heightRange.remove(name);
    self->m_frameRateRange.remove(name);
    self->m_devicesControls.remove(name);
    emit self->self->webcamsChanged(self->m_devices);
}

void CapturePipeWirePrivate::onStreamStateChanged(void *userData,
                                                  enum pw_stream_state old,
                                                  enum pw_stream_state state,
                                                  const char *error)
{
    Q_UNUSED(old)
    Q_UNUSED(userData)

    qDebug() << "PipeWire stream state:" << pw_stream_state_as_string(state);

    if (error && *error)
        qWarning() << "PipeWire stream error:" << error;

    switch (state) {
    case PW_STREAM_STATE_ERROR:
        qCritical() << "Stream entered error state";
        break;
    case PW_STREAM_STATE_PAUSED:
        qDebug() << "Stream paused, waiting for buffers...";
        break;
    case PW_STREAM_STATE_STREAMING:
        qDebug() << "Stream streaming";
        break;
    default:
        break;
    }
}

void CapturePipeWirePrivate::onParamChanged(void *userData,
                                            uint32_t id,
                                            const spa_pod *param)
{
    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);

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

        if (mediaType != SPA_MEDIA_TYPE_video ||
            mediaSubtype != SPA_MEDIA_SUBTYPE_raw)
            return;

        spa_video_info_raw info;

        if (spa_format_video_raw_parse(param, &info) < 0)
            return;

        AkFrac fps(info.framerate.num, info.framerate.denom);
        self->m_curCaps =
            {spaFmtToAkFmt->value(info.format, AkVideoCaps::Format_none),
             int(info.size.width),
             int(info.size.height),
             fps};

        // Tell the server how we want the buffers to be allocated.
        // Without this, the server may pick a buffer size/stride
        // that doesn't match what we expect.
        AkVideoPacket packet(self->m_curCaps);
        auto stride = quint32(packet.lineSize(0));
        auto size = quint32(packet.size());

        uint8_t buffer[1024];
        auto podBuilder = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        const spa_pod *params[1];
        params[0] =
            reinterpret_cast<const spa_pod *>(
                spa_pod_builder_add_object(
                    &podBuilder,
                    SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
                    SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(8, 2, 32),
                    SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1),
                    SPA_PARAM_BUFFERS_size, SPA_POD_Int(size),
                    SPA_PARAM_BUFFERS_stride, SPA_POD_Int(stride),
                    SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(1 << SPA_DATA_MemPtr)));

        self->pwStreamUpdateParams(self->m_pwStream, params, 1);

        break;
    }

    default:
        break;
    }
}

void CapturePipeWirePrivate::onProcess(void *userData)
{
    auto self = reinterpret_cast<CapturePipeWirePrivate *>(userData);
    auto buffer = self->pwStreamDequeueBuffer(self->m_pwStream);

    if (!buffer)
       return;

    if (!buffer->buffer || !buffer->buffer->datas || buffer->buffer->n_datas < 1) {
        self->pwStreamQueueBuffer(self->m_pwStream, buffer);

        return;
    }

    if (!buffer->buffer->datas[0].data) {
        self->pwStreamQueueBuffer(self->m_pwStream, buffer);

        return;
    }

    AkVideoPacket packet(self->m_curCaps);
    auto nPlanes = qMin<size_t>(packet.planes(), buffer->buffer->n_datas);
    auto height = packet.caps().height();

    for (size_t plane = 0; plane < nPlanes; ++plane) {
        auto &srcData = buffer->buffer->datas[plane];

        if (!srcData.data || !srcData.chunk)
            continue;

        auto iLineSize = srcData.chunk->stride;
        auto oLineSize = packet.lineSize(plane);
        auto copyLineSize = qMin<size_t>(size_t(iLineSize), size_t(oLineSize));

        if (copyLineSize < 1)
            continue;

        auto srcBase = reinterpret_cast<quint8 *>(srcData.data);
        auto heightDiv = packet.heightDiv(plane);

        if (heightDiv == 0 && iLineSize == oLineSize) {
            memcpy(packet.plane(plane), srcBase, oLineSize * height);
        } else {
            for (int y = 0; y < height; ++y) {
                auto yp = y >> heightDiv;
                memcpy(packet.line(plane, y),
                       srcBase + yp * iLineSize,
                       copyLineSize);
            }
        }
    }

    auto fps = self->m_curCaps.fps();
    auto pts = qRound64(QTime::currentTime().msecsSinceStartOfDay()
                        * fps.value() / 1e3);
    packet.setPts(pts);
    packet.setDuration(1);
    packet.setTimeBase(fps.invert());
    packet.setIndex(0);
    packet.setId(self->m_id);

    self->m_mutex.lockForWrite();
    self->m_curPacket = packet;
    self->m_waitCondition.wakeAll();
    self->m_mutex.unlock();

    self->pwStreamQueueBuffer(self->m_pwStream, buffer);
}

QVariantMap CapturePipeWirePrivate::controlStatus(const QVariantList &controls) const
{
    QVariantMap controlStatus;

    for (auto &control: controls) {
        auto params = control.toList();
        auto controlName = params[0].toString();
        controlStatus[controlName] = params[6];
    }

    return controlStatus;
}

QVariantMap CapturePipeWirePrivate::mapDiff(const QVariantMap &map1,
                                            const QVariantMap &map2) const
{
    QVariantMap map;

    for (auto it = map2.cbegin(); it != map2.cend(); it++)
        if (!map1.contains(it.key())
            || map1[it.key()] != it.value()) {
            map[it.key()] = it.value();
        }

    return map;
}

void CapturePipeWirePrivate::setControls(const QVariantMap &controls)
{
    if (!this->m_pwLoop)
        return;

    // The tables are written by the PipeWire thread: hold its lock from the
    // first read until the last use of what was read.
    PwLoopLocker locker(this);

    if (!this->m_devicesControls.contains(this->m_curDevice))
        return;

    auto &controlsTable = this->m_devicesControls[this->m_curDevice];
    auto node =
        this->m_deviceNodes.value(this->m_deviceIds.key(this->m_curDevice));

    if (!node)
        return;

    for (auto it = controls.cbegin(); it != controls.cend(); it++)
        for (auto &control: controlsTable)
            if (control.description == it.key()) {
                char buffer[1024];
                auto podBuilder = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
                struct spa_pod_frame podFrame;

                spa_pod_builder_push_object(&podBuilder,
                                            &podFrame,
                                            SPA_TYPE_OBJECT_Props,
                                            SPA_PARAM_Props);

                if (control.type == "integer")
                    spa_pod_builder_add(&podBuilder,
                                        control.id,
                                        SPA_POD_Int(it.value().toInt()),
                                        nullptr);
                else if (control.type == "float")
                    spa_pod_builder_add(&podBuilder,
                                        control.id,
                                        SPA_POD_Float(it.value().toFloat()),
                                        nullptr);
                else if (control.type == "boolean")
                    spa_pod_builder_add(&podBuilder,
                                        control.id,
                                        SPA_POD_Bool(it.value().toBool()),
                                        nullptr);
                else
                  continue;

                auto param =
                    reinterpret_cast<spa_pod *>(spa_pod_builder_pop(&podBuilder,
                                                                    &podFrame));
                pw_node_set_param(node, SPA_PARAM_Props, 0, param);
            }
}

const spa_pod *CapturePipeWirePrivate::buildFormat(spa_pod_builder *podBuilder,
                                                   spa_media_subtype mediaSubtype,
                                                   spa_video_format format,
                                                   int width,
                                                   int height,
                                                   const AkFrac &fps) const
{
    const auto &widthRange = this->m_widthRange[this->m_curDevice];
    const auto &heightRange = this->m_heightRange[this->m_curDevice];
    const auto &fpsRange = this->m_frameRateRange[this->m_curDevice];

    auto defFrameSize = SPA_RECTANGLE(quint32(width), quint32(height));
    auto minFrameSize = SPA_RECTANGLE(uint32_t(widthRange.first),
                                      uint32_t(heightRange.first));
    auto maxFrameSize = SPA_RECTANGLE(uint32_t(widthRange.second),
                                      uint32_t(heightRange.second));

    auto defFps = SPA_FRACTION(quint32(fps.num()), quint32(fps.den()));
    auto minFps = SPA_FRACTION(uint32_t(fpsRange.first.num()),
                               uint32_t(fpsRange.first.den()));
    auto maxFps = SPA_FRACTION(uint32_t(fpsRange.second.num()),
                               uint32_t(fpsRange.second.den()));

    struct spa_pod_frame podFrame[2];
    spa_pod_builder_push_object(podBuilder,
                                &podFrame[0],
                                SPA_TYPE_OBJECT_Format,
                                SPA_PARAM_EnumFormat);
    spa_pod_builder_add(podBuilder,
                        SPA_FORMAT_mediaType,
                        SPA_POD_Id(SPA_MEDIA_TYPE_video),
                        0);
    spa_pod_builder_add(podBuilder,
                        SPA_FORMAT_mediaSubtype,
                        SPA_POD_Id(mediaSubtype),
                        0);
    spa_pod_builder_add(podBuilder,
                        SPA_FORMAT_VIDEO_format,
                        SPA_POD_Id(format),
                        0);
    spa_pod_builder_push_choice(podBuilder, &podFrame[1], SPA_CHOICE_Enum, 0);

    QVector<spa_video_format> formatChoices;

    if (mediaSubtype == SPA_MEDIA_SUBTYPE_raw) {
        formatChoices << format
                      << this->m_rawFormats[this->m_curDevice];
    } else {
        formatChoices << format
                      << SPA_VIDEO_FORMAT_ENCODED;
    }

    int i = 0;

    for (auto &fmt: formatChoices) {
          if (i == 0)
             spa_pod_builder_id(podBuilder, fmt);

        spa_pod_builder_id(podBuilder, fmt);
        i++;
    }

    spa_pod_builder_pop(podBuilder, &podFrame[1]);
    spa_pod_builder_add(podBuilder, SPA_FORMAT_VIDEO_size,
                        SPA_POD_CHOICE_RANGE_Rectangle(
                            &defFrameSize,
                            &minFrameSize,
                            &maxFrameSize),
                        0);
    spa_pod_builder_add(podBuilder, SPA_FORMAT_VIDEO_framerate,
                        SPA_POD_CHOICE_RANGE_Fraction(
                            &defFps,
                            &minFps,
                            &maxFps),
                        0);
    auto pod = spa_pod_builder_pop(podBuilder, &podFrame[0]);

    return reinterpret_cast<const spa_pod *>(pod);
}

void CapturePipeWirePrivate::subTypeAndFormatFromCaps(const QString &device,
                                                      const AkCaps &caps,
                                                      spa_media_subtype &subType,
                                                      spa_video_format &format) const
{
    subType = SPA_MEDIA_SUBTYPE_unknown;
    format = SPA_VIDEO_FORMAT_UNKNOWN;

    PwLoopLocker locker(this);

    if (!this->m_devicesCaps.contains(device))
        return;

    for (const auto &fmt: this->m_devicesCaps[device])
        if (fmt.caps == caps) {
            subType = fmt.subType;
            format = fmt.format;

            break;
        }
}

#include "moc_capturepipewire.cpp"
