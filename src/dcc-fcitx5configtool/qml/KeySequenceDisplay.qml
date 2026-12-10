
// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.11
import QtQuick.Controls
import QtQuick.Layouts 1.11
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import org.deepin.dtk.private 1.0 as P

Control {
    id: control
    property string text
    property string placeholderText
    property alias keys: listener.keys
    property bool recording: false
    signal sequenceAccepted(var sequence)
    property bool allowModifierLess: true
    property bool allowModifierOnly: true
    property D.Palette backgroundColor: DS.Style.keySequenceEdit.background
    property D.Palette placeholderTextColor: DS.Style.keySequenceEdit.placeholderText

    background: Rectangle {
        implicitWidth: DS.Style.keySequenceEdit.width
        implicitHeight: DS.Style.keySequenceEdit.height
        radius: DS.Style.control.radius
        color: control.D.ColorSelector.backgroundColor
    }

    contentItem: RowLayout {
        Label {
            Layout.leftMargin: DS.Style.keySequenceEdit.margin
            text: control.text
            horizontalAlignment: Qt.AlignLeft
            verticalAlignment: Qt.AlignVCenter
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
        }

        Component {
            id: inputComponent
            Label {
                text: control.placeholderText
                color: control.D.ColorSelector.placeholderTextColor
                font: D.DTK.fontManager.t7
                horizontalAlignment: Qt.AlignRight
                verticalAlignment: Qt.AlignVCenter
            }
        }

        Component {
            id: keyComponent
            RowLayout {
                spacing: DS.Style.keySequenceEdit.margin
                Repeater {
                    model: control.keys
                    P.KeySequenceLabel {
                        Layout.alignment: Qt.AlignRight
                        // fcitx stores the Win key as "Super"; Qt/DTK calls it
                        // "Meta". Show the user-facing "Super" label.
                        text: modelData === "Meta" ? "Super" : modelData
                    }
                }
            }
        }

        Loader {
            Layout.rightMargin: DS.Style.keySequenceEdit.margin
            Layout.alignment: Qt.AlignVCenter
            sourceComponent: (control.keys.length !== 0) ? keyComponent : inputComponent

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    listener.clearKeys()
                    control.text = ""
                    control.recording = true
                    control.forceActiveFocus()
                }
            }
        }
    }
    onActiveFocusChanged: {
        if (!activeFocus && recording) {
            sequenceAccepted((keys || []).slice())
            recording = false
        }
    }

    Keys.onPressed: function(event) {
        if (!event.isAutoRepeat)
            control.recording = true
    }
    Keys.onReleased: function (event) {
        if (event.isAutoRepeat)
            return

        var sequence = control.keys || []
        var modifiers = ["Ctrl", "Control", "Shift", "Alt", "Meta", "Super"]
        var containsModifier = false
        var modifierOnly = sequence.length > 0
        for (var i = 0; i < sequence.length; ++i) {
            var isModifier = modifiers.indexOf(String(sequence[i])) >= 0
            containsModifier = containsModifier || isModifier
            modifierOnly = modifierOnly && isModifier
        }

        if (modifierOnly && !control.allowModifierOnly) {
            listener.clearKeys()
            control.text = qsTr("Modifier-only shortcuts are not allowed")
            control.recording = false
            return
        }
        if (sequence.length > 0 && !containsModifier && !control.allowModifierLess) {
            listener.clearKeys()
            control.text = qsTr("Shortcuts without modifiers are not allowed")
            control.recording = false
            return
        }
        if (control.recording) {
            control.sequenceAccepted(sequence.slice())
            control.recording = false
        }
        if (!(event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier
                                 | Qt.AltModifier | Qt.MetaModifier))) {
            control.text = ""
            control.focus = false
        }
    }

    D.KeySequenceListener {
        id: listener
        target: control
    }
}
