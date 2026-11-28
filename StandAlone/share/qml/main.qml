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
import QtQuick.Shapes
import Ak
import AkControls as AK
import Webcamoid

ApplicationWindow {
    id: wdgMainWidget
    title: {
        let appTitle = mediaTools.applicationName + " " + version()
        let caps = AkVideoCaps.create(videoEffects.canvasCaps)
        appTitle += " - " + caps.width + "x" + caps.height
        let fps = Math.round(AkFrac.create(caps.fps).value)

        if (videoDisplay.visible && videoDisplay.measureFps)
            fps = renderingFPS

        appTitle += " " + fps + " FPS"

        return appTitle
    }
    visible: true
    width: mediaTools.windowWidth
    height: mediaTools.windowHeight

    property int renderingFPS: 0
    property string pendingPhotoAction: ""
    property string pendingPhotoPath: ""

    readonly property string filePrefix: Ak.platform() == "windows"?
                                             "file:///":
                                             "file://"
    readonly property bool hasActiveCameraSource: {
        let ids = videoLayer.sourceIds()

        for (let i = 0; i < ids.length; i++) {
            if (videoLayer.sourceEnabled(ids[i])
                && videoLayer.sourceType(ids[i]) == VideoLayer.InputCamera)
                return true
        }

        return false
    }

    function version()
    {
        if (mediaTools.isDailyBuild) {
            let versionStr = qsTr("Daily Build")

            if (mediaTools.projectGitShortCommit.length > 0)
                versionStr += " (" + mediaTools.projectGitShortCommit + ")"

            return versionStr
        }

        return mediaTools.applicationVersion
    }

    function requestPhotoSave()
    {
        pendingPhotoAction = "save"
        pendingPhotoPath = qsTr("%1/Picture %2.%3")
                           .arg(recording.imagesDirectory)
                           .arg(mediaTools.currentTime())
                           .arg(recording.imageFormat)
        recording.takePhoto()
    }

    function requestPhotoClipboard()
    {
        pendingPhotoAction = "clipboard"
        recording.takePhoto()
    }

    function pathToUrl(path)
    {
        if (path.length < 1)
            return ""

        return wdgMainWidget.filePrefix + path
    }

    function adjustControlScale()
    {
        let physicalWidth = width / Screen.pixelDensity
        let physicalHeight = height / Screen.pixelDensity

        if (physicalWidth <= 100 || physicalHeight <= 100)
            AkTheme.controlScale = 1.0;
        else
            AkTheme.controlScale = 1.6;
    }

    onWidthChanged: {
        adjustControlScale()
        mediaTools.windowWidth = width
    }
    onHeightChanged: {
        adjustControlScale()
        mediaTools.windowHeight = height
    }

    Component.onCompleted: {
        if (Ak.platform() != "android") {
            x = (Screen.width - mediaTools.windowWidth) / 2
            y = (Screen.height - mediaTools.windowHeight) / 2
        }
    }

    // Heavy dialogs that don't have to exist at startup are created the
    // first time they are needed. This returns the loaded dialog (or the
    // wrapper item holding it), creating it if necessary.
    function lazyItem(loader)
    {
        loader.active = true

        return loader.item
    }

    Connections {
        target: mediaTools

        function onNewInstanceOpened()
        {
            wdgMainWidget.raise();
            wdgMainWidget.requestActivate()
        }
    }

    Connections {
        target: videoLayer

        function onStateChanged(state)
        {
            if (state == AkElement.ElementStateNull)
                btnStreaming.checked = AkElement.ElementStateNull
        }
    }

    Connections {
        target: virtualCameras

        function onVcamCliInstallStarted()
        {
            runCommandDialog.start()
            runCommandDialog.open()
        }

        function onVcamCliInstallLineReady(line)
        {
            runCommandDialog.writeLine(line)
        }

        function onVcamCliInstallFinished()
        {
            runCommandDialog.stop()
        }

        function onCreatingOutput(output) {
            updatingVirtualCamerasDialog.operation =
                qsTr("Creating <b>%1</b> virtual camera").arg(output)
            updatingVirtualCamerasDialog.open()
        }

        function onOutputCreated() {
            updatingVirtualCamerasDialog.close()
        }

        function onEditingOutput(output) {
            updatingVirtualCamerasDialog.operation =
                qsTr("Editing <b>%1</b> virtual camera").arg(output)
            updatingVirtualCamerasDialog.open()
        }

        function onOutputEdited() {
            updatingVirtualCamerasDialog.close()
        }

        function onRemovingOutput(output) {
            updatingVirtualCamerasDialog.operation =
                qsTr("Removing <b>%1</b> virtual camera").arg(output)
            updatingVirtualCamerasDialog.open()
        }

        function onOutputRemoved() {
            updatingVirtualCamerasDialog.close()
        }
    }

    Connections {
        target: recording

        function onPhotoReady()
        {
            if (pendingPhotoAction === "save") {
                if (pendingPhotoPath.length > 0) {
                    recording.savePhoto(pendingPhotoPath)
                    pendingPhotoPath = ""
                    photoPreviewSaveAnimation.start()
                    if (picturesGalleryLoader.item)
                        picturesGalleryLoader.item.reload()
                }
            } else if (pendingPhotoAction === "clipboard") {
                if (recording.copyToClipboard())
                    console.debug("Capture snapshot to Clipboard successful")
                else
                    console.debug("Capture snapshot to Clipboard failed")
            }

            pendingPhotoAction = ""
        }
    }

    Connections {
        target: streaming

        function onStreamingError(errorMsg)
        {
            wdgMainWidget.lazyItem(streamingFailedDialogLoader).showError(errorMsg)
        }

        function onStateChanged(state)
        {
            btnStreaming.checked = state == AkElement.ElementStatePlaying
        }
    }

    HoverHandler {
        id: hoverHandler
        acceptedDevices: PointerDevice.Mouse
    }

    footer: Label {
        height: mediaTools.adBannerHeight
        clip: true
    }

    VideoDisplay {
        id: videoDisplay
        objectName: "videoDisplay"
        visible: videoLayer.state == AkElement.ElementStatePlaying
        smooth: true
        measureFps: mediaTools.showFps
        anchors.fill: parent

        onFpsUpdated: (fps) => wdgMainWidget.renderingFPS = fps
    }
    Item {
        id: canvasFrame
        anchors.fill: videoDisplay

        readonly property real lineWidth: AkUnit.create(1 * AkTheme.controlScale, "dp").pixels
        readonly property var canvasCaps: AkVideoCaps.create(videoEffects.canvasCaps)
        readonly property real fitScale: canvasCaps.width > 0 && canvasCaps.height > 0?
                                             Math.min(width / canvasCaps.width,
                                                      height / canvasCaps.height):
                                             0
        readonly property real frameW: Math.round(canvasCaps.width * fitScale + lineWidth)
        readonly property real frameH: Math.round(canvasCaps.height * fitScale + lineWidth)
        readonly property real frameX: Math.round((width - frameW) / 2)
        readonly property real frameY: Math.round((height - frameH) / 2)

        readonly property color strokeColor: AkTheme.constShade(AkTheme.palette.active.windowText, 0, 0.5)
        readonly property color fillColor: AkTheme.constShade(AkTheme.palette.active.window, 0, 0.5)

        Shape {
            anchors.fill: parent
            layer.enabled: true
            layer.samples: 4

            ShapePath {
                strokeColor: canvasFrame.fillColor
                strokeWidth: canvasFrame.lineWidth
                fillColor: "transparent"
                startX: canvasFrame.frameX
                startY: canvasFrame.frameY

                PathLine { x: canvasFrame.frameX + canvasFrame.frameW; y: canvasFrame.frameY }
                PathLine { x: canvasFrame.frameX + canvasFrame.frameW; y: canvasFrame.frameY + canvasFrame.frameH }
                PathLine { x: canvasFrame.frameX; y: canvasFrame.frameY + canvasFrame.frameH }
                PathLine { x: canvasFrame.frameX; y: canvasFrame.frameY }
            }

            ShapePath {
                strokeColor: canvasFrame.strokeColor
                strokeWidth: canvasFrame.lineWidth
                strokeStyle: ShapePath.DashLine
                dashPattern: [4, 4]
                fillColor: "transparent"
                startX: canvasFrame.frameX
                startY: canvasFrame.frameY

                PathLine { x: canvasFrame.frameX + canvasFrame.frameW; y: canvasFrame.frameY }
                PathLine { x: canvasFrame.frameX + canvasFrame.frameW; y: canvasFrame.frameY + canvasFrame.frameH }
                PathLine { x: canvasFrame.frameX; y: canvasFrame.frameY + canvasFrame.frameH }
                PathLine { x: canvasFrame.frameX; y: canvasFrame.frameY }
            }
        }
    }
    Image {
        id: photoPreviewThumbnail
        source: pathToUrl(recording.lastPhotoPreview)
        sourceSize: Qt.size(width, height)
        cache: false
        smooth: true
        mipmap: true
        fillMode: Image.PreserveAspectFit
        x: k * AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
        y: k * (mainLayout.y
                + (mainLayout.height - photoPreview.height) / 2)
        width: k * (photoPreview.width - parent.width) + parent.width
        height: k * (photoPreview.height - parent.height) + parent.height
        visible: false

        property real k: 0
    }
    Image {
        id: videoPreviewThumbnail
        source: pathToUrl(recording.lastVideoPreview)
        sourceSize: Qt.size(width, height)
        cache: false
        smooth: true
        mipmap: true
        fillMode: Image.PreserveAspectFit
        x: k * (parent.width
                - videoPreview.width
                - AkUnit.create(16 * AkTheme.controlScale, "dp").pixels)
        y: k * (mainLayout.y
                + (mainLayout.height - videoPreview.height) / 2)
        width: k * (videoPreview.width - parent.width) + parent.width
        height: k * (videoPreview.height - parent.height) + parent.height
        visible: false

        property real k: 0
    }
    ColumnLayout {
        id: mainLayout
        anchors.fill: parent
        opacity: hoverHandler.hovered || !mediaTools.hideControlsOnPointerOut || Ak.platform() == "android"? 1: 0
        visible: opacity > 0

        readonly property real smallButton: AkUnit.create(48 * AkTheme.controlScale, "dp").pixels
        readonly property real bigButton: AkUnit.create(64 * AkTheme.controlScale, "dp").pixels
        readonly property real previewSize: AkUnit.create(48 * AkTheme.controlScale, "dp").pixels
        readonly property int animationTime: 200

        Behavior on opacity {
            NumberAnimation {
                duration: 250
                easing.type: Easing.InOutQuad
            }
        }

        RowLayout {
            id: topControls
            Layout.topMargin: AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
            Layout.leftMargin: AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
            Layout.rightMargin: AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
            Layout.fillWidth: true

            Button {
                id: leftControls
                icon.source: "image://icons/menu"
                text: qsTr("Main menu")
                display: AbstractButton.IconOnly
                implicitWidth: implicitHeight
                ToolTip.visible: hovered
                ToolTip.text: text
                Accessible.name: text
                Accessible.description: qsTr("Open main menu")

                onClicked: settings.popup()

                SettingsMenu {
                    id: settings
                    width: AkUnit.create(250 * AkTheme.controlScale, "dp").pixels

                    onOpenAudioSettings: mainPanel.openAudioSettings()
                    onOpenVideoSettings: mainPanel.openVideoSettings()
                    onOpenSettings: {
                        mediaTools.showAd(MediaTools.AdType_Interstitial);
                        settingsDialog.open();
                    }
                    onOpenDonationsDialog: Qt.openUrlExternally(mediaTools.projectDonationsUrl)
                    onOpenAboutDialog: wdgMainWidget.lazyItem(aboutDialogLoader).open()
                }
            }
            Item {
                Layout.fillWidth: true
            }
            RecordingNotice {
                visible: recording.state == AkElement.ElementStatePlaying
            }
            Item {
                Layout.fillWidth: true
            }
            DelayButton {
                id: btnStreaming
                icon.source: "image://icons/broadcast"
                text: checked? qsTr("Stop streaming"): qsTr("Start streaming")
                display: AbstractButton.IconOnly
                implicitWidth: visible? implicitHeight: 0
                ToolTip.visible: hovered && videoLayer.state == AkElement.ElementStatePlaying
                ToolTip.text: streaming.platforms.length < 1?
                                qsTr("You must add at least one streaming platform to the video outputs"):
                              streaming.unconfiguredPlatforms.length > 0?
                                qsTr("The following platforms are not configured:<br/><br/>%1").arg(streaming.unconfiguredPlatforms.join("<br/>")):
                                text
                Accessible.name: text
                Accessible.description: text
                enabled: videoLayer.state == AkElement.ElementStatePlaying
                         && streaming.platforms.length > 0
                visible: streaming.isStreamingSupported

                function reset() {
                    checked = false
                }

                Timer {
                    id: delayStreamingTimer
                    interval: 500
                    repeat: false

                    onTriggered: {
                        streamingStartStopDialog.stopStreaming = false
                        streamingStartStopDialog.open()
                    }
                }

                onActivated: delayStreamingTimer.start()
                onCheckedChanged: {
                    if (!checked && videoLayer.state == AkElement.ElementStatePlaying) {
                        streamingStartStopDialog.stopStreaming = true
                        streamingStartStopDialog.open()
                    }
                }
            }
            Button {
                id: rightControls
                icon.source: "image://icons/settings"
                text: qsTr("Capture options")
                display: AbstractButton.IconOnly
                implicitWidth: implicitHeight
                ToolTip.visible: enabled && hovered
                ToolTip.text: text
                Accessible.name: text
                Accessible.description: qsTr("Open capture options menu")
                enabled: videoLayer.state == AkElement.ElementStatePlaying

                onClicked: localSettings.popup()

                LocalSettingsMenu {
                    id: localSettings
                    width: AkUnit.create(250 * AkTheme.controlScale, "dp").pixels

                    onCopyToClipboard: {
                        mediaTools.showAd(MediaTools.AdType_Interstitial);
                        requestPhotoClipboard();
                    }
                    onOpenCaptureSettings: settingsDialog.openAtIndex(1)
                    onOpenRecordingSettings: settingsDialog.openAtIndex(2)
                }
            }
        }
        Item {
            Layout.fillHeight: true
        }
        Item {
            id: bottomControls
            height: AkUnit.create(64 * AkTheme.controlScale, "dp").pixels
            Layout.bottomMargin: AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
            Layout.leftMargin: AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
            Layout.rightMargin: AkUnit.create(16 * AkTheme.controlScale, "dp").pixels
            Layout.fillWidth: true

            AK.ImageButton {
                id: photoPreview
                text: qsTr("Open last photo")
                icon.source: pathToUrl(recording.lastPhotoPreview)
                width: mainLayout.previewSize
                height: mainLayout.previewSize
                fillMode: AkColorizedImage.PreserveAspectCrop
                cache: false
                visible: photoPreview.status == Image.Ready
                y: (parent.height - height) / 2
                ToolTip.visible: hovered
                ToolTip.text: text
                Accessible.name: text
                Accessible.description: qsTr("Open last photo taken")

                onClicked: {
                    if (photoPreview.status == Image.Ready) {
                        if (recording.latestPhotoUri.length > 1) {
                            wdgMainWidget.lazyItem(picturesGalleryLoader).openAtUrl(recording.latestPhotoUri)
                        } else {
                            let url = "" + photoPreview.icon.source

                            if (!url.startsWith(wdgMainWidget.filePrefix))
                                url = wdgMainWidget.filePrefix + url

                            wdgMainWidget.lazyItem(picturesGalleryLoader).openAtUrl(url)
                        }
                    }
                }
            }
            RoundButton {
                id: photoButton
                icon.source: "image://icons/photo"
                width: mainLayout.bigButton
                height: mainLayout.bigButton
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Take a photo")
                Accessible.name:
                    mainLayout.state == ""?
                        qsTr("Take a photo"):
                        qsTr("Image capture mode")
                Accessible.description:
                    mainLayout.state == ""?
                        qsTr("Make a capture and save it to an image file"):
                        qsTr("Put %1 in image capture mode").arg(mediaTools.applicationName)
                focus: true
                enabled: recording.state == AkElement.ElementStateNull
                         && (videoLayer.state == AkElement.ElementStatePlaying
                             || mainLayout.state == "Video")

                onClicked: {
                    if (mainLayout.state == "Video") {
                        mainLayout.state = ""
                    } else {
                        mediaTools.showAd(MediaTools.AdType_Interstitial);

                        if (!recording.useFlash
                            || !wdgMainWidget.hasActiveCameraSource) {
                            requestPhotoSave()

                            return
                        }

                        if (recording.photoTimeout == 0) {
                            if (recording.useFlash)
                                flash.shot()
                            else
                                requestPhotoSave()

                            return
                        }

                        if (updateProgress.running) {
                            updateProgress.stop()
                            pgbPhotoShot.value = 0
                        } else {
                            pgbPhotoShot.start = new Date().getTime()
                            updateProgress.start()
                        }
                    }
                }
            }
            RoundButton {
                id: videoButton
                icon.source: recording.state == AkElement.ElementStateNull?
                                 "image://icons/video":
                                 "image://icons/record-stop"
                width: mainLayout.smallButton
                height: mainLayout.smallButton
                x: parent.width - width
                y: (parent.height - height) / 2
                ToolTip.visible: hovered
                ToolTip.text: recording.state == AkElement.ElementStateNull?
                                  qsTr("Record video"):
                                  qsTr("Stop video recording")
                Accessible.name:
                    mainLayout.state == ""?
                        qsTr("Video capture mode"):
                    recording.state == AkElement.ElementStateNull?
                        qsTr("Record video"):
                        qsTr("Stop video recording")
                Accessible.description:
                    mainLayout.state == ""?
                        qsTr("Put %1 in video recording mode").arg(mediaTools.applicationName):
                    recording.state == AkElement.ElementStateNull?
                        qsTr("Start recording to a video file"):
                        qsTr("Stop current video recording")
                enabled: videoLayer.state == AkElement.ElementStatePlaying
                         || mainLayout.state == ""

                onClicked: {
                    if (mainLayout.state == "") {
                        mainLayout.state = "Video"
                    } else if (recording.state == AkElement.ElementStateNull) {
                        mediaTools.showAd(MediaTools.AdType_Interstitial);

                        if (recording.useVideoFlash
                            && flash.isHardwareFlash
                            && wdgMainWidget.hasActiveCameraSource) {
                            let ids = videoLayer.sourceIds()

                            for (let i = 0; i < ids.length; i++) {
                                let id = ids[i]

                                if (videoLayer.sourceType(id) == VideoLayer.InputCamera
                                    && videoLayer.isTorchSupported(id))
                                    videoLayer.setTorchMode(id, VideoLayer.Torch_On)
                            }
                        }

                        recording.state = AkElement.ElementStatePlaying
                    } else {
                        let ids = videoLayer.sourceIds()

                        for (let i = 0; i < ids.length; i++) {
                            let id = ids[i]

                            if (videoLayer.sourceType(id) == VideoLayer.InputCamera
                                && videoLayer.isTorchSupported(id))
                                videoLayer.setTorchMode(id, VideoLayer.Torch_Off)
                        }

                        recording.state = AkElement.ElementStateNull

                        if (moviesGalleryLoader.item)
                            moviesGalleryLoader.item.reload()

                        videoPreviewSaveAnimation.start()
                    }
                }
            }
            AK.ImageButton {
                id: videoPreview
                text: qsTr("Open last video")
                icon.source: pathToUrl(recording.lastVideoPreview)
                width: 0
                height: 0
                fillMode: AkColorizedImage.PreserveAspectCrop
                cache: false
                visible: false
                x: parent.width - width
                y: (parent.height - height) / 2
                ToolTip.visible: hovered
                ToolTip.text: text
                Accessible.name: text
                Accessible.description: qsTr("Open last recorded video")

                onClicked: {
                    if (videoPreview.status == Image.Ready) {
                        if (recording.latestVideoUri.length > 1) {
                            wdgMainWidget.lazyItem(moviesGalleryLoader).openAtUrl(recording.latestVideoUri)
                        } else {
                            let url = recording.lastVideo

                            if (!url.startsWith(wdgMainWidget.filePrefix))
                                url = wdgMainWidget.filePrefix + url

                            wdgMainWidget.lazyItem(moviesGalleryLoader).openAtUrl(url)
                        }
                    }
                }
            }
        }
        ProgressBar {
            id: pgbPhotoShot
            visible: updateProgress.running
            Layout.fillWidth: true

            property double start: 0

            onValueChanged: {
                if (value >= 1) {
                    updateProgress.stop()
                    value = 0

                    if (recording.useFlash)
                        flash.shot()
                    else
                        requestPhotoSave()
                }
            }
        }

        states: [
            State {
                name: "Video"

                PropertyChanges {
                    target: photoPreview
                    width: 0
                    height: 0
                    visible: false
                }
                PropertyChanges {
                    target: photoButton
                    width: mainLayout.smallButton
                    height: mainLayout.smallButton
                    x: 0
                }
                PropertyChanges {
                    target: videoButton
                    width: mainLayout.bigButton
                    height: mainLayout.bigButton
                    x: (parent.width - width) / 2
                }
                PropertyChanges {
                    target: videoPreview
                    width: mainLayout.previewSize
                    height: mainLayout.previewSize
                    visible: true
                }
                PropertyChanges {
                    target: localSettings
                    videoSettings: true
                }
                PropertyChanges {
                    target: captureSettingsDialog
                    videoSettings: true
                }
            }
        ]

        transitions: Transition {
            PropertyAnimation {
                target: photoPreview
                properties: "width,height,visible"
                duration: mainLayout.animationTime
            }
            PropertyAnimation {
                target: photoButton
                properties: "radius,x"
                duration: mainLayout.animationTime
            }
            PropertyAnimation {
                target: videoButton
                properties: "radius,x"
                duration: mainLayout.animationTime
            }
            PropertyAnimation {
                target: videoPreview
                properties: "width,height,visible"
                duration: mainLayout.animationTime
            }
        }
    }
    MainPanel {
        id: mainPanel
        implicitWidth: Math.min(Math.max(AkUnit.create(250 * AkTheme.controlScale, "dp").pixels,
                                         (1.5 * wdgMainWidget.width > wdgMainWidget.height? 0.25: 0.75) * wdgMainWidget.width),
                                wdgMainWidget.width)

        onOpenErrorDialog: (title, message) =>
            wdgMainWidget.lazyItem(videoOutputErrorLoader).openError(title, message)
        onOpenVideoEffectsDialog: function (sourceId) {
            mediaTools.showAd(MediaTools.AdType_Interstitial);
            let dialog = wdgMainWidget.lazyItem(videoEffectsDialogLoader)
            dialog.sourceId = sourceId
            dialog.open()
        }
        onOpenLocalStreamingAdvancedDialog:
            wdgMainWidget.lazyItem(localStreamingAdvancedLoader).open()
        onOpenWindowsVirtualCameraDialog:
            wdgMainWidget.lazyItem(windowsVirtualCameraLoader).open()
        onEnterEditLayoutMode:
            wdgMainWidget.lazyItem(layoutEditorDialogLoader).open()
    }
    Rectangle {
        id: flashRectangle
        color: "white"
        anchors.fill: parent
        visible: false
    }

    SequentialAnimation {
        id: photoPreviewSaveAnimation

        PropertyAnimation {
            target: photoPreviewThumbnail
            property: "k"
            to: 0
            duration: 0
        }
        PropertyAnimation {
            target: photoPreview
            property: "visible"
            to: false
            duration: 0
        }
        PropertyAnimation {
            target: photoPreviewThumbnail
            property: "visible"
            to: true
            duration: 0
        }
        PropertyAnimation {
            target: photoPreviewThumbnail
            property: "k"
            to: 1
            duration: 500
        }
        PropertyAnimation {
            target: photoPreviewThumbnail
            property: "visible"
            to: false
            duration: 0
        }
        PropertyAnimation {
            target: photoPreview
            property: "visible"
            to: true
            duration: 0
        }
    }
    SequentialAnimation {
        id: videoPreviewSaveAnimation

        PropertyAnimation {
            target: videoPreviewThumbnail
            property: "k"
            to: 0
            duration: 0
        }
        PropertyAnimation {
            target: videoPreview
            property: "visible"
            to: false
            duration: 0
        }
        PropertyAnimation {
            target: videoPreviewThumbnail
            property: "visible"
            to: true
            duration: 0
        }
        PropertyAnimation {
            target: videoPreviewThumbnail
            property: "k"
            to: 1
            duration: 500
        }
        PropertyAnimation {
            target: videoPreviewThumbnail
            property: "visible"
            to: false
            duration: 0
        }
        PropertyAnimation {
            target: videoPreview
            property: "visible"
            to: true
            duration: 0
        }
    }
    Timer {
        id: updateProgress
        interval: 100
        repeat: true

        onTriggered: {
            pgbPhotoShot.value = (new Date().getTime() - pgbPhotoShot.start)
                                 / (1000 * recording.photoTimeout)
        }
    }
    Flash {
        id: flash

        onShotStarted: {
            if (isHardwareFlash) {
                let ids = videoLayer.sourceIds()

                for (let i = 0; i < ids.length; i++) {
                    let id = ids[i]

                    if (videoLayer.sourceType(id) == VideoLayer.InputCamera
                        && videoLayer.isTorchSupported(id))
                        videoLayer.setTorchMode(id, VideoLayer.Torch_On)
                }
            } else if (Ak.platform() == "android") {
                flashRectangle.visible = true
            }
        }
        onTriggered: requestPhotoSave()
        onShotFinished: {
            if (isHardwareFlash) {
                let ids = videoLayer.sourceIds()

                for (let i = 0; i < ids.length; i++) {
                    let id = ids[i]

                    if (videoLayer.sourceType(id) == VideoLayer.InputCamera
                        && videoLayer.isTorchSupported(id))
                        videoLayer.setTorchMode(id, VideoLayer.Torch_Off)
                }
            } else if (Ak.platform() == "android") {
                flashRectangle.visible = false
            }
        }
    }
    RunCommandDialog {
        id: runCommandDialog
        title: qsTr("Installing virtual camera")
        message: qsTr("Running commands")
        anchors.centerIn: Overlay.overlay
    }
    Loader {
        id: picturesGalleryLoader
        anchors.fill: parent
        active: false

        sourceComponent: Item {
            function openAtUrl(url)
            {
                picturesGallery.openAtUrl(url)
            }

            function reload()
            {
                picturesGallery.model.reload()
            }

            AK.MediaGalleryDialog {
                id: picturesGallery
                width: parent.width
                height: parent.height
                directory: recording.imagesDirectory

                onOpenMedia: (url) => { picturesGalleryViewer.openAtUrl(url) }
            }
            AK.MediaViewerDialog {
                id: picturesGalleryViewer
                width: parent.width
                height: parent.height
                model: picturesGallery.model
            }
        }
    }
    Loader {
        id: moviesGalleryLoader
        anchors.fill: parent
        active: false

        sourceComponent: Item {
            function openAtUrl(url)
            {
                moviesGallery.openAtUrl(url)
            }

            function reload()
            {
                moviesGallery.model.reload()
            }

            AK.MediaGalleryDialog {
                id: moviesGallery
                width: parent.width
                height: parent.height
                directory: recording.videoDirectory

                onOpenMedia: (url) => { moviesGalleryViewer.openAtUrl(url) }
            }
            AK.MediaViewerDialog {
                id: moviesGalleryViewer
                width: parent.width
                height: parent.height
                model: moviesGallery.model
            }
        }
    }
    FirstRunFallbackDialog {
        id: firstRunFallbackDialog
        anchors.centerIn: Overlay.overlay
        visible: mediaTools.firstRun && videoLayer.cameras.length < 1
    }
    CaptureSettingsDialog {
        id: captureSettingsDialog
        anchors.centerIn: Overlay.overlay
    }
    StreamingStartStopDialog {
        id: streamingStartStopDialog
        anchors.centerIn: Overlay.overlay

        onRejected: btnStreaming.checked = !btnStreaming.checked
    }
    Loader {
        id: layoutEditorDialogLoader
        anchors.fill: parent
        active: false

        sourceComponent: LayoutEditorDialog {
            id: layoutEditorDialog
            width: parent.width
            height: parent.height
        }
    }
    Loader {
        id: videoEffectsDialogLoader
        anchors.fill: parent
        active: false

        sourceComponent: VideoEffectsDialog {
            id: videoEffectsDialog
            width: parent.width
            height: parent.height

            onOpenSourceOptions: function (sourceId) {
                mainPanel.openSourceOptions(sourceId)
            }
        }
    }
    SettingsDialog {
        id: settingsDialog
        width: parent.width
        height: parent.height
    }
    Loader {
        id: videoOutputErrorLoader
        active: false

        sourceComponent: VideoOutputError {
            id: videoOutputError
            anchors.centerIn: Overlay.overlay
        }
    }
    Loader {
        id: streamingFailedDialogLoader
        active: false

        sourceComponent: StreamingFailedDialog {
            id: streamingFailedDialog
            anchors.centerIn: Overlay.overlay
        }
    }
    Loader {
        id: localStreamingAdvancedLoader
        anchors.fill: parent
        active: false

        sourceComponent: LocalStreamingAdvanced {
            id: localStreamingAdvanced
            width: parent.width
            height: parent.height
        }
    }
    Loader {
        id: windowsVirtualCameraLoader
        anchors.fill: parent
        active: false

        sourceComponent: WindowsVirtualCamera {
            id: windowsVirtualCamera
            width: parent.width
            height: parent.height
        }
    }
    UpdatingVirtualCamerasDialog {
        id: updatingVirtualCamerasDialog
        anchors.centerIn: Overlay.overlay
    }
    UpdatesDialog {
        id: updatesDialog
        anchors.centerIn: Overlay.overlay
    }
    Loader {
        id: aboutDialogLoader
        active: false

        sourceComponent: AboutDialog {
            id: aboutDialog
            anchors.centerIn: Overlay.overlay
        }
    }
}
