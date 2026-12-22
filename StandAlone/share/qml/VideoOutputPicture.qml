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

import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.platform as LABS
import Ak
import AkControls as AK

Dialog {
    id: outputPictureDialog
    title: qsTr("Virtual camera output picture")
    standardButtons: Dialog.Ok | Dialog.Cancel | Dialog.Reset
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

    signal openErrorDialog(string title, string message)

    property real physicalWidth: wdgMainWidget.contentItem.width / Screen.pixelDensity
    property real physicalHeight: wdgMainWidget.contentItem.height / Screen.pixelDensity
    readonly property string filePrefix: Ak.platform() == "windows"?
                                             "file:///":
                                             "file://"

    function toQrc(uri)
    {
        if (uri.indexOf(":") == 0)
            return "qrc" + uri

        return "file:" + uri
    }

    onVisibleChanged: {
        if (visible)
            txtTable.labelText = virtualCameras.picture

        txtTable.forceActiveFocus()
    }

    ScrollView {
        id: pictureView
        anchors.fill: parent
        contentHeight: pictureControls.height
        clip: true

        ColumnLayout {
            id: pictureControls
            width: pictureView.width

            AK.ActionTextField {
                id: txtTable
                icon.source: "image://icons/search"
                labelText: virtualCameras.picture
                placeholderText: qsTr("Virtual camera default output picture")
                buttonText: qsTr("Search image to use as default output picture")
                Layout.fillWidth: true

                onButtonClicked: fileDialog.open()
            }
            Image {
                width: AkUnit.create(160 * AkTheme.controlScale, "dp").pixels
                height: AkUnit.create(120 * AkTheme.controlScale, "dp").pixels
                fillMode: Image.PreserveAspectFit
                sourceSize: Qt.size(width, height)
                source: toQrc(txtTable.labelText)
                Layout.alignment: Qt.AlignHCenter | Qt.AlignTop
            }
        }
    }

    onAccepted: {
        virtualCameras.picture = txtTable.labelText

        if (virtualCameras.clientsPids.length < 1) {
            if (!virtualCameras.applyPicture()) {
                let title = qsTr("Can't set virtual camera picture")
                outputPictureDialog.openErrorDialog(title, virtualCameras.outputError)
            }
        } else {
            let title = qsTr("Error Removing Virtual Cameras")
            let message = Commons.vcamDriverBusyMessage()
            outputPictureDialog.openErrorDialog(title, message)
        }
    }
    onReset: {
        virtualCameras.picture = undefined
        txtTable.labelText = virtualCameras.picture
    }

    LABS.FileDialog {
        id: fileDialog
        title: qsTr("Please choose an image file")
        nameFilters: [
            qsTr("Image files (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"),
            qsTr("All files (*)")
        ]
        folder: outputPictureDialog.filePrefix + recording.imagesDirectory

        onAccepted: {
            txtTable.labelText =
                    String(file).replace(outputPictureDialog.filePrefix, "")
        }
    }
}
