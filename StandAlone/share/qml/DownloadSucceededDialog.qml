/* Webcamoid, camera capture application.
 * Copyright (C) 2021  Gonzalo Exequiel Pedone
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

import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import Ak
import Webcamoid

Dialog {
    standardButtons: Dialog.Yes | Dialog.No
    width: physicalWidth <= 100 || physicalHeight <= 100?
                wdgMainWidget.contentItem.width: wdgMainWidget.contentItem.width * 0.5
    height: physicalWidth <= 100 || physicalHeight <= 100?
                 wdgMainWidget.contentItem.height: wdgMainWidget.contentItem.height * 0.5
    modal: true
    parent: Overlay.overlay
    x: wdgMainWidget.contentItem.mapToItem(parent,
                                           (wdgMainWidget.contentItem.width - width) / 2,
                                           0).x
    y: wdgMainWidget.contentItem.mapToItem(parent,
                                           0,
                                           (wdgMainWidget.contentItem.height - height) / 2).y
    title: qsTr("Download ready")

    property real physicalWidth: wdgMainWidget.contentItem.width / Screen.pixelDensity
    property real physicalHeight: wdgMainWidget.contentItem.height / Screen.pixelDensity
    property string installerFile: ""

    function openWithInstaller(installer)
    {
        installerFile = installer
        open()
        forceActiveFocus()
    }

    ScrollView {
        id: view
        anchors.fill: parent

        Label {
            text: qsTr("Install the virtual camera?")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }

    onAccepted: virtualCameras.executeVCamInstaller(installerFile)
}
