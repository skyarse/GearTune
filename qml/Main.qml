pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.ApplicationWindow {
    id: root

    visible: true
    width: Math.min(1150, root.fs * 74)
    height: Math.min(820, root.fs * 52)
    minimumWidth: 680
    minimumHeight: 500
    title: t("app.title")
    color: dark ? "#111521" : "#f4f6fb"

    required property var controller
    property int currentSection: 0
    readonly property var sections: ["overview", "performance", "power", "buttons", "settings"]
    readonly property var icons: ["overview", "target", "bolt", "mouse", "settings"]
    readonly property int fs: Math.max(13, font.pixelSize)
    readonly property int gap: Math.round(fs * 1.25)
    readonly property int pad: Math.round(fs * 1.8)
    readonly property bool compact: width < fs * 62
    readonly property bool dark: root.controller.themeSupported && root.controller.themePreference !== "system"
        ? root.controller.themePreference === "dark" : Kirigami.Theme.backgroundColor.hslLightness < 0.5
    readonly property color surface: dark ? "#1b2030" : "#ffffff"
    readonly property color ink: dark ? "#f2f5ff" : "#171e35"
    readonly property color muted: dark ? "#abb6cd" : "#58647d"
    readonly property color line: dark ? "#30374a" : "#e2e7f0"
    readonly property color accent: dark ? "#a5b6ff" : "#3555d4"
    readonly property color tint: dark ? "#283660" : "#eaf0ff"
    readonly property color green: dark ? "#63dfb7" : "#087451"
    readonly property bool online: root.controller.deviceOnline && !root.controller.busy
    readonly property bool showDevice: currentSection !== 4 && online
    readonly property string accessLabel: t(controller.readOnlyMode ? "banner.readonly_title" : "dpi.access")

    function t(key) {
        // Touch localeRevision so every binding updates live when language changes.
        void root.controller.localeRevision
        return root.controller.trKey(key)
    }

    function dpiValue(stage) {
        if (!stage || !stage.valid) return ""
        return stage.xDpi === stage.yDpi ? String(stage.xDpi) : stage.xDpi + " × " + stage.yDpi
    }

    function buttonActionLabel(code) {
        if (!code) return t("value.unknown")
        const key = "btn.act." + code
        const translated = t(key)
        return translated === key ? code : translated
    }

    function withUnit(value, unit) {
        return value < 0 ? t("value.unknown") : value + " " + t("value." + unit)
    }

    DpiEditor { id: dpiEditor; ui: root }

    MessageDialog {
        id: confirmReport
        text: root.t("status.backup_unavailable")
        informativeText: root.t("dialog.report_warning")
        buttons: MessageDialog.Save | MessageDialog.Cancel
        onAccepted: exportDialog.chooseFile(true)
    }

    FileDialog {
        id: exportDialog
        property bool reportOnly: false
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["JSON (*.json)"]
        function chooseFile(report) {
            reportOnly = report
            selectedFile = currentFolder + (report ? "/geartune-report.json" : "/geartune-backup.json")
            open()
        }
        onAccepted: root.controller.exportDiagnosticJson(selectedFile, reportOnly)
    }

    component Label: Controls.Label {
        color: root.ink
        font.pixelSize: root.fs
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        Layout.minimumWidth: 0
    }

    component ActionButton: Controls.AbstractButton {
        id: action
        required property string glyph
        property bool primary: false
        property bool iconOnly: false
        hoverEnabled: true
        horizontalPadding: iconOnly ? 0 : root.fs
        implicitWidth: iconOnly ? implicitHeight : contentItem.implicitWidth + 2 * horizontalPadding
        implicitHeight: Math.max(36, root.fs * 2.65)
        opacity: enabled ? 1 : 0.55
        Accessible.name: text
        Controls.ToolTip.visible: iconOnly && (hovered || visualFocus)
        Controls.ToolTip.text: text
        contentItem: RowLayout {
            spacing: 8
            Glyph {
                name: action.glyph
                size: root.fs + 3
                ink: caption.color
                Layout.alignment: Qt.AlignCenter
            }
            Label {
                id: caption
                visible: !action.iconOnly
                text: action.text
                font.weight: Font.DemiBold
                font.pixelSize: root.fs - 1
                color: action.primary ? "white" : root.ink
            }
        }
        background: Rectangle {
            radius: 9
            color: action.primary ? (action.down ? "#293caf" : action.hovered ? "#344ed1" : "#405ce5")
                                  : (action.down || action.hovered ? root.tint : root.surface)
            border.width: action.visualFocus ? 2 : 1
            border.color: action.visualFocus ? root.ink : action.primary ? "transparent" : root.line
        }
    }

    component NavItem: Controls.AbstractButton {
        id: nav
        required property int section
        readonly property bool selected: root.currentSection === section
        Layout.fillWidth: true
        implicitHeight: root.fs * 3.1
        text: root.t("nav." + root.sections[section])
        hoverEnabled: true
        onClicked: root.currentSection = section
        Accessible.role: Accessible.PageTab
        Accessible.selected: selected
        Controls.ToolTip.visible: root.compact && (hovered || visualFocus)
        Controls.ToolTip.text: text
        contentItem: RowLayout {
            spacing: 12
            Glyph {
                size: root.fs + 6
                ink: nav.selected ? root.accent : root.muted
                name: root.icons[nav.section]
                Layout.leftMargin: root.compact ? 0 : root.fs
                Layout.alignment: Qt.AlignCenter
            }
            Label {
                Layout.fillWidth: true
                visible: !root.compact
                text: nav.text
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: root.fs - 2
                wrapMode: Text.NoWrap
                color: nav.selected ? root.accent : root.muted
                font.weight: nav.selected ? Font.DemiBold : Font.Medium
            }
        }
        background: Rectangle {
            radius: 10
            color: nav.selected ? root.tint : nav.hovered ? root.color : "transparent"
            border.color: nav.visualFocus ? root.accent : "transparent"
        }
    }

    Rectangle {
        id: sidebar
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: root.compact ? 72 : Math.round(16.3 * root.fs)
        color: root.surface
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: root.line }
        ColumnLayout {
            anchors { fill: parent; margins: root.compact ? 10 : root.fs }
            spacing: 5
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 7
                Layout.bottomMargin: root.pad
                spacing: 11
                Image {
                    Layout.alignment: Qt.AlignCenter
                    Layout.leftMargin: root.compact ? 0 : 7
                    Layout.preferredWidth: Math.min(46, root.fs * 2.85)
                    Layout.preferredHeight: Layout.preferredWidth
                    source: "art/brand.svg"
                    mipmap: true
                }
                Label {
                    visible: !root.compact
                    Layout.fillWidth: true
                    text: root.title
                    font.pixelSize: root.fs * 1.46
                    font.bold: true
                }
            }
            Repeater {
                model: 4
                NavItem { required property int index; section: index }
            }
            Item { Layout.fillHeight: true }
            ColumnLayout {
                visible: !root.compact && root.online
                Layout.fillWidth: true
                Layout.margins: root.fs * 0.7
                spacing: 6
                Label {
                    Layout.fillWidth: true
                    font.weight: Font.DemiBold
                    text: root.controller.modelName
                }
                RowLayout {
                    spacing: 6
                    Rectangle { implicitWidth: 8; implicitHeight: 8; radius: 4; color: root.green }
                    Label { text: root.t("status.online"); font.pixelSize: root.fs - 2; color: root.green }
                    Item { Layout.fillWidth: true }
                    Glyph { visible: root.controller.batteryKnown; name: "battery"; size: root.fs + 2; ink: root.muted }
                    Label {
                        visible: root.controller.batteryKnown
                        text: root.controller.batteryPercent + "%"
                        color: root.muted
                        font.pixelSize: root.fs - 2
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; Layout.bottomMargin: 6; implicitHeight: 1; color: root.line }
            NavItem { section: 4 }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.fillWidth: !root.compact
                Layout.topMargin: 8
                Layout.bottomMargin: 7
                spacing: 9
                Glyph {
                    name: root.controller.readOnlyMode ? "lock" : "target"
                    ink: root.muted; size: root.fs + 2
                    Layout.alignment: Qt.AlignCenter
                    Layout.leftMargin: root.compact ? 0 : root.fs + 2
                }
                Label {
                    visible: !root.compact
                    Layout.fillWidth: true
                    text: root.accessLabel
                    color: root.muted
                    font.pixelSize: root.fs - 1
                }
                HoverHandler { id: lockHover }
                Controls.ToolTip.visible: lockHover.hovered
                Controls.ToolTip.text: root.accessLabel + "\n" +
                    root.t(root.controller.readOnlyMode ? "banner.readonly_body" : "dpi.access_hint")
            }
        }
    }

    component Panel: Rectangle {
        id: panel
        required property string heading
        required property string glyph
        property string note
        property bool editDpi: false
        default property alias rows: body.data
        color: root.surface
        radius: root.fs
        border.color: root.line
        implicitHeight: inner.implicitHeight + 2 * root.fs
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        ColumnLayout {
            id: inner
            x: root.fs
            y: root.fs
            width: parent.width - 2 * x
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumHeight: root.fs * 2
                Layout.leftMargin: 5
                Layout.rightMargin: 5
                Layout.bottomMargin: root.fs * 0.8
                spacing: 9
                Glyph { name: panel.glyph; size: root.fs + 7; ink: root.accent }
                Label {
                    text: panel.heading
                    font.pixelSize: root.fs * 1.15
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                Label {
                    text: panel.note; visible: text.length > 0
                    color: root.muted; font.pixelSize: root.fs - 2
                }
                ActionButton {
                    visible: panel.editDpi
                    implicitHeight: Math.max(28, root.fs * 2)
                    horizontalPadding: root.fs * 0.65
                    text: root.t("dpi.edit")
                    glyph: "sliders"
                    onClicked: dpiEditor.begin()
                }
            }
            ColumnLayout {
                id: body
                Layout.fillWidth: true
                spacing: 0
            }
        }
    }

    component Detail: Item {
        id: detail
        required property string label
        property string value
        property string hint
        property int state: -2
        property int number: 0
        property bool highlight: false
        Layout.fillWidth: true
        Layout.minimumHeight: root.fs * 3.42
        Layout.leftMargin: 6
        Layout.rightMargin: 6
        implicitHeight: Math.max(root.fs * 3.42, detailRow.implicitHeight + 10)
        RowLayout {
            id: detailRow
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            spacing: 10
            Rectangle {
                visible: detail.number > 0
                color: detail.highlight ? "#405ce5" : root.tint
                implicitWidth: root.fs * 1.75; implicitHeight: implicitWidth; radius: width / 2
                Label {
                    anchors.centerIn: parent
                    text: detail.number
                    color: detail.highlight ? "white" : root.accent
                    font.weight: Font.DemiBold
                    font.pixelSize: root.fs - 1
                }
            }
            Label {
                text: detail.label
                Layout.fillWidth: true
                color: detail.highlight ? root.accent : root.muted
                font.pixelSize: root.fs - 1
                HoverHandler { id: termHover }
                Controls.ToolTip.visible: termHover.hovered && detail.hint.length > 0
                Controls.ToolTip.text: detail.hint
            }
            Rectangle {
                visible: detail.state >= 0
                color: detail.state === 1 ? root.green : root.muted
                implicitWidth: 7; implicitHeight: 7; radius: 4
            }
            Label {
                text: detail.state === 1 ? root.t("value.on") : detail.state === 0 ? root.t("value.off")
                    : detail.value || root.t("value.unknown")
                Layout.maximumWidth: detail.width * 0.54
                horizontalAlignment: Text.AlignRight
                color: detail.state === 1 ? root.green : detail.state === 0 ? root.muted : root.ink
                font.pixelSize: root.fs - 1
                font.weight: Font.DemiBold
            }
        }
        Rectangle {
            width: parent.width
            height: 1
            color: root.line
        }
    }

    component BatteryGauge: ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 6
        Layout.rightMargin: 6
        Layout.bottomMargin: root.fs
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: root.controller.batteryKnown ? root.controller.batteryPercent + "%" : root.t("value.unknown")
                font.pixelSize: root.controller.batteryKnown ? root.fs * 2.25 : root.fs
                font.bold: true
                Layout.fillWidth: true
            }
            Label {
                color: root.muted
                text: root.controller.batteryChargingState < 0 ? root.t("value.unknown")
                      : root.t(root.controller.batteryChargingState === 1 ? "value.charging" : "value.discharging")
            }
        }
        Rectangle {
            visible: root.controller.batteryKnown
            Layout.fillWidth: true
            implicitHeight: 10
            radius: 5
            color: root.line
            Rectangle {
                height: parent.height
                width: parent.width * Math.max(0, root.controller.batteryPercent) / 100
                radius: 5
                color: root.controller.batteryPercent <= 15 ? "#e77740" : "#1bb88b"
            }
        }
    }

    component Choices: GridLayout {
        id: choices
        required property string label
        required property var codes
        required property string prefix
        required property string selection
        signal chosen(string code)
        Layout.fillWidth: true
        Layout.minimumHeight: root.fs * 3.65
        columns: width < root.fs * 34 ? 3 : 4
        columnSpacing: 6
        rowSpacing: 8
        Layout.bottomMargin: columns === 3 ? 10 : 0
        Label {
            Layout.columnSpan: choices.columns === 3 ? 3 : 1
            text: choices.label
            Layout.fillWidth: true
            color: root.muted
            font.pixelSize: root.fs - 1
        }
        Repeater {
            model: choices.codes
            delegate: Controls.AbstractButton {
                id: choice
                required property string modelData
                readonly property bool selected: choices.selection === modelData
                text: root.t(choices.prefix + "." + modelData)
                Layout.fillWidth: choices.columns === 3
                Layout.preferredWidth: root.fs * 7.25
                Layout.minimumWidth: 0
                Layout.preferredHeight: Math.max(root.fs * 2.5, contentItem.implicitHeight + 10)
                hoverEnabled: true
                Accessible.role: Accessible.RadioButton
                Accessible.checked: selected
                Accessible.name: choices.label + " " + text
                onClicked: choices.chosen(modelData)
                contentItem: Label {
                    text: choice.text
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: root.fs - 3
                    wrapMode: Text.NoWrap
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: root.fs - 1
                    font.weight: Font.DemiBold
                    color: choice.selected ? root.accent : root.ink
                }
                background: Rectangle {
                    radius: 8
                    color: choice.selected ? root.tint : choice.hovered ? root.color : root.surface
                    border.color: choice.visualFocus ? root.ink : choice.selected ? root.accent : root.line
                    border.width: choice.visualFocus ? 2 : 1
                }
            }
        }
    }

    component Notice: Rectangle {
        id: notice
        required property string message
        property bool error: false
        property bool success: false
        Layout.fillWidth: true
        radius: 10
        implicitHeight: messageRow.implicitHeight + 1.4 * root.fs
        color: success ? (root.dark ? "#193836" : "#dcf8ef")
            : error ? (root.dark ? "#472737" : "#ffe7ec") : (root.dark ? "#372f25" : "#fff3da")
        RowLayout {
            id: messageRow
            anchors.centerIn: parent
            width: parent.width - 2 * root.fs
            spacing: 10
            Glyph { name: notice.success ? "check" : "info"; ink: copy.color; size: root.fs + 4 }
            Label {
                id: copy
                Layout.fillWidth: true
                font.pixelSize: root.fs - 1
                text: notice.message
                color: notice.success ? root.green : notice.error ? (root.dark ? "#ffacb7" : "#a01836")
                    : (root.dark ? "#ffd491" : "#855008")
                Accessible.role: Accessible.AlertMessage
            }
        }
    }

    ColumnLayout {
        id: main
        readonly property real gutter: Math.max(0, (root.width - sidebar.width - root.fs * 82) / 2)
        anchors {
            left: sidebar.right
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            leftMargin: gutter
            rightMargin: gutter
        }
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: root.pad
            Layout.rightMargin: root.pad
            Layout.preferredHeight: root.fs * 5.6
            spacing: 10
            Label {
                text: root.t("nav." + root.sections[root.currentSection])
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: root.fs * 1.25
                font.pixelSize: root.fs * 1.7
                font.bold: true
                Layout.fillWidth: true
                Accessible.role: Accessible.Heading
            }
            ActionButton {
                text: root.t("action.refresh")
                glyph: "refresh"
                iconOnly: main.width < root.fs * 47
                enabled: !root.controller.busy
                onClicked: root.controller.refreshDevices()
            }
            ActionButton {
                text: root.controller.backupComplete ? root.t("action.export_backup") : root.t("action.export_report")
                glyph: "save"
                iconOnly: main.width < root.fs * 34
                primary: true
                enabled: !root.controller.busy
                onClicked: {
                    if (root.controller.backupComplete) exportDialog.chooseFile(false)
                    else confirmReport.open()
                }
            }
        }

        Controls.ScrollView {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            contentHeight: pages.implicitHeight + root.pad
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

            ColumnLayout {
                id: pages
                x: root.pad
                width: view.width - root.pad * 2
                spacing: root.gap
                readonly property bool split: width >= root.fs * 42

                Notice {
                    visible: !root.controller.busy && root.controller.warningKey.length > 0 && root.currentSection !== 4
                    message: root.t(root.controller.warningKey === "warning.exact_model_unconfirmed"
                        && !root.controller.readOnlyMode ? "dpi.limited" : root.controller.warningKey)
                }
                Notice {
                    visible: root.controller.statusMessage.length > 0
                    message: root.controller.statusMessage
                    success: !root.controller.statusError
                    error: root.controller.statusError
                }

                ColumnLayout {
                    visible: root.currentSection !== 4 && !root.online
                    Layout.fillWidth: true
                    Layout.topMargin: Math.max(root.gap, (view.availableHeight - implicitHeight) * 0.35)
                    spacing: root.fs
                    Controls.BusyIndicator {
                        Layout.alignment: Qt.AlignHCenter
                        visible: root.controller.busy
                        running: visible
                    }
                    Image {
                        Layout.alignment: Qt.AlignHCenter
                        visible: !root.controller.busy
                        source: "art/mouse.svg"
                        sourceSize: Qt.size(340, 520)
                        Layout.preferredWidth: 78
                        Layout.preferredHeight: 120
                        mipmap: true
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        font.pixelSize: root.fs * 1.4
                        font.bold: true
                        text: {
                            if (root.controller.busy) return root.t(root.controller.applyingDpi ? "dpi.saving" : "status.scanning")
                            if (root.controller.permissionDenied) return root.t("banner.permission_title")
                            if (root.controller.linkStateCode === "protocol_mismatch") return root.t("status.protocol_mismatch")
                            if (root.controller.linkStateCode === "error") return root.t("status.error")
                            return root.controller.mouseSleeping ? root.t("status.sleeping_title") : root.t("status.no_device_title")
                        }
                    }
                    Label {
                        visible: !root.controller.busy
                        Layout.alignment: Qt.AlignHCenter
                        Layout.fillWidth: true
                        Layout.maximumWidth: root.fs * 34
                        horizontalAlignment: Text.AlignHCenter
                        color: root.muted
                        text: {
                            if (root.controller.permissionDenied) return root.t("banner.permission_body")
                            if (root.controller.linkStateCode === "protocol_mismatch") return root.t("status.protocol_mismatch_body")
                            if (root.controller.linkStateCode === "error") return root.t("status.error_body")
                            return root.controller.mouseSleeping ? root.t("status.sleeping_body") : root.t("status.no_device_body")
                        }
                    }
                    ActionButton {
                        visible: !root.controller.busy
                        Layout.alignment: Qt.AlignHCenter
                        primary: true
                        glyph: root.controller.permissionDenied ? "copy" : "refresh"
                        text: root.controller.permissionDenied ? root.t("action.copy_udev") : root.t("action.refresh")
                        onClicked: root.controller.permissionDenied ? root.controller.copyUdevCommand() : root.controller.refreshDevices()
                    }
                }

                DeviceBanner {
                    visible: root.showDevice && root.currentSection < 2
                    Layout.fillWidth: true
                    textSize: root.fs
                    dark: root.dark
                    name: root.currentSection === 0 ? root.controller.modelName || root.t("value.unknown") : ""
                    connection: root.t("conn." + root.controller.connectionCode)
                    status: root.t("status.online")
                    dpiLabel: root.t("field.sensitivity")
                    rateLabel: root.t("field.polling_rate")
                    dpi: root.dpiValue(root.controller.dpiStages.find(stage => stage.active))
                    rate: root.controller.pollingRateHz > 0 ? String(root.controller.pollingRateHz) : ""
                    rateUnit: root.t("value.hz")
                }

                GridLayout {
                    Layout.fillWidth: true
                    visible: root.showDevice && root.currentSection === 1
                    columns: pages.split ? 2 : 1
                    columnSpacing: root.gap
                    rowSpacing: root.gap
                    Panel {
                        heading: root.t("section.dpi_stages")
                        editDpi: !root.controller.readOnlyMode
                        glyph: "target"
                        Layout.preferredWidth: 0.87
                        Label {
                            visible: root.controller.dpiStages.length === 0
                            Layout.fillWidth: true
                            Layout.margins: 6
                            text: root.t("status.no_stages")
                            color: root.muted
                        }
                        Label {
                            visible: root.controller.readOnlyMode && root.controller.dpiStages.length > 0
                            Layout.fillWidth: true
                            Layout.margins: 6
                            text: root.t("dpi.unavailable")
                            color: root.muted
                            font.pixelSize: root.fs - 1
                        }
                        Repeater {
                            model: root.controller.dpiStages
                            delegate: Rectangle {
                                id: stage
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: Math.max(root.fs * 3.42, stageRow.implicitHeight + 10)
                                radius: 9
                                color: modelData.active ? root.tint : "transparent"
                                border.color: modelData.active ? root.accent : "transparent"
                                Accessible.role: Accessible.ListItem
                                Accessible.name: stageName.text + " " + stageValue.text
                                    + (modelData.active ? " " + root.t("value.active_stage") : "")
                                RowLayout {
                                    id: stageRow
                                    anchors.centerIn: parent
                                    width: parent.width - root.fs * 1.6
                                    spacing: 9
                                    Rectangle {
                                        implicitWidth: root.fs * 0.9
                                        implicitHeight: implicitWidth
                                        radius: width / 2
                                        color: stage.modelData.colorValid ? stage.modelData.color : "transparent"
                                        border.color: stage.modelData.colorValid ? (root.dark ? "#45ffffff" : "#33000000") : root.muted
                                        HoverHandler { id: swatchHover }
                                        Controls.ToolTip.visible: swatchHover.hovered
                                        Controls.ToolTip.text: stage.modelData.colorValid ? stage.modelData.color : root.t("value.unknown_color")
                                        Label {
                                            visible: !stage.modelData.colorValid
                                            anchors.centerIn: parent
                                            text: "?"
                                            font.pixelSize: root.fs - 5
                                            Accessible.name: root.t("value.unknown_color")
                                        }
                                    }
                                    Label {
                                        id: stageName
                                        Layout.fillWidth: true
                                        text: root.t("value.stage_prefix") + " " + (stage.modelData.index + 1)
                                        color: stage.modelData.active ? root.accent : root.muted
                                        font.weight: stage.modelData.active ? Font.DemiBold : Font.Normal
                                        font.pixelSize: root.fs - 1
                                    }
                                    Rectangle {
                                        visible: stage.modelData.active
                                        implicitWidth: root.fs + 3; implicitHeight: implicitWidth; radius: width / 2
                                        color: root.accent
                                        Glyph { anchors.centerIn: parent; name: "check"; size: root.fs; ink: root.surface }
                                    }
                                    Label {
                                        id: stageValue
                                        text: stage.modelData.valid ? root.dpiValue(stage.modelData) + " DPI" : root.t("value.unknown")
                                        Layout.maximumWidth: stageRow.width * 0.54
                                        horizontalAlignment: Text.AlignRight
                                        color: stage.modelData.active ? root.accent : root.ink
                                        font.weight: Font.DemiBold
                                    }
                                }
                            }
                        }
                    }
                    Panel {
                        heading: root.t("section.sensor")
                        glyph: "chip"
                        note: root.controller.sensorName
                        Detail { label: root.t("field.lod"); hint: "LOD"; value: root.controller.lodText }
                        Detail { label: root.t("field.debounce"); hint: "Debounce"; value: root.withUnit(root.controller.debounceMs, "ms") }
                        Detail {
                            label: root.t("field.sensor_mode")
                            value: {
                                const key = "mode." + root.controller.sensorModeCode
                                return root.t(key) === key ? "" : root.t(key)
                            }
                        }
                        Detail { label: root.t("field.motion_sync"); hint: "Motion Sync"; state: root.controller.motionSyncState }
                        Detail { label: root.t("field.ripple_control"); hint: "Ripple Control"; state: root.controller.rippleControlState }
                        Detail { label: root.t("field.angle_snapping"); hint: "Angle Snapping"; state: root.controller.angleSnappingState }
                    }
                }

                GridLayout {
                    visible: root.showDevice && root.currentSection === 0
                    Layout.fillWidth: true
                    columns: pages.split ? 2 : 1
                    columnSpacing: root.gap
                    rowSpacing: root.gap
                    Panel {
                        heading: root.t("section.device_info")
                        glyph: "mouse"
                        Detail { label: root.t("field.sensor"); value: root.controller.sensorName }
                        Detail { label: root.t("field.usb_ids"); value: root.controller.usbIds }
                        Detail { label: root.t("field.firmware"); value: root.controller.mouseFirmware }
                        Detail { label: root.t("field.receiver_firmware"); value: root.controller.receiverFirmware }
                        Detail { label: root.t("field.checksums"); value: root.controller.checksumSummary }
                    }
                    Panel {
                        heading: root.t("section.battery")
                        glyph: "battery"
                        BatteryGauge {}
                        Detail { label: root.t("field.battery_voltage"); value: root.withUnit(root.controller.batteryVoltageMv, "mv") }
                        Detail { label: root.t("field.sleep_timer"); value: root.withUnit(root.controller.sleepTimerSec, "seconds") }
                        Detail { label: root.t("field.long_range"); state: root.controller.longRangeState }
                    }
                }

                ColumnLayout {
                    visible: root.showDevice && root.currentSection === 2
                    Layout.fillWidth: true
                    spacing: root.gap
                    Panel {
                        heading: root.t("section.battery")
                        glyph: "battery"
                        note: root.withUnit(root.controller.batteryVoltageMv, "mv")
                        BatteryGauge {}
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: pages.split ? 2 : 1
                        columnSpacing: root.gap
                        rowSpacing: root.gap
                        Panel {
                            heading: root.t("section.power")
                            glyph: "bolt"
                            Detail { label: root.t("field.sleep_timer"); value: root.withUnit(root.controller.sleepTimerSec, "seconds") }
                            Detail {
                                label: root.t("field.peak_timeout")
                                value: root.controller.peakTimeoutState === 0 ? root.t("value.off")
                                    : root.controller.peakTimeoutState < 0 ? "" : root.withUnit(root.controller.peakTimeoutSec, "seconds")
                            }
                            Detail { label: root.t("field.long_range"); state: root.controller.longRangeState }
                        }
                        Panel {
                            heading: root.t("section.lighting")
                            glyph: "lamp"
                            Detail { label: root.t("field.dpi_led"); state: root.controller.dpiLedEnabledState }
                            Detail { label: root.t("field.led_off_delay"); value: root.withUnit(root.controller.ledOffDelaySec, "seconds") }
                            Detail { label: root.t("field.leds_off_moving"); state: root.controller.ledsOffMovingState }
                        }
                    }
                }

                GridLayout {
                    id: buttonGrid
                    visible: root.showDevice && root.currentSection === 3
                    Layout.fillWidth: true
                    columns: pages.split ? 2 : 1
                    columnSpacing: root.gap
                    rowSpacing: root.gap
                    property var hoveredButton: null
                    readonly property int hoveredSlot: hoveredButton ? hoveredButton.slot : -1
                    function updateHover(source, active) {
                        // A marker and its row share a slot. Their enter/leave events can arrive out of order.
                        if (active) hoveredButton = source
                        else if (hoveredButton === source) hoveredButton = null
                    }
                    Panel {
                        visible: root.controller.buttons.length > 0
                        heading: root.t("section.mapping")
                        glyph: "mouse"
                        Layout.preferredWidth: 0.7
                        ButtonDiagram {
                            Layout.fillWidth: true
                            textSize: root.fs
                            buttons: root.controller.buttons
                            ink: root.muted
                            underside: root.t("value.underside")
                            highlighted: buttonGrid.hoveredSlot
                            onHoverChanged: (source, active) => buttonGrid.updateHover(source, active)
                        }
                    }
                    Panel {
                        heading: root.t("section.buttons")
                        glyph: "sliders"
                        Repeater {
                            model: root.controller.buttons
                            delegate: Detail {
                                id: buttonRow
                                required property var modelData
                                readonly property int slot: modelData.index
                                number: slot + 1
                                highlight: buttonGrid.hoveredSlot === slot
                                label: root.t("btn.slot_" + slot)
                                value: modelData.valid ? root.buttonActionLabel(modelData.actionCode) : ""
                                HoverHandler { onHoveredChanged: buttonGrid.updateHover(buttonRow, hovered) }
                            }
                        }
                        Label { visible: root.controller.buttons.length === 0; text: root.t("value.unknown") }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: root.gap
                    visible: root.currentSection === 4
                    Panel {
                        heading: root.t("section.appearance")
                        glyph: "sliders"
                        Choices {
                            label: root.t("field.language")
                            prefix: "lang"
                            codes: ["system", "en", "ru"]
                            selection: root.controller.languagePreference
                            onChosen: code => root.controller.languagePreference = code
                        }
                        Choices {
                            visible: root.controller.themeSupported
                            label: root.t("field.theme")
                            prefix: "theme"
                            codes: ["system", "light", "dark"]
                            selection: root.controller.themePreference
                            onChosen: code => root.controller.themePreference = code
                        }
                    }
                    Panel {
                        heading: root.t("section.safety")
                        glyph: "lock"
                        Repeater {
                            model: 3
                            delegate: Label {
                                required property int index
                                text: root.t("safety.line" + (index + 1))
                                Layout.fillWidth: true
                                Layout.margins: 5
                                color: root.muted
                            }
                        }
                    }
                    Panel {
                        heading: root.t("section.usb")
                        glyph: "settings"
                        Label {
                            Layout.fillWidth: true
                            Layout.margins: 5
                            text: root.t("banner.permission_body")
                            color: root.muted
                        }
                        ActionButton {
                            Layout.margins: 5
                            Layout.topMargin: root.fs
                            text: root.t("action.copy_udev")
                            glyph: "copy"
                            onClicked: root.controller.copyUdevCommand()
                        }
                    }
                }
            }
        }
    }
    onCurrentSectionChanged: view.contentItem.contentY = 0
    Connections {
        target: root.controller
        function onStatusMessageChanged() {
            if (root.controller.statusMessage.length) view.contentItem.contentY = 0
        }
    }
}
