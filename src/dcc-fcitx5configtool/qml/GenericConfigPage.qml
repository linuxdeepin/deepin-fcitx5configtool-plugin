// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15
import QtQuick.Dialogs 6.4

import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS

Window {
    id: root
    property string configPath: ""
    property string configTitle: ""
    property var configProxy: null
    property bool embeddedMode: false
    property string embeddedType: ""
    property var embeddedValue: ({})
    signal embeddedAccepted(var value)

    readonly property var draftValues: ({})
    readonly property var originalValues: ({})
    readonly property var optionMap: ({})
    readonly property var dirtyPaths: ({})
    property var configTypes: []
    property bool loading: true
    property bool hasChanges: false
    property string activeField: ""
    property var activeValueCallback: null
    property var saveFinishedHandler: null
    property var watchedConfigProxy: null
    signal draftValueChanged(string path, var value)
    property int draftRevision: 0

    maximumWidth: Screen.desktopAvailableWidth
    maximumHeight: Screen.desktopAvailableHeight
    minimumWidth: 560
    minimumHeight: 480
    width: 620
    height: 700
    title: configTitle

    D.DWindow.enabled: true
    D.DWindow.enableSystemResize: true
    D.DWindow.motifFunctions: D.WindowManagerHelper.FUNC_ALL
    D.DWindow.wmWindowTypes: D.WindowManagerHelper.DialogType
    D.DWindow.enableBlurWindow: true
    flags: Qt.Dialog | Qt.WindowCloseButtonHint | Qt.WindowMinMaxButtonsHint
    D.ColorSelector.family: D.Palette.CrystalColor
    color: active ? D.DTK.palette.window : D.DTK.inactivePalette.window

    function readNestedValue(object, path) {
        var value = object
        var segments = path.split("/")
        for (var i = 0; i < segments.length; ++i) {
            if (!value || typeof value !== "object" || value[segments[i]] === undefined)
                return undefined
            value = value[segments[i]]
        }
        return value
    }

    function isFcitxColor(value) {
        // fcitx::Color uses #rrggbbaa; reject values the old color button
        // could never produce instead of committing malformed color strings.
        return /^#[0-9A-Fa-f]{8}$/.test(String(value || ""))
    }

    function fcitxColorToQt(value) {
        if (!isFcitxColor(value))
            return "#FF000000"
        var color = String(value)
        // fcitx stores #RRGGBBAA; Qt color strings use #AARRGGBB.
        return "#" + color.substring(7, 9) + color.substring(1, 7)
    }

    function writeNestedValue(object, path, value) {
        var segments = path.split("/")
        var target = object
        for (var i = 0; i < segments.length - 1; ++i) {
            if (!target[segments[i]] || typeof target[segments[i]] !== "object")
                target[segments[i]] = ({})
            target = target[segments[i]]
        }
        target[segments[segments.length - 1]] = value
    }

    function watchConfigProxy() {
        if (!configProxy || watchedConfigProxy === configProxy)
            return
        watchedConfigProxy = configProxy
        configProxy.requestConfigFinished.connect(function() {
            root.loadConfig()
        })
    }

    function loadConfig() {
        if (!configProxy)
            return
        if (embeddedMode) {
            configTypes = [{name: embeddedType}]
            var embeddedOptions = configProxy.configOptions(embeddedType, true)
            var embeddedValues = {}
            var embeddedOptionMap = {}
            for (var e = 0; e < embeddedOptions.length; ++e) {
                var embeddedPath = embeddedOptions[e].name
                var embeddedCurrent = readNestedValue(embeddedValue, embeddedPath)
                embeddedValues[embeddedType + "/" + embeddedPath] =
                    embeddedCurrent !== undefined ? embeddedCurrent : embeddedOptions[e].defaultValue
                embeddedOptionMap[embeddedType + "/" + embeddedPath] = embeddedOptions[e]
            }
            Object.keys(draftValues).forEach(function(k) { delete draftValues[k] })
            Object.keys(originalValues).forEach(function(k) { delete originalValues[k] })
            Object.keys(optionMap).forEach(function(k) { delete optionMap[k] })
            Object.keys(dirtyPaths).forEach(function(k) { delete dirtyPaths[k] })
            Object.keys(embeddedValues).forEach(function(k) {
                draftValues[k] = embeddedValues[k]
                originalValues[k] = JSON.stringify(embeddedValues[k])
            })
            Object.keys(embeddedOptionMap).forEach(function(k) { optionMap[k] = embeddedOptionMap[k] })
            hasChanges = false
            loading = false
            optionsRepeater.model = configTypes
            return
        }
        configTypes = configProxy.configTypes()
        var dvals = {}
        var omap = {}
        for (var i = 0; i < configTypes.length; i++) {
            var groupName = configTypes[i].name
            var opts = configProxy.configOptions(groupName)
            for (var j = 0; j < opts.length; j++) {
                var fullPath = groupName + "/" + opts[j].name
                dvals[fullPath] = opts[j].value
                omap[fullPath] = opts[j]
            }
        }
        Object.keys(draftValues).forEach(function(k) { delete draftValues[k] })
        Object.keys(originalValues).forEach(function(k) { delete originalValues[k] })
        Object.keys(optionMap).forEach(function(k) { delete optionMap[k] })
        Object.keys(dirtyPaths).forEach(function(k) { delete dirtyPaths[k] })
        Object.keys(dvals).forEach(function(k) {
            draftValues[k] = dvals[k]
            // Snapshot the UI representation for edit detection. The proxy keeps
            // the untouched D-Bus tree and its original QVariant types separately.
            originalValues[k] = JSON.stringify(dvals[k])
        })
        Object.keys(omap).forEach(function(k) { optionMap[k] = omap[k] })
        hasChanges = false
        loading = false
        optionsRepeater.model = configTypes
    }

    function commitEditorValue(path, value, callback) {
        if (callback)
            callback(value)
        else
            setDraftValue(path, value)
    }

    function setDraftValue(path, value) {
        draftValues[path] = value
        ++draftRevision
        draftValueChanged(path, value)
        if (JSON.stringify(value) === originalValues[path])
            delete dirtyPaths[path]
        else
            dirtyPaths[path] = true
        hasChanges = Object.keys(dirtyPaths).length > 0
    }

    function commitPickerValue(value) {
        if (activeValueCallback) {
            var callback = activeValueCallback
            activeValueCallback = null
            callback(value)
        } else if (activeField.length > 0) {
            setDraftValue(activeField, value)
        }
    }

    function commitDraft() {
        if (!configProxy)
            return
        const changedPaths = Object.keys(dirtyPaths)
        if (embeddedMode) {
            var result = JSON.parse(JSON.stringify(embeddedValue || ({})))
            for (var e = 0; e < changedPaths.length; ++e) {
                var embeddedPath = changedPaths[e].substring(embeddedType.length + 1)
                writeNestedValue(result, embeddedPath, draftValues[changedPaths[e]])
            }
            embeddedAccepted(result)
            root.hide()
            root.destroy()
            return
        }
        if (changedPaths.length === 0)
            return

        // Only merge fields explicitly edited by the user. The proxy's backing
        // config tree remains the original D-Bus value for all untouched paths.
        for (var i = 0; i < changedPaths.length; i++) {
            const path = changedPaths[i]
            const option = optionMap[path]
            if (option)
                configProxy.setConfigOptionValue(path, draftValues[path], option.rawType || option.type)
        }

        if (saveFinishedHandler)
            configProxy.saveFinished.disconnect(saveFinishedHandler)
        saveFinishedHandler = function(success) {
            configProxy.saveFinished.disconnect(saveFinishedHandler)
            saveFinishedHandler = null
            commitDialog.close()
            if (success) {
                hasChanges = false
                root.hide()
                root.destroy()
            } else {
                errorDialog.show()
            }
        }
        commitDialog.show()
        configProxy.saveFinished.connect(saveFinishedHandler)
        configProxy.save()
    }

    function restoreDefaults() {
        if (!configProxy)
            return
        for (var i = 0; i < configTypes.length; i++) {
            var typeName = configTypes[i].name
            var defaults = configProxy.configDefaultOptions(typeName)
            for (var j = 0; j < defaults.length; j++) {
                var fullPath = typeName + "/" + defaults[j].name
                setDraftValue(fullPath, defaults[j].value)
            }
        }
    }

    function isSupportedOptionType(type, isConfigOption) {
        if (isConfigOption)
            return true
        return type === "Integer" || type === "String" || type === "Font"
                || type === "Color" || type === "Boolean" || type === "Key"
                || type === "List|Key" || type === "Enum" || type === "External"
                || type === "LaunchSubConfig" || String(type).startsWith("List|")
    }

    function isEditableListSubType(subType, optionData) {
        return subType === "String" || subType === "Integer" || subType === "Boolean"
                || subType === "Enum" || subType === "Font"
                || subType === "Color" || !!optionData.subOptionIsConfig
    }

    function summarizeListEntry(value, optionData) {
        var subType = String(optionData.subOptionEditorType || optionData.subOptionType || "String")
        if (optionData.subOptionIsConfig) {
            var displayOption = optionData.listDisplayOption || ""
            if (!displayOption || !value || value[displayOption] === undefined)
                return ""
            var nestedOptions = configProxy.configOptions(optionData.subOptionEditorType, true)
            for (var i = 0; i < nestedOptions.length; ++i) {
                if (nestedOptions[i].name === displayOption)
                    return summarizeListEntry(value[displayOption], nestedOptions[i])
            }
            return ""
        }
        if (subType === "Boolean")
            return value === true || String(value) === "True" ? qsTr("Yes") : qsTr("No")
        if (subType === "Enum") {
            var enumValues = optionData.properties || []
            var enumLabels = optionData.propertiesI18n || enumValues
            var enumIndex = enumValues.indexOf(String(value))
            return enumIndex >= 0 && enumIndex < enumLabels.length ? String(enumLabels[enumIndex]) : ""
        }
        if (subType === "Key") {
            if (!value || !value.length)
                return ""
            return value.join("+")
        }
        if (subType !== "String" && subType !== "Integer" && subType !== "Font"
                && subType !== "Color")
            return ""
        return value === undefined || value === null ? "" : String(value)
    }

    function editorComponentForType(optType, rawType, externalUri, launchSubConfig, isConfigOption) {
        if (isConfigOption)
            return nestedConfigComp
        if (optType === "Boolean")
            return boolComp
        if (optType === "Integer")
            return intComp
        if (optType === "Enum")
            return enumComp
        if (optType === "Key")
            return keyComp
        if (optType === "List|Key")
            return keyListComp
        if (optType === "List" || optType.startsWith("List|"))
            return listStrComp
        if (optType === "Font")
            return fontComp
        if (optType === "Color")
            return colorComp
        if (optType === "External")
            return externalComp
        if (optType === "LaunchSubConfig")
            return subConfigComp
        if (optType === "String")
            return stringComp
        return unknownComp
    }

    onVisibleChanged: {
        if (visible && !configProxy && configPath !== "") {
            configProxy = dccData.createConfigProxy(configPath)
            watchConfigProxy()
            loadConfig()
        }
    }

    onClosing: function(close) {
        close.accepted = false
        root.hide()
        root.destroy()
    }

    Item {
        id: content
        anchors.fill: parent

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Loader {
                z: D.DTK.TopOrder
                Layout.fillWidth: true
                sourceComponent: D.DialogTitleBar {
                    enableInWindowBlendBlur: true
                    icon.name: "dcc_input_method"
                    title: root.configTitle
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                clip: true

                ColumnLayout {
                    id: scrollContent
                    width: parent ? parent.width : 0
                    spacing: 10

                    BusyIndicator {
                        Layout.alignment: Qt.AlignCenter
                        Layout.topMargin: 40
                        running: root.loading
                        visible: root.loading
                    }

                    Repeater {
                        id: optionsRepeater
                        model: []

                        delegate: ColumnLayout {
                            id: configGroupDelegate
                            property string configGroupName: modelData.name
                            Layout.fillWidth: true
                            spacing: 5
                            // configTypes() returns group descriptors ({name}),
                            // not option descriptors ({type}); filtering a group
                            // by modelData.type hides the whole settings page.
                            visible: !root.loading

                            Label {
                                Layout.fillWidth: true
                                Layout.topMargin: 8
                                visible: root.configTypes.length > 1
                                font: D.DTK.fontManager.t6
                                text: modelData.description ? modelData.description : modelData.name
                            }

                            Repeater {
                                model: root.configProxy ? root.configProxy.configOptions(modelData.name) : []
                                delegate: RowLayout {
                                    id: optionRow
                                    Layout.fillWidth: true
                                    Layout.topMargin: 5
                                    Layout.bottomMargin: 5
                                    spacing: 10
                                    visible: root.isSupportedOptionType(optionData.type,
                                                                        optionData.isConfigOption)

                                    // Repeater modelData is a delegate-context value,
                                    // not an QObject property discoverable by walking
                                    // parent.parent. Capture both contexts explicitly.
                                    property string groupName: configGroupDelegate.configGroupName
                                    property var optionData: modelData
                                    property string fullPath: groupName + "/" + optionData.name
                                    property var currentValue: {
                                        root.draftRevision
                                        return root.draftValues[fullPath]
                                    }
                                    property var optType: optionData.type || "String"
                                    property var optRawType: optionData.rawType || ""
                                    property var optExternal: optionData.external || ""
                                    property var optLaunchSubConfig: optionData.launchSubConfig || ""
                                    property bool optIsConfigOption: !!optionData.isConfigOption

                                    Label {
                                        Layout.preferredWidth: 155
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                                        font: D.DTK.fontManager.t6
                                        visible: parent.optType !== "Boolean"
                                        text: (modelData.description || modelData.name) + ":"
                                        elide: Text.ElideRight
                                    }

                                    Loader {
                                        Layout.fillWidth: true
                                        ToolTip.text: modelData.tooltip || ""
                                        sourceComponent: root.editorComponentForType(
                                            parent.optType, parent.optRawType, parent.optExternal,
                                            parent.optLaunchSubConfig, parent.optIsConfigOption)
                                        onLoaded: {
                                            // Bind directly to this option row. Walking the
                                            // Loader/Repeater QObject parent chain is unstable
                                            // in DCC delegates and produced undefined editor data.
                                            item._fullPath = Qt.binding(function() { return optionRow.fullPath })
                                            item._currentValue = Qt.binding(function() { return optionRow.currentValue })
                                            item._optData = Qt.binding(function() { return optionRow.optionData })
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.topMargin: 10
                Layout.bottomMargin: 20
                spacing: 10

                D.Button {
                    text: qsTr("Restore Defaults")
                    onClicked: root.restoreDefaults()
                }

                Item { Layout.fillWidth: true }

                D.Button {
                    text: qsTr("Cancel")
                    onClicked: {
                        root.hide()
                        root.destroy()
                    }
                }

                D.RecommandButton {
                    text: root.embeddedMode ? qsTr("Apply") : qsTr("Save")
                    enabled: root.hasChanges
                    onClicked: root.commitDraft()
                }
            }
        }
    }

    Component {
        id: boolComp
        CheckBox {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            text: _optData.description || ""
            checked: _currentValue === "True" || _currentValue === true
            // Legacy QCheckBox emitted valueChanged only for user clicks;
            // reacting to checked changes here would write during load/reset.
            onClicked: root.commitEditorValue(_fullPath, checked ? "True" : "False", _commitValue)
        }
    }

    Component {
        id: intComp
        D.SpinBox {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            editable: true
            Layout.fillWidth: true
            from: _optData.intMin !== undefined ? _optData.intMin : -2147483648
            to: _optData.intMax !== undefined ? _optData.intMax : 2147483647
            value: parseInt(_currentValue !== undefined && _currentValue !== null ? _currentValue : _optData.defaultValue) || 0
            onValueModified: root.commitEditorValue(_fullPath, value.toString(), _commitValue)
        }
    }

    Component {
        id: stringComp
        D.TextField {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            Layout.fillWidth: true
            text: _currentValue !== undefined && _currentValue !== null ? String(_currentValue) : ""
            onTextEdited: root.commitEditorValue(_fullPath, text, _commitValue)
        }
    }

    Component {
        id: enumComp
        RowLayout {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            Layout.fillWidth: true
            D.ComboBox {
                id: enumCombo
                Layout.fillWidth: true
                flat: true
                model: _optData.propertiesI18n || _optData.properties || []
                currentIndex: {
                    var props = _optData.properties || []
                    var idx = props.indexOf(_currentValue)
                    if (idx < 0)
                        idx = props.indexOf(String(_optData.defaultValue))
                    // Match the legacy QComboBox behavior: if neither the
                    // stored value nor the declared default exists in the
                    // enum, leave the selection unset instead of displaying
                    // the first item as if it were the stored value.
                    return idx
                }
                onActivated: {
                    var props = parent._optData.properties || []
                    if (currentIndex >= 0 && currentIndex < props.length)
                        root.commitEditorValue(parent._fullPath, props[currentIndex], parent._commitValue)
                }
            }
            D.ToolButton {
                visible: {
                    var paths = parent._optData.enumSubConfigPaths || []
                    return enumCombo.currentIndex >= 0 && enumCombo.currentIndex < paths.length && paths[enumCombo.currentIndex] !== ""
                }
                icon.name: "preferences-system-symbolic"
                onClicked: {
                    var paths = parent._optData.enumSubConfigPaths || []
                    if (enumCombo.currentIndex < 0 || enumCombo.currentIndex >= paths.length)
                        return
                    var uri = paths[enumCombo.currentIndex]
                    if (uri.indexOf("fcitx://config/") !== 0)
                        return
                    var subProxy = dccData.createConfigProxy(uri)
                    var component = Qt.createComponent("GenericConfigPage.qml")
                    if (component.status === Component.Ready) {
                        var subDialog = component.createObject(null, {
                            configPath: uri,
                            configTitle: enumCombo.currentText,
                            configProxy: subProxy
                        })
                        subDialog.show()
                    }
                }
            }
        }
    }

    Component {
        id: keyComp
        KeySequenceDisplay {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            placeholderText: qsTr("Click to set shortcut")
            keys: _currentValue || []
            allowModifierLess: !!_optData.allowModifierLess
            allowModifierOnly: !!_optData.allowModifierOnly
            onSequenceAccepted: function(sequence) {
                root.commitEditorValue(_fullPath, sequence, _commitValue)
            }
        }
    }

    Component {
        id: keyListComp
        RowLayout {
            id: keyListEditor
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            Layout.fillWidth: true
            spacing: 8

            property var keyEntries: []
            function loadKeyEntries(value) {
                var arr = []
                if (value && typeof value === "object") {
                    if (value.length !== undefined) {
                        arr = Array.prototype.slice.call(value)
                    } else {
                        for (var k in value) {
                            if (value[k] && (value[k].length === undefined || value[k].length > 0))
                                arr.push(value[k])
                        }
                    }
                }
                // Keep the old editor's one empty capture row when no shortcut is set.
                if (arr.length === 0)
                    arr.push([])
                keyEntries = arr
            }
            Component.onCompleted: loadKeyEntries(_currentValue)
            Connections {
                target: root
                function onDraftValueChanged(path, value) {
                    if (path === keyListEditor._fullPath)
                        keyListEditor.loadKeyEntries(value)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5
                Repeater {
                    model: keyListEditor.keyEntries
                    delegate: RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        KeySequenceDisplay {
                            id: keySequence
                            Layout.fillWidth: true
                            placeholderText: qsTr("Click to set shortcut")
                            keys: modelData || []
                            allowModifierLess: !!keyListEditor._optData.allowModifierLess
                            allowModifierOnly: !!keyListEditor._optData.allowModifierOnly
                            onSequenceAccepted: function(sequence) {
                                var updated = keyListEditor.keyEntries.slice()
                                updated[index] = sequence
                                keyListEditor.keyEntries = updated
                                root.commitEditorValue(keyListEditor._fullPath, updated,
                                                       keyListEditor._commitValue)
                            }
                        }
                        D.ToolButton {
                            icon.name: "list-remove-symbolic"
                            ToolTip.text: qsTr("Remove")
                            visible: keyListEditor.keyEntries.length > 1 ||
                                     (modelData && modelData.length > 0)
                            onClicked: {
                                var updated = keyListEditor.keyEntries.slice()
                                updated.splice(index, 1)
                                if (updated.length === 0)
                                    updated.push([])
                                keyListEditor.keyEntries = updated
                                root.commitEditorValue(keyListEditor._fullPath, updated,
                                                       keyListEditor._commitValue)
                            }
                        }
                    }
                }
            }

            D.ToolButton {
                Layout.alignment: Qt.AlignTop
                icon.name: "list-add-symbolic"
                ToolTip.text: qsTr("Add")
                onClicked: {
                    var updated = keyListEditor.keyEntries.slice()
                    updated.push([])
                    keyListEditor.keyEntries = updated
                    root.commitEditorValue(keyListEditor._fullPath, updated,
                                           keyListEditor._commitValue)
                }
            }
        }
    }

    Component {
        id: listStrComp
        ColumnLayout {
            id: listEditor
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            Layout.fillWidth: true
            spacing: 5

            property var listEntries: []
            property int editIndex: -1
            property var editValue: undefined
            property string subType: String(_optData.subOptionEditorType || _optData.subOptionType || "String")

            function replaceEntry(index, value) {
                var updated = listEntries.slice()
                updated[index] = value
                listEntries = updated
                root.commitEditorValue(_fullPath, updated, _commitValue)
            }

            function defaultEntry() {
                if (subType === "Boolean") return "False"
                if (subType === "Integer") return "0"
                // ListOptionWidget cleared the child option's default value;
                // a newly-added enum item therefore started unset (empty),
                // not preselected to the first enum entry.
                if (subType === "Enum") return ""
                if (_optData.subOptionIsConfig) {
                    var nestedOptions = root.configProxy.configOptions(subType, true)
                    var nestedValue = ({})
                    for (var i = 0; i < nestedOptions.length; ++i)
                        nestedValue[nestedOptions[i].name] = nestedOptions[i].defaultValue
                    return nestedValue
                }
                return ""
            }

            function loadListEntries(value) {
                var arr = []
                if (value && typeof value === "object") {
                    if (value.length !== undefined) {
                        arr = Array.prototype.slice.call(value)
                    } else {
                        var keys = Object.keys(value).filter(function(k) { return /^\d+$/.test(k) })
                        keys.sort(function(a, b) { return Number(a) - Number(b) })
                        for (var i = 0; i < keys.length; ++i)
                            arr.push(value[keys[i]])
                    }
                } else if (value !== undefined && value !== null && value !== "") {
                    arr = String(value).split(",").map(function(s) { return s.trim() })
                }
                listEntries = arr
            }

            Component.onCompleted: loadListEntries(_currentValue)
            Connections {
                target: root
                function onDraftValueChanged(path, value) {
                    if (path === listEditor._fullPath)
                        listEditor.loadListEntries(value)
                }
            }

            Repeater {
                model: listEditor.listEntries
                delegate: RowLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    Loader {
                        id: objectValueEditor
                        Layout.fillWidth: true
                        active: listEditor._optData.subOptionIsConfig
                        sourceComponent: listObjectEditor
                        onLoaded: {
                            item.currentValue = modelData
                            item.commitValue = function(value) {
                                listEditor.replaceEntry(index, value)
                            }
                            item.optionData = listEditor._optData
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: !listEditor._optData.subOptionIsConfig
                        elide: Text.ElideRight
                        text: root.summarizeListEntry(modelData, listEditor._optData)
                        ToolTip.text: listEditor._optData.subOptionTooltip || ""
                    }
                    D.Button {
                        visible: !listEditor._optData.subOptionIsConfig
                                 && root.isEditableListSubType(listEditor.subType, listEditor._optData)
                        text: qsTr("Edit")
                        onClicked: {
                            listEditor.editIndex = index
                            listEditor.editValue = modelData
                            listItemDialog.open()
                        }
                    }
                    D.ToolButton {
                        icon.name: "go-up-symbolic"
                        enabled: index > 0
                        onClicked: {
                            var updated = listEditor.listEntries.slice()
                            var row = updated.splice(index, 1)[0]
                            updated.splice(index - 1, 0, row)
                            listEditor.listEntries = updated
                            root.commitEditorValue(listEditor._fullPath, updated, listEditor._commitValue)
                        }
                    }
                    D.ToolButton {
                        icon.name: "go-down-symbolic"
                        enabled: index < listEditor.listEntries.length - 1
                        onClicked: {
                            var updated = listEditor.listEntries.slice()
                            var row = updated.splice(index, 1)[0]
                            updated.splice(index + 1, 0, row)
                            listEditor.listEntries = updated
                            root.commitEditorValue(listEditor._fullPath, updated, listEditor._commitValue)
                        }
                    }
                    D.ToolButton {
                        icon.name: "list_delete"
                        onClicked: {
                            var updated = listEditor.listEntries.slice()
                            updated.splice(index, 1)
                            listEditor.listEntries = updated
                            root.commitEditorValue(listEditor._fullPath, updated, listEditor._commitValue)
                        }
                    }
                }
            }

            D.Dialog {
                id: listItemDialog
                modal: true
                width: Math.min(root.width - 40, 480)
                anchors.centerIn: parent
                title: listEditor._optData.subOptionDescription || listEditor._optData.description || listEditor._optData.name
                onOpened: {
                    if (!listItemDialogEditor.item)
                        return
                    listItemDialogEditor.item.currentValue = listEditor.editValue
                    listItemDialogEditor.item.optionData = listEditor._optData
                    listItemDialogEditor.item.commitValue = function(value) {
                        listEditor.editValue = value
                    }
                }

                contentItem: ColumnLayout {
                    spacing: 12
                    Loader {
                        id: listItemDialogEditor
                        Layout.fillWidth: true
                        sourceComponent: {
                            if (listEditor.subType === "Integer") return listIntegerEditor
                            if (listEditor.subType === "Boolean") return listBooleanEditor
                            if (listEditor.subType === "Enum") return listEnumEditor
                            if (listEditor.subType === "Font") return listFontEditor
                            if (listEditor.subType === "Color") return listColorEditor
                            return listStringEditor
                        }
                        onLoaded: {
                            item.currentValue = listEditor.editValue
                            item.optionData = listEditor._optData
                            item.commitValue = function(value) { listEditor.editValue = value }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        D.Button {
                            text: qsTr("Cancel")
                            onClicked: listItemDialog.close()
                        }
                        D.RecommandButton {
                            text: qsTr("OK")
                            onClicked: {
                                listEditor.replaceEntry(listEditor.editIndex, listEditor.editValue)
                                listItemDialog.close()
                            }
                        }
                    }
                }
            }

            D.Button {
                text: qsTr("Add")
                icon.name: "list_add"
                flat: true
                Layout.alignment: Qt.AlignLeft
                visible: root.isEditableListSubType(listEditor.subType, listEditor._optData)
                onClicked: {
                    var updated = listEditor.listEntries.slice()
                    updated.push(listEditor.defaultEntry())
                    listEditor.listEntries = updated
                    root.commitEditorValue(listEditor._fullPath, updated, listEditor._commitValue)
                }
            }
        }
    }

    Component {
        id: listObjectEditor
        RowLayout {
            property var currentValue: ({})
            property var optionData: ({})
            property var commitValue: null
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: root.summarizeListEntry(parent.currentValue, parent.optionData)
            }
            D.Button {
                text: qsTr("Edit")
                onClicked: {
                    var component = Qt.createComponent("GenericConfigPage.qml")
                    if (component.status !== Component.Ready)
                        return
                    var dialog = component.createObject(null, {
                        configProxy: root.configProxy,
                        configPath: root.configPath,
                        configTitle: parent.optionData.description || parent.optionData.name,
                        embeddedMode: true,
                        embeddedType: listEditor.subType,
                        embeddedValue: parent.currentValue
                    })
                    var applyValue = parent.commitValue
                    dialog.embeddedAccepted.connect(function(value) {
                        if (applyValue)
                            applyValue(value)
                    })
                    dialog.show()
                }
            }
        }
    }

    Component {
        id: listReadOnlyEditor
        Label {
            property var currentValue: undefined
            property var optionData: ({})
            property var commitValue: null
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: root.summarizeListEntry(currentValue, optionData)
            ToolTip.text: optionData.subOptionTooltip || ""
        }
    }

    Component {
        id: listStringEditor
        D.TextField {
            property var currentValue: ""
            property var optionData: ({})
            property var commitValue: null
            Layout.fillWidth: true
            text: currentValue === undefined || currentValue === null ? "" : String(currentValue)
            ToolTip.text: optionData.subOptionTooltip || ""
            onTextEdited: if (commitValue) commitValue(text)
        }
    }

    Component {
        id: listIntegerEditor
        D.SpinBox {
            property var currentValue: "0"
            property var optionData: ({})
            property var commitValue: null
            Layout.fillWidth: true
            editable: true
            from: optionData.subOptionIntMin !== undefined ? optionData.subOptionIntMin : -2147483648
            to: optionData.subOptionIntMax !== undefined ? optionData.subOptionIntMax : 2147483647
            value: parseInt(currentValue !== undefined && currentValue !== null ? currentValue : optionData.defaultValue) || 0
            onValueModified: if (commitValue) commitValue(value.toString())
        }
    }

    Component {
        id: listBooleanEditor
        D.Switch {
            property var currentValue: "False"
            property var optionData: ({})
            property var commitValue: null
            text: optionData.description || ""
            checked: currentValue === true || currentValue === "True"
            onClicked: if (commitValue) commitValue(checked ? "True" : "False")
        }
    }

    Component {
        id: listEnumEditor
        RowLayout {
            property var currentValue: ""
            property var optionData: ({})
            property var commitValue: null
            Layout.fillWidth: true
            D.ComboBox {
                id: listEnumCombo
                Layout.fillWidth: true
                flat: true
                model: parent.optionData.propertiesI18n || parent.optionData.properties || []
                currentIndex: {
                    var values = parent.optionData.properties || []
                    var found = values.indexOf(String(parent.currentValue))
                    if (found < 0)
                        found = values.indexOf(String(parent.optionData.defaultValue))
                    // The legacy list-item editor kept the selection unset
                    // when neither the value nor default was in the enum.
                    return found
                }
                onActivated: {
                    var values = parent.optionData.properties || []
                    if (parent.commitValue && currentIndex >= 0 && currentIndex < values.length)
                        parent.commitValue(values[currentIndex])
                }
            }
            D.ToolButton {
                visible: {
                    var paths = parent.optionData.enumSubConfigPaths || []
                    return listEnumCombo.currentIndex >= 0 && listEnumCombo.currentIndex < paths.length && paths[listEnumCombo.currentIndex] !== ""
                }
                icon.name: "preferences-system-symbolic"
                onClicked: {
                    var paths = parent.optionData.enumSubConfigPaths || []
                    if (listEnumCombo.currentIndex < 0 || listEnumCombo.currentIndex >= paths.length)
                        return
                    var uri = paths[listEnumCombo.currentIndex]
                    if (uri.indexOf("fcitx://config/") !== 0)
                        return
                    var subProxy = dccData.createConfigProxy(uri)
                    var component = Qt.createComponent("GenericConfigPage.qml")
                    if (component.status === Component.Ready) {
                        var subDialog = component.createObject(null, {
                            configPath: uri,
                            configTitle: listEnumCombo.currentText,
                            configProxy: subProxy
                        })
                        subDialog.show()
                    }
                }
            }
        }
    }

    Component {
        id: listFontEditor
        RowLayout {
            property var currentValue: ""
            property var optionData: ({})
            property var commitValue: null
            property var currentFont: root.configProxy.deserializeFont(String(currentValue || ""))
            property string effectiveFontText: root.configProxy.serializeFont(currentFont)
            Layout.fillWidth: true
            D.TextField {
                Layout.fillWidth: true
                text: parent.effectiveFontText
                onTextEdited: if (parent.commitValue) parent.commitValue(text)
            }
            D.Button {
                text: qsTr("Select Font…")
                onClicked: {
                    root.activeField = ""
                    root.activeValueCallback = parent.commitValue
                    fontDialog.currentFont = parent.currentFont
                    fontDialog.open()
                }
            }
        }
    }

    Component {
        id: listColorEditor
        RowLayout {
            property var currentValue: ""
            property var optionData: ({})
            property var commitValue: null
            Layout.fillWidth: true
            property string effectiveColor: root.isFcitxColor(currentValue)
                                             ? String(currentValue) : "#000000FF"
            D.TextField {
                Layout.fillWidth: true
                text: parent.effectiveColor
                validator: RegularExpressionValidator { regularExpression: /^#[0-9A-Fa-f]{8}$/ }
                onTextEdited: if (root.isFcitxColor(text) && parent.commitValue) parent.commitValue(text)
            }
            D.Button {
                text: qsTr("Choose Color")
                onClicked: {
                    root.activeField = ""
                    root.activeValueCallback = parent.commitValue
                    colorDialog.selectedColor = root.fcitxColorToQt(parent.effectiveColor)
                    colorDialog.open()
                }
            }
        }
    }

    Component {
        id: fontComp
        RowLayout {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            Layout.fillWidth: true
            spacing: 5

            property var currentFont: root.configProxy.deserializeFont(String(_currentValue || ""))
            property string effectiveFontText: root.configProxy.serializeFont(currentFont)

            D.TextField {
                Layout.fillWidth: true
                text: parent.effectiveFontText
                placeholderText: qsTr("Font string, e.g. Sans Serif 11")
                onTextEdited: root.commitEditorValue(_fullPath, text, _commitValue)
            }
            D.Button {
                text: qsTr("Select Font…")
                onClicked: {
                    if (parent._commitValue) {
                        root.activeField = ""
                        root.activeValueCallback = function(value) {
                            root.commitEditorValue(parent._fullPath, value, parent._commitValue)
                        }
                    } else {
                        root.activeField = parent._fullPath
                    }
                    fontDialog.currentFont = parent.currentFont
                    fontDialog.open()
                }
            }
        }
    }

    Component {
        id: colorComp
        RowLayout {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            Layout.fillWidth: true
            spacing: 5
            property string effectiveColor: root.isFcitxColor(_currentValue)
                                             ? String(_currentValue)
                                             : (root.isFcitxColor(_optData.defaultValue)
                                                ? String(_optData.defaultValue) : "#000000FF")
            D.TextField {
                Layout.fillWidth: true
                text: parent.effectiveColor
                placeholderText: qsTr("Color, e.g. #FF0000FF (RGBA)")
                validator: RegularExpressionValidator { regularExpression: /^#[0-9A-Fa-f]{8}$/ }
                onTextEdited: if (root.isFcitxColor(text)) root.commitEditorValue(_fullPath, text, _commitValue)
            }
            Rectangle {
                width: 32
                height: 32
                radius: 4
                color: root.fcitxColorToQt(parent.effectiveColor)
                border.width: 1
                border.color: "gray"
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (parent._commitValue) {
                            root.activeField = ""
                            root.activeValueCallback = function(value) {
                                root.commitEditorValue(parent._fullPath, value, parent._commitValue)
                            }
                        } else {
                            root.activeField = parent._fullPath
                        }
                        colorDialog.selectedColor = root.fcitxColorToQt(parent.effectiveColor)
                        colorDialog.open()
                    }
                }
            }
        }
    }

    Component {
        id: nestedConfigComp
        GroupBox {
            id: nestedConfigEditor
            property string _fullPath: ""
            property var _currentValue: ({})
            property var _optData: ({})
            property var _commitValue: null
            property string _nestedKeyPath: ""
            property var nestedValue: _currentValue || ({})
            property var nestedOptions: root.configProxy
                                       ? root.configProxy.configOptions(_optData.type, true) : []
            Layout.fillWidth: true
            title: _optData.description || _optData.type

            function setNestedOptionValue(name, value) {
                var updated = Object.assign({}, nestedValue || ({}))
                updated[name] = value
                nestedValue = updated
                root.commitEditorValue(_fullPath, updated, _commitValue)
            }

            Connections {
                target: root
                function onDraftValueChanged(path, value) {
                    if (path === nestedConfigEditor._fullPath) {
                        var nested = nestedConfigEditor._nestedKeyPath.length > 0
                                ? root.readNestedValue(value, nestedConfigEditor._nestedKeyPath)
                                : value
                        nestedConfigEditor.nestedValue = nested || ({})
                    }
                }
            }

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 8
                Repeater {
                    model: nestedConfigEditor.nestedOptions
                    delegate: RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 140
                            Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                            visible: (modelData.type || "String") !== "Boolean"
                            text: modelData.description || modelData.name
                            elide: Text.ElideRight
                        }
                        Loader {
                            Layout.fillWidth: true
                            ToolTip.text: modelData.tooltip || ""
                            sourceComponent: root.editorComponentForType(
                                modelData.type || "String", modelData.rawType || "",
                                modelData.external || "", modelData.launchSubConfig || "",
                                !!modelData.isConfigOption)
                            onLoaded: {
                                item._fullPath = nestedConfigEditor._fullPath
                                item._nestedKeyPath = nestedConfigEditor._nestedKeyPath.length > 0
                                        ? nestedConfigEditor._nestedKeyPath + "/" + modelData.name
                                        : modelData.name
                                item._currentValue = Qt.binding(function() {
                                    return nestedConfigEditor.nestedValue[modelData.name]
                                })
                                item._optData = modelData
                                item._commitValue = function(value) {
                                    nestedConfigEditor.setNestedOptionValue(modelData.name, value)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: externalComp
        D.Button {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            flat: true
            text: qsTr("Configure")
            icon.name: "preferences-system-symbolic"
            onClicked: {
                var externalVal = _optData.external || ""
                if (externalVal.length === 0)
                    return
                // LaunchSubConfig explicitly requests the in-plugin config
                // editor. Addon config URIs are different: the legacy option
                // widget delegated those to Fcitx's Qt GUI wrapper so the
                // addon's own widget UI is shown.
                var launchSubConfig = String(_optData.launchSubConfig || "").toLowerCase() === "true"
                var addonPrefix = "fcitx://config/addon/"
                if (launchSubConfig) {
                    var subProxy = dccData.createConfigProxy(externalVal)
                    var component = Qt.createComponent("GenericConfigPage.qml")
                    if (component.status === Component.Ready) {
                        var subDialog = component.createObject(null, {
                            configPath: externalVal,
                            configTitle: _optData.description || externalVal,
                            configProxy: subProxy
                        })
                        subDialog.show()
                    }
                } else if (externalVal.indexOf(addonPrefix) === 0) {
                    var addonName = externalVal.substring(addonPrefix.length)
                    dccData.showAddonSettingsDialog(addonName,
                                                    _optData.description || addonName)
                } else if (externalVal.indexOf("fcitx://config/") === 0) {
                    var configProxy = dccData.createConfigProxy(externalVal)
                    var pageComponent = Qt.createComponent("GenericConfigPage.qml")
                    if (pageComponent.status === Component.Ready) {
                        var configPage = pageComponent.createObject(null, {
                            configPath: externalVal,
                            configTitle: _optData.description || externalVal,
                            configProxy: configProxy
                        })
                        configPage.show()
                    }
                } else {
                    dccData.launchExternalProgram(externalVal)
                }
            }
        }
    }

    Component {
        id: subConfigComp
        D.Button {
            property string _fullPath: ""
            property var _currentValue: undefined
            property var _optData: ({})
            flat: true
            text: qsTr("Configure")
            icon.name: "preferences-system-symbolic"
            onClicked: {
                var subUri = _optData.launchSubConfig || ""
                if (subUri.length === 0)
                    subUri = _optData.external || ""
                if (subUri.length > 0) {
                    var subProxy = dccData.createConfigProxy(subUri)
                    var component = Qt.createComponent("GenericConfigPage.qml")
                    if (component.status === Component.Ready) {
                        var subDialog = component.createObject(null, {
                            configPath: subUri,
                            configTitle: _optData.description || subUri,
                            configProxy: subProxy
                        })
                        subDialog.show()
                    }
                }
            }
        }
    }

    Component {
        id: unknownComp
        RowLayout {
            property var _currentValue: undefined
            property var _optData: ({})
            Layout.fillWidth: true
            spacing: 5
            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: {
                    if (parent._currentValue === undefined || parent._currentValue === null)
                        return ""
                    return typeof parent._currentValue === "object"
                            ? JSON.stringify(parent._currentValue)
                            : String(parent._currentValue)
                }
            }
            Label {
                color: "orange"
                text: qsTr("Unsupported type (read-only): ") + (parent._optData.type || "?")
                font.italic: true
            }
        }
    }

    D.Dialog {
        id: commitDialog
        modal: true
        anchors.centerIn: parent
        closePolicy: Popup.NoAutoClose
        Label {
            text: qsTr("Saving...")
            horizontalAlignment: Qt.AlignHCenter
        }
    }

    D.Dialog {
        id: errorDialog
        modal: true
        anchors.centerIn: parent
        D.Button {
            text: qsTr("OK")
            onClicked: errorDialog.close()
        }
        Label {
            text: qsTr("Failed to save configuration. Draft retained. Please retry.")
            horizontalAlignment: Qt.AlignHCenter
        }
    }

    FontDialog {
        id: fontDialog
        onAccepted: {
            if (root.activeField.length > 0 && root.configProxy) {
                var fontStr = root.configProxy.serializeFont(fontDialog.selectedFont)
                root.commitPickerValue(fontStr)
            }
        }
    }

    ColorDialog {
        id: colorDialog
        modality: Qt.WindowModal
        onAccepted: {
            if (root.activeField.length > 0) {
                var c = colorDialog.selectedColor
                function toHex(n) {
                    var h = Math.round(n * 255).toString(16)
                    return h.length < 2 ? "0" + h : h
                }
                var hex = "#" + toHex(c.r) + toHex(c.g) + toHex(c.b) + toHex(c.a)
                root.commitPickerValue(hex)
            }
        }
    }

    Component.onCompleted: {
        if (!configProxy && configPath !== "")
            configProxy = dccData.createConfigProxy(configPath)
        if (configProxy) {
            watchConfigProxy()
            // Load current cached values immediately; the request-finished
            // handler refreshes the page when the asynchronous D-Bus reply lands.
            loadConfig()
        }
    }
}
