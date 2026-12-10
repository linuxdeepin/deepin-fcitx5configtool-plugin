// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.3
import QtQuick.Window 2.15
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import org.deepin.dcc 1.0

DccObject {
    id: root
    property var globalAddons: []
    property bool loading: true

    function openAddonConfig(configPath, title) {
        // Load on demand. A static GenericConfigPage reference makes its
        // optional picker modules a dependency of the entire DCC plugin and
        // prevents the input-method page from loading if they are unavailable.
        var component = Qt.createComponent(Qt.resolvedUrl("GenericConfigPage.qml"))
        function createDialog() {
            if (component.status !== Component.Ready) {
                console.warn("Add-on config editor unavailable:", component.errorString())
                return
            }
            var dialog = component.createObject(null, {
                configPath: configPath,
                configTitle: title
            })
            if (!dialog) {
                console.warn("Failed to create add-on config editor:", component.errorString())
                return
            }
            dialog.show()
        }
        if (component.status === Component.Loading) {
            component.statusChanged.connect(function() {
                if (component.status === Component.Ready)
                    createDialog()
                else if (component.status === Component.Error)
                    console.warn("Failed to load add-on config editor:", component.errorString())
            })
        } else if (component.status === Component.Ready) {
            createDialog()
        } else {
            console.warn("Failed to load add-on config editor:", component.errorString())
        }
    }

    Connections {
        target: dccData
        function onRequestOpenConfigPage(configPath, title) {
            if (configPath.indexOf("fcitx://config/addon/") === 0)
                root.openAddonConfig(configPath, title)
        }
    }

    Component.onCompleted: {
        dccData.fcitx5AddonsProxy.onRequestAddonsFinished.connect(() => {
                                                                      globalAddons = dccData.fcitx5AddonsProxy.globalAddons()
                                                                  })
        globalAddons = dccData.fcitx5AddonsProxy.globalAddons()
        loading = false
    }

    DccRepeater {
            model: globalAddons
            delegate: DccObject {
                property bool expanded: true
                parentName: "AddonsPage"
                backgroundType: DccObject.Normal | DccObject.Hover
                weight: 120 + index
                pageType: DccObject.Item
                property bool isHovered: false
                onParentItemChanged: {
                    if (parentItem) {
                        parentItem.topPadding = 8
                        parentItem.bottomPadding = 8
                        parentItem.leftPadding = 4
                        parentItem.rightPadding = 4
                    }
                }
                page: RowLayout {
                    width: parent && parent.parentItem ? parent.parentItem.width
                                                        : (parent ? parent.width : 0)
                    spacing: 0
                    CheckBox {
                        Layout.alignment: Qt.AlignLeft
                        checked: modelData.enabled
                        onClicked: {
                            dccData.fcitx5AddonsProxy.setEnableAddon(
                                        modelData.uniqueName, checked)
                        }
                    }
                    ColumnLayout {
                        Layout.alignment: Qt.AlignLeft
                        spacing: 1
                        DccLabel {
                            Layout.fillHeight: false
                            font: D.DTK.fontManager.t6
                            text: modelData.name
                        }
                        DccLabel {
                            Layout.fillHeight: false
                            font: D.DTK.fontManager.t8
                            text: modelData.comment
                            opacity: 0.5
                            visible: modelData.comment !== ""
                        }
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    Item {
                        Layout.alignment: Qt.AlignRight
                        implicitWidth: imManageButton.implicitWidth
                        implicitHeight: imManageButton.implicitHeight
                        D.ToolButton {
                            id: imManageButton
                            anchors.fill: parent
                            icon.name: "dcc_input_method_settings"
                            visible: modelData.configurable && isHovered
                            enabled: modelData.enabled
                            onClicked: {
                                dccData.showAddonSettingsDialog(modelData.uniqueName, modelData.name)
                            }
                        }
                    }
                    // Track hover without placing a MouseArea over the settings
                    // ToolButton; an overlay can prevent its click from reaching it.
                    HoverHandler {
                        onHoveredChanged: isHovered = hovered
                    }
                }
            }
        }
}
