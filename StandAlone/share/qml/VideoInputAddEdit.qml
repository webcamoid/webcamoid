/* Webcamoid, camera capture application.
 * Copyright (C) 2015  Gonzalo Exequiel Pedone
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
    id: addEdit
    standardButtons: Dialog.Ok | Dialog.Cancel
    width: physicalWidth <= 100 || physicalHeight <= 100?
               wdgMainWidget.contentItem.width:
               wdgMainWidget.contentItem.width * 0.75
    height: physicalWidth <= 100 || physicalHeight <= 100?
                wdgMainWidget.contentItem.height:
                wdgMainWidget.contentItem.height * 0.75
    modal: true

    parent: Overlay.overlay
    x: wdgMainWidget.contentItem.mapToItem(parent,
        (wdgMainWidget.contentItem.width - width) / 2, 0).x
    y: wdgMainWidget.contentItem.mapToItem(parent,
        0, (wdgMainWidget.contentItem.height - height) / 2).y

    property int sourceId: -1
    property real physicalWidth:
        wdgMainWidget.contentItem.width / Screen.pixelDensity
    property real physicalHeight:
        wdgMainWidget.contentItem.height / Screen.pixelDensity
    property bool editMode: false
    property int mediaType: VideoInputAddEdit.MediaType.FileMedia

    readonly property string filePrefix: Ak.platform() == "windows"?
                                             "file:///":
                                             "file://"

    signal edited()

    onVisibleChanged: {
        if (addEdit.mediaType == VideoInputAddEdit.MediaType.FileMedia)
            fileDescription.forceActiveFocus()
        else if (addEdit.mediaType == VideoInputAddEdit.MediaType.TextMedia)
            textDescription.forceActiveFocus()
        else
            urlDescription.forceActiveFocus()
    }

    function isFile(url)
    {
        if (RegExp("^" + addEdit.filePrefix, "gi").test(url))
            return true

        return !RegExp("^[a-z][a-z0-9+-.]*://", "gi").test(url)
    }

    function defaultDescription(url)
    {
        let ids = videoLayer.sourceIds()

        for (let i = 0; i < ids.length; i++)
            if (videoLayer.sourceDevice(ids[i]) === url)
                return videoLayer.sourceLabel(ids[i])

        return mediaTools.fileNameFromUri(url)
    }

    function openOptions(sourceId)
    {
        addEdit.sourceId = sourceId
        fileDescription.text = addEdit.sourceId >= 0?
                                    videoLayer.sourceLabel(addEdit.sourceId):
                                    ""
        urlDescription.text = fileDescription.text
        textDescription.text = fileDescription.text
        filePath.labelText = ""
        urlPath.text = ""

        if (addEdit.sourceId >= 0) {
            let device = videoLayer.sourceDevice(addEdit.sourceId)

            if (device.indexOf(videoLayer.textDevicePrefix()) === 0) {
                addEdit.mediaType = VideoInputAddEdit.MediaType.TextMedia
                textDescription.text =
                        videoLayer.sourceCustomLabel(addEdit.sourceId)
                textDescription.placeholderText =
                        qsTr("Leave empty to use the text")
                title = qsTr("Rename text source")
            } else if (device.indexOf(videoLayer.colorDevicePrefix()) === 0) {
                addEdit.mediaType = VideoInputAddEdit.MediaType.TextMedia
                textDescription.text =
                        videoLayer.sourceCustomLabel(addEdit.sourceId)
                textDescription.placeholderText =
                        qsTr("Leave empty to use the color")
                title = qsTr("Rename color source")
            } else if (addEdit.isFile(device)) {
                addEdit.mediaType = VideoInputAddEdit.MediaType.FileMedia
                filePath.labelText = device
                title = qsTr("Edit media file source")
            } else {
                addEdit.mediaType = VideoInputAddEdit.MediaType.UrlMedia
                urlPath.text = device
                title = qsTr("Edit media URL source")
            }
        } else {
            title = mediaType === VideoInputAddEdit.MediaType.FileMedia?
                        qsTr("Add media file source"):
                        qsTr("Add media URL source")
        }

        open()
    }

    enum MediaType {
        FileMedia,
        UrlMedia,
        TextMedia
    }

    ColumnLayout {
        anchors.fill: parent

        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: addEdit.mediaType

            ScrollView {
                id: fileScrollView
                width: stack.width
                height: stack.height
                contentHeight: fileLayout.height
                clip: true

                ColumnLayout {
                    id: fileLayout
                    width: fileScrollView.width

                    Label {
                        id: txtDescriptionFile
                        text: qsTr("Description")
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    TextField {
                        id: fileDescription
                        placeholderText: qsTr("Source title")
                        Accessible.name: txtDescriptionFile.text
                        text: addEdit.sourceId >= 0?
                                  videoLayer.sourceLabel(addEdit.sourceId):
                                  ""
                        selectByMouse: true
                        Layout.fillWidth: true
                    }
                    Label {
                        id: txtPath
                        text: qsTr("Path")
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    AK.ActionTextField {
                        id: filePath
                        icon.source: "image://icons/search"
                        labelText: addEdit.sourceId >= 0?
                                        videoLayer.sourceDevice(addEdit.sourceId):
                                        ""
                        placeholderText: qsTr("File path")
                        buttonText: qsTr("Search file to use as source")
                        Layout.fillWidth: true

                        onButtonClicked: fileDialog.open()
                    }
                }
            }
            ScrollView {
                id: urlScrollView
                width: stack.width
                height: stack.height
                contentHeight: urlLayout.height
                clip: true

                ColumnLayout {
                    id: urlLayout
                    width: urlScrollView.width

                    Label {
                        id: txtDescriptionUrl
                        text: qsTr("Description")
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    TextField {
                        id: urlDescription
                        placeholderText: qsTr("Source title")
                        Accessible.name: txtDescriptionUrl.text
                        text: addEdit.sourceId >= 0?
                                  videoLayer.sourceLabel(addEdit.sourceId):
                                  ""
                        selectByMouse: true
                        Layout.fillWidth: true
                    }
                    Label {
                        id: txtUrl
                        text: qsTr("URL")
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    TextField {
                        id: urlPath
                        placeholderText: "https://example-site.com/video.webm"
                        Accessible.name: txtUrl.text
                        text: addEdit.sourceId >= 0?
                                    videoLayer.sourceDevice(addEdit.sourceId):
                                    ""
                        selectByMouse: true
                        Layout.fillWidth: true
                    }
                }
            }
            ScrollView {
                id: textScrollView
                width: stack.width
                height: stack.height
                contentHeight: textLayout.height
                clip: true

                ColumnLayout {
                    id: textLayout
                    width: textScrollView.width

                    Label {
                        id: txtDescriptionText
                        text: qsTr("Description")
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    TextField {
                        id: textDescription
                        placeholderText: qsTr("Leave empty to use the text")
                        Accessible.name: txtDescriptionText.text
                        selectByMouse: true
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }

    onAccepted: {
        let description = ""
        let uri = ""

        if (addEdit.mediaType == VideoInputAddEdit.MediaType.TextMedia) {
            if (addEdit.sourceId >= 0) {
                // An empty description goes back to using the text.
                description = textDescription.text.trim()
                videoLayer.setSourceLabel(addEdit.sourceId, description)
                addEdit.edited()
            }

            return
        }

        if (addEdit.mediaType == VideoInputAddEdit.MediaType.FileMedia) {
            description = fileDescription.text
            uri = filePath.labelText

            if (Ak.platform() == "android")
                uri = mediaTools.organizeFile(uri)
        } else {
            description = urlDescription.text
            uri = urlPath.text
        }

        if (uri.length > 0) {
            if (description.length < 1)
                description = addEdit.defaultDescription(uri)

            let oldUri = addEdit.sourceId >= 0?
                            videoLayer.sourceDevice(addEdit.sourceId):
                            ""

            if (oldUri !== uri)
                videoLayer.removeSource(addEdit.sourceId)

            let id = addEdit.sourceId >= 0 && oldUri === uri?
                        addEdit.sourceId:
                        videoLayer.addSource(uri)

            if (id >= 0) {
                videoLayer.setSourceLabel(id, description)
                addEdit.edited()
            }
        }
    }

    LABS.FileDialog {
        id: fileDialog
        title: qsTr("Choose the file to add as source")
        fileMode: LABS.FileDialog.OpenFile
        selectedNameFilter.index: 0
        nameFilters: videoLayer.videoSourceFileFilters

        onAccepted: {
            let fpath = mediaTools.urlToLocalFile(fileDialog.file)
            let suffix = fpath.split('.').pop()

            if (videoLayer.supportedFileFormats.indexOf(suffix) < 0)
                return;

            filePath.labelText = fpath;
            urlPath.text = "";
            fileDescription.text =
                    addEdit.defaultDescription(filePath.labelText);
            urlDescription.text = fileDescription.text;
        }
    }
}
