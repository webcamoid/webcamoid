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

#ifndef VIDEOPROBECACHE_H
#define VIDEOPROBECACHE_H

#include <QString>

class VideoProbeCachePrivate;

// Persistent cache for the encoder probe results. Opening every encoder to
// check if it works is slow, so the result is stored on disk and reused while
// nothing relevant changes. Set WEBCAMOID_NO_CODEC_CACHE to disable it.
class VideoProbeCache
{
    public:
        static VideoProbeCache &instance();
        bool lookup(const QString &codec, bool *available);
        void store(const QString &codec, bool available);

    private:
        VideoProbeCachePrivate *d;

        VideoProbeCache();
        ~VideoProbeCache();
        VideoProbeCache(const VideoProbeCache &other) = delete;
        VideoProbeCache &operator =(const VideoProbeCache &other) = delete;
};

#endif // VIDEOPROBECACHE_H
