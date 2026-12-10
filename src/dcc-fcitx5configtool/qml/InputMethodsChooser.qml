// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.15
import QtQuick.Controls 2.0
import QtQuick.Window
import QtQuick.Layouts 1.15

import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import org.deepin.dcc.fcitx5configtool 1.0

Loader {
    id: loader
    active: false
    required property var viewModel
    signal selected(int index)

    sourceComponent: ResizableDialogWindow {
        id: imDialog
        width: 520
        height: 550
        minimumWidth: 420
        minimumHeight: 400
        icon: "preferences-system"
        modality: Qt.WindowModal
        
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 10
            
            Label {
                Layout.alignment: Qt.AlignHCenter
                font.bold: true
                text: qsTr("Add input method")
            }

            D.SearchEdit {
                id: searchEdit
                Layout.fillWidth: true
                placeholder: qsTr("Search")
                onTextChanged: {
                    if (viewModel)
                        viewModel.filterText = text
                }
                onEditingFinished: {
                    if (viewModel)
                        viewModel.filterText = text
                }
            }

            ListView {
                id: itemsView
                property string checkedIM
                property int checkedIndex: -1
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: loader.viewModel
                spacing: 10
                ButtonGroup {
                    id: langGroup
                }

                section.property: "language"
                section.criteria: ViewSection.FullString
                section.delegate: Rectangle {
                    width: ListView.view.width
                    height: childrenRect.height + 10
                    color: D.DTK.palette.window

                    required property string section

                    Label {
                        text: parent.section
                        font.bold: true
                        x: 10
                        y: 5
                    }
                }

                delegate: Rectangle {
                    required property int index
                    required property string name
                    width: itemsView.width
                    height: checkDelegate.height
                    color: D.DTK.palette.base
                    radius: DS.Style.control.radius

                    D.CheckDelegate {
                        id: checkDelegate
                        width: parent.width
                        text: parent.name
                        hoverEnabled: true
                        ButtonGroup.group: langGroup
                        
                        onCheckedChanged: {
                            if (checked) {
                                itemsView.checkedIM = parent.name
                                itemsView.checkedIndex = parent.index
                            }
                        }
                    }
                }
                ScrollBar.vertical: ScrollBar {}
                boundsBehavior: Flickable.StopAtBounds
            }

            D.Button {
                text: qsTr("Find more in App Store")
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                Layout.rightMargin: 10
                background: null
                textColor: D.Palette {
                    normal: D.DTK.makeColor(D.Color.Highlight)
                }
                font.pixelSize: D.DTK.fontManager.t8.pixelSize
                onClicked: {
                    console.log("Find more in App Store button clicked")
                    dccData.openDeepinAppStore()
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 10
                
                D.Button {
                    Layout.bottomMargin: 10
                    text: qsTr("Cancel")
                    onClicked: {
                        imDialog.close()
                    }
                }
                D.Button {
                    Layout.bottomMargin: 10
                    text: qsTr("Add")
                    enabled: itemsView.checkedIM.length > 0
                    onClicked: {
                        console.log("add im: ", itemsView.checkedIM,
                                    itemsView.checkedIndex)
                        selected(itemsView.checkedIndex)
                        imDialog.close()
                    }
                }
            }
        }
        onClosing: {
            loader.active = false
            if (viewModel)
                viewModel.filterText = ""
        }
    }

    onLoaded: {
        item.show()
    }
}
