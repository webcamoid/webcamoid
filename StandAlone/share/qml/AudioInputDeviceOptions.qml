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
import Ak
import AkControls as AK

Dialog {
    id: deviceOptions
    title: qsTr("Audio Input Settings")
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

    property real physicalWidth: wdgMainWidget.contentItem.width / Screen.pixelDensity
    property real physicalHeight: wdgMainWidget.contentItem.height / Screen.pixelDensity

    function bound(min, value, max)
    {
        return Math.max(min, Math.min(value, max))
    }

    onVisibleChanged: {
        if (!visible)
            return

        var audioCaps = AkAudioCaps.create()
        var supportedFormats = audioInputs.supportedFormatsVariant
        cbxSampleFormats.model.clear()

        for (let i in supportedFormats) {
            let format = supportedFormats[i]
            let description = audioCaps.sampleFormatToString(format)
            cbxSampleFormats.model.append({format: format,
                                           description: description})
        }

        var supportedChannelLayouts =
                audioInputs.supportedChannelLayoutsVariant
        cbxChannelLayouts.model.clear()

        for (let i in supportedChannelLayouts) {
            let layout = supportedChannelLayouts[i]
            let description = audioCaps.channelLayoutToString(layout)
            cbxChannelLayouts.model.append({layout: layout,
                                            description: description})
        }

        var supportedSampleRates = audioInputs.supportedSampleRates
        cbxSampleRates.model.clear()

        for (let i in supportedSampleRates) {
            let sampleRate = supportedSampleRates[i]
            cbxSampleRates.model.append({sampleRate: sampleRate,
                                         description: sampleRate})
        }

        let caps = AkAudioCaps.create(audioInputs.preferredFormat)

        cbxSampleFormats.currentIndex =
                bound(0,
                      supportedFormats.indexOf(caps.format),
                      cbxSampleFormats.model.count - 1)
        cbxChannelLayouts.currentIndex =
                bound(0,
                      supportedChannelLayouts.indexOf(caps.layout),
                      cbxChannelLayouts.model.count - 1)
        cbxSampleRates.currentIndex =
                bound(0,
                      supportedSampleRates.indexOf(caps.rate),
                      cbxSampleRates.model.count - 1)

        sldLatency.value = audioInputs.latency

        cbxSampleFormats.forceActiveFocus()
    }

    ScrollView {
        id: view
        anchors.fill: parent
        contentHeight: deviceControls.height
        clip: true

        GridLayout {
            id: deviceControls
            columns: 2
            width: view.width

            AK.LabeledComboBox {
                id: cbxSampleFormats
                /*: A sample represents the strength of the wave at a certain
                    time.
                    A sample can be expressed as the number of bits defining it
                    (more bits better sound), the type of data representing it
                    (signed integer, unsigned integer, floating point), and the
                    endianness of the data (big endian, little endian).
                    The sample format is the representation of that information.
                    For example, 's16le' means that each sample format is
                    represented by a 16 bits signed integer arranged as little
                    endian.
                 */
                label: qsTr("Sample Format")
                model: ListModel { }
                textRole: "description"
                Accessible.description: label
                Layout.columnSpan: 2
                Layout.fillWidth: true

                function reset()
                {
                    let caps = AkAudioCaps.create(audioInputs.preferredFormat)
                    currentIndex =
                            bound(0,
                                  audioInputs.supportedFormats.indexOf(caps.format),
                                  model.count - 1)
                }
            }
            AK.LabeledComboBox {
                id: cbxChannelLayouts
                label: qsTr("Channels")
                model: ListModel { }
                textRole: "description"
                Accessible.description: label
                Layout.columnSpan: 2
                Layout.fillWidth: true

                function reset()
                {
                    let caps = AkAudioCaps.create(audioInputs.preferredFormat)
                    currentIndex =
                            bound(0,
                                  audioInputs.supportedChannelLayouts.indexOf(caps.layout),
                                  model.count - 1)
                }
            }
            AK.LabeledComboBox {
                id: cbxSampleRates
                //: Number of audio samples per channel to be played per second.
                label: qsTr("Sample Rate")
                model: ListModel { }
                textRole: "description"
                Accessible.description: label
                Layout.columnSpan: 2
                Layout.fillWidth: true

                function reset()
                {
                    let caps = AkAudioCaps.create(audioInputs.preferredFormat)
                    currentIndex =
                            bound(0,
                                  audioInputs.supportedSampleRates.indexOf(caps.rate),
                                  model.count - 1)
                }
            }
            Label {
                id: txtLatency
                /*: The latency is the amount of accumulated audio ready to
                    play, measured in time.
                    Higher latency == smoother audio playback, but more
                    desynchronization with the video.
                    Lowerer latency == audio synchronization near to the video,
                    but glitchy audio playback.

                    https://en.wikipedia.org/wiki/Latency_(audio)
                 */
                text: qsTr("Latency (ms)")
                font.bold: true
                Layout.columnSpan: 2
                Layout.fillWidth: true
            }
            Slider {
                id: sldLatency
                stepSize: 1
                from: 1
                to: 2048
                Accessible.name: txtLatency.text
                Layout.fillWidth: true

                function reset()
                {
                    value = 25
                }

                onValueChanged: spbLatency.value = value
            }
            SpinBox {
                id: spbLatency
                value: sldLatency.value
                from: sldLatency.from
                to: sldLatency.to
                stepSize: sldLatency.stepSize
                editable: true
                Accessible.name: txtLatency.text

                onValueModified: sldLatency.value = value
            }
        }
    }

    onAccepted: {
        let audioCaps = AkAudioCaps.create()

        if (cbxSampleFormats.model.count > 0
            && cbxChannelLayouts.model.count > 0
            && cbxSampleRates.model.count > 0) {
            let sampleFormatsCI =
                bound(0,
                      cbxSampleFormats.currentIndex,
                      cbxSampleFormats.model.count - 1)
            let channelLayoutsCI =
                bound(0,
                      cbxChannelLayouts.currentIndex,
                      cbxChannelLayouts.model.count - 1)
            let sampleRatesCI =
                bound(0,
                      cbxSampleRates.currentIndex,
                      cbxSampleRates.model.count - 1)
            audioCaps =
                    AkAudioCaps.create(cbxSampleFormats.model.get(sampleFormatsCI).format,
                                       cbxChannelLayouts.model.get(channelLayoutsCI).layout,
                                       false,
                                       cbxSampleRates.model.get(sampleRatesCI).sampleRate)
        }

        let state = audioInputs.inputState
        audioInputs.inputState = AkElement.ElementStateNull
        audioInputs.deviceCaps = audioCaps
        audioInputs.latency = sldLatency.value
        audioInputs.inputState = state
    }
    onReset: {
        cbxSampleFormats.reset()
        cbxChannelLayouts.reset()
        cbxSampleRates.reset()
        sldLatency.reset()
    }
}
