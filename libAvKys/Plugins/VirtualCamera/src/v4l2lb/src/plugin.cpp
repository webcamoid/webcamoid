/* Webcamoid, camera capture application.
 * Copyright (C) 2020  Gonzalo Exequiel Pedone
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

#include "plugin.h"
#include "vcamv4l2lb.h"

//: Name of the plugin or video effect (VideoSink/VirtualCamera/Impl/v4l2loopback)
Q_DECL_UNUSED static const char *pluginDescription =
    QT_TRANSLATE_NOOP("PluginDescription", "Create a virtual camera using v4l2loopback driver");

QObject *Plugin::create()
{
    return new VCamV4L2LoopBack();
}

#include "moc_plugin.cpp"
