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

import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import Qt.labs.settings 1.0
import Ak
import AkControls as AK
import Webcamoid

Dialog {
    title: videoSettings?
                qsTr("Video capture settings"):
                qsTr("Image capture settings")
    standardButtons: Dialog.Close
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

    property bool videoSettings: false
    property real physicalWidth: wdgMainWidget.contentItem.width / Screen.pixelDensity
    property real physicalHeight: wdgMainWidget.contentItem.height / Screen.pixelDensity
    readonly property alias useFlash: chkFlash.checked
    readonly property alias delay: cbxTimeShot.delay

    onVisibleChanged: chkFlash.forceActiveFocus()

    ScrollView {
        id: scrollView
        anchors.fill: parent

        ColumnLayout {
            width: scrollView.width

            Switch {
                id: chkFlash
                text: qsTr("Use flash")
                checked: true
                Accessible.name: text
                Accessible.description: qsTr("Use flash when taking a photo")
                Layout.fillWidth: true
            }
            AK.LabeledComboBox {
                id: cbxTimeShot
                label: qsTr("Delay")
                textRole: "text"
                enabled: chkFlash.checked
                visible: !videoSettings
                Accessible.name: qsTr("Photo timer")
                Accessible.description: qsTr("The time to wait before the photo is taken")
                Layout.fillWidth: true
                model: ListModel {
                    id: lstTimeOptions

                    ListElement {
                        text: qsTr("Now")
                        time: 0
                    }
                }

                property real delay: 0

                // The rows were created with a fixed text, so refresh it
                // when the UI language changes. The selection is kept.
                function retranslateOptions()
                {
                    for (let i = 0; i < lstTimeOptions.count; i++) {
                        let time = lstTimeOptions.get(i).time

                        lstTimeOptions.setProperty(i,
                                                   "text",
                                                   time === 0?
                                                       qsTr("Now"):
                                                       qsTr("%1 seconds").arg(time))
                    }
                }

                Connections {
                    target: mediaTools

                    function onLanguageChanged()
                    {
                        cbxTimeShot.retranslateOptions()
                    }
                }

                Component.onCompleted: {
                    for (var i = 5; i < 35; i += 5)
                        lstTimeOptions.append({text: qsTr("%1 seconds").arg(i),
                                               time: i})
                }

                onCurrentIndexChanged:
                    if (cbxTimeShot.currentIndex >= 0) {
                        let item = lstTimeOptions.get(cbxTimeShot.currentIndex)

                        if (item)
                            delay = 1000 * item.time
                    }
            }
        }
    }
}
