/* Webcamoid, camera capture application.
 * Copyright (C) 2026  Gonzalo Exequiel Pedone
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

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QMutex>
#include <QMutexLocker>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

extern "C" {
    #include <libavcodec/avcodec.h>
    #include <libavutil/avutil.h>
}

#include "videoprobecache.h"

class VideoProbeCachePrivate
{
    public:
        static constexpr qint64 TTL_SECS = 7 * 24 * 3600;
        QMutex m_mutex;
        QSettings *m_settings {nullptr};
        bool m_enabled {false};

        VideoProbeCachePrivate();
        ~VideoProbeCachePrivate();

        // Anything that can change which encoders work invalidates the cache.
        static QString fingerprint();
};

VideoProbeCache &VideoProbeCache::instance()
{
    static VideoProbeCache cache;

    return cache;
}

bool VideoProbeCache::lookup(const QString &codec, bool *available)
{
    QMutexLocker locker(&this->d->m_mutex);

    if (!this->d->m_enabled)
        return false;

    auto value = this->d->m_settings->value("codecs/" + codec).toString();
    auto parts = value.split(':');

    if (parts.size() != 2)
        return false;

    bool ok = false;
    auto timestamp = parts[1].toLongLong(&ok);

    if (!ok
        || timestamp > QDateTime::currentSecsSinceEpoch()
        || QDateTime::currentSecsSinceEpoch() - timestamp > VideoProbeCachePrivate::TTL_SECS)
        return false;

    *available = parts[0] == "1";

    return true;
}

void VideoProbeCache::store(const QString &codec, bool available)
{
    QMutexLocker locker(&this->d->m_mutex);

    if (!this->d->m_enabled)
        return;

    this->d->m_settings->setValue("codecs/" + codec,
                                  QString("%1:%2")
                                  .arg(available? 1: 0)
                                  .arg(QDateTime::currentSecsSinceEpoch()));
    this->d->m_settings->sync();
}

VideoProbeCache::VideoProbeCache()
{
    this->d = new VideoProbeCachePrivate;
}

VideoProbeCache::~VideoProbeCache()
{
    delete this->d;
}

VideoProbeCachePrivate::VideoProbeCachePrivate()
{
    if (qEnvironmentVariableIsSet("WEBCAMOID_NO_CODEC_CACHE"))
        return;

    auto dirPath =
            QStandardPaths::writableLocation(QStandardPaths::CacheLocation);

    if (dirPath.isEmpty() || !QDir().mkpath(dirPath))
        return;

    this->m_settings =
            new QSettings(QDir(dirPath).absoluteFilePath("videoencoder_probe.ini"),
                          QSettings::IniFormat);
    auto fingerprint = VideoProbeCachePrivate::fingerprint();

    if (this->m_settings->value("fingerprint").toString() != fingerprint) {
        this->m_settings->clear();
        this->m_settings->setValue("fingerprint", fingerprint);
        this->m_settings->sync();
    }

    this->m_enabled = true;
}

VideoProbeCachePrivate::~VideoProbeCachePrivate()
{
    delete this->m_settings;
}

QString VideoProbeCachePrivate::fingerprint()
{
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(QByteArray(av_version_info()));
    hash.addData(QByteArray(avcodec_configuration()));
    hash.addData(QByteArray::number(avcodec_version()));
    hash.addData(QSysInfo::kernelVersion().toUtf8());

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // GPU nodes appearing or disappearing (new GPU, driver loaded).
    hash.addData(QDir("/dev/dri")
                 .entryList(QDir::System | QDir::NoDotAndDotDot,
                            QDir::Name)
                 .join(',')
                 .toUtf8());
    hash.addData(QDir("/dev")
                 .entryList({"nvidia*"}, QDir::System, QDir::Name)
                 .join(',')
                 .toUtf8());
#endif

    return QString::fromLatin1(hash.result().toHex());
}
