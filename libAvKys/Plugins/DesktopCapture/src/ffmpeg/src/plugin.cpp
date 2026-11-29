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

#include <QGuiApplication>

#include "plugin.h"
#include "ffmpegdev.h"

//: Name of the plugin or video effect (VideoSource/DesktopCapture/Impl/FFmpeg)
Q_DECL_UNUSED static const char *pluginDescription =
    QT_TRANSLATE_NOOP("PluginDescription", "Capture screen using FFmpeg");

bool Plugin::canLoad()
{
    return qApp->platformName() == "cocoa"
           || qApp->platformName() == "windows"
           || qApp->platformName() == "xcb";
}

QObject *Plugin::create()
{
    if (!this->canLoad())
        return nullptr;

    return new FFmpegDev();
}

#include "moc_plugin.cpp"
