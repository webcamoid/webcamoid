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
import Ak
import Webcamoid

Dialog {
    id: commandDialog
    standardButtons: Dialog.Close
    closePolicy: Popup.NoAutoClose
    width: physicalWidth <= 100 || physicalHeight <= 100?
                wdgMainWidget.contentItem.width: wdgMainWidget.contentItem.width * 0.75
    height: physicalWidth <= 100 || physicalHeight <= 100?
                 wdgMainWidget.contentItem.height: wdgMainWidget.contentItem.height * 0.75
    modal: true
    parent: Overlay.overlay
    x: wdgMainWidget.contentItem.mapToItem(parent,
                                           (wdgMainWidget.contentItem.width - width) / 2,
                                           0).x
    y: wdgMainWidget.contentItem.mapToItem(parent,
                                           0,
                                           (wdgMainWidget.contentItem.height - height) / 2).y

    property real physicalWidth: wdgMainWidget.contentItem.width / Screen.pixelDensity
    property real physicalHeight: wdgMainWidget.contentItem.height / Screen.pixelDensity
    property string message: ""

    function start()
    {
        commandOutput.text = ""
        dialogButtonBox.enabled = false
    }

    function writeLine(str)
    {
        commandOutput.text += str
        scrollView.scrollPosition = commandOutput.contentHeight
    }

    function stop()
    {
        dialogButtonBox.enabled = true
    }

    ScrollView {
        id: scrollView
        ScrollBar.vertical.position: scrollPosition
        anchors.fill: parent
        contentHeight: cmdLayout.height
        clip: true

        property double scrollPosition: 0

        ColumnLayout {
            id: cmdLayout
            width: scrollView.width

            Label {
                text: commandDialog.message
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextArea {
                id: commandOutput
                wrapMode: Text.WordWrap
                readOnly: true
                selectByMouse: true
                width: scrollView.width
                color: "white"
                font.family: "monospace"
                horizontalAlignment: Text.AlignLeft
                Layout.fillWidth: true

                background: Rectangle {
                    color: "black"
                }
            }
        }
    }

    footer: DialogButtonBox {
        id: dialogButtonBox
        visible: count > 0
    }
}
