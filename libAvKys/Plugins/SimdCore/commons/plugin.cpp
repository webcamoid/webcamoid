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

#include "plugin.h"
#include "../commons/simdcore.h"

Q_DECL_UNUSED static const char *pluginDescriptions[] = {
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/AVX)
    QT_TRANSLATE_NOOP("PluginDescription", "AVX optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/AVX2)
    QT_TRANSLATE_NOOP("PluginDescription", "AVX2 optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/MMX)
    QT_TRANSLATE_NOOP("PluginDescription", "MMX optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/NEON)
    QT_TRANSLATE_NOOP("PluginDescription", "NEON optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/RVV)
    QT_TRANSLATE_NOOP("PluginDescription", "RISC-V Vector Extension optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/SSE)
    QT_TRANSLATE_NOOP("PluginDescription", "SSE optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/SSE2)
    QT_TRANSLATE_NOOP("PluginDescription", "SSE2 optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/SSE4.1)
    QT_TRANSLATE_NOOP("PluginDescription", "SSE4.1 optimizations for the core library"),
    //: Name of the plugin or video effect (SimdOptimizations/Core/Impl/SVE)
    QT_TRANSLATE_NOOP("PluginDescription", "SVE optimizations for the core library")
};

QObject *Plugin::create()
{
    return new SimdCore();
}

#include "moc_plugin.cpp"
