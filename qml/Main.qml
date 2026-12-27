import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.ApplicationWindow {
    id: root

    width: 960
    height: 680
    minimumWidth: 680
    minimumHeight: 500
    title: t("app.title")

    property int currentSection: 0

    function t(key) {
        // Touch localeRevision so every binding updates live when language changes.
        void appController.localeRevision
        return appController.trKey(key)
    }

    function triLabel(state) {
        if (state === 1) return t("value.on")
        if (state === 0) return t("value.off")
        return t("value.unknown")
    }

    function buttonActionLabel(code) {
        if (!code) return t("value.unknown")
        const key = "btn.act." + code
        const translated = t(key)
        return translated === key ? code : translated
    }

    MessageDialog {
        id: confirmReport
        text: t("status.backup_unavailable")
        informativeText: t("dialog.report_warning")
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
        onAccepted: appController.exportDiagnosticJson(selectedFile, reportOnly)
    }

    globalDrawer: Kirigami.GlobalDrawer {
        modal: false
        collapsible: false
        width: 220
        title: t("app.title")
        titleIcon: "input-mouse"

        actions: [
            Kirigami.Action {
                text: t("nav.overview")
                icon.name: "computer"
                checked: root.currentSection === 0
                checkable: true
                onTriggered: root.currentSection = 0
            },
            Kirigami.Action {
                text: t("nav.performance")
                icon.name: "preferences-desktop-mouse"
                checked: root.currentSection === 1
                checkable: true
                onTriggered: root.currentSection = 1
            },
            Kirigami.Action {
                text: t("nav.power")
                icon.name: "battery"
                checked: root.currentSection === 2
                checkable: true
                onTriggered: root.currentSection = 2
            },
            Kirigami.Action {
                text: t("nav.buttons")
                icon.name: "input-mouse"
                checked: root.currentSection === 3
                checkable: true
                onTriggered: root.currentSection = 3
            },
            Kirigami.Action {
                separator: true
            },
            Kirigami.Action {
                text: t("nav.settings")
                icon.name: "configure"
                checked: root.currentSection === 4
                checkable: true
                onTriggered: root.currentSection = 4
            }
        ]
    }

    pageStack.initialPage: Kirigami.ScrollablePage {
        title: {
            if (root.currentSection === 0) return t("nav.overview")
            if (root.currentSection === 1) return t("nav.performance")
            if (root.currentSection === 2) return t("nav.power")
            if (root.currentSection === 3) return t("nav.buttons")
            return t("nav.settings")
        }

        actions: [
            Kirigami.Action {
                text: t("action.refresh")
                icon.name: "view-refresh"
                enabled: !appController.busy
                onTriggered: appController.refreshDevices()
            },
            Kirigami.Action {
                text: appController.backupComplete ? t("action.export_backup") : t("action.export_report")
                icon.name: "document-save"
                enabled: !appController.busy
                onTriggered: {
                    if (appController.backupComplete) exportDialog.chooseFile(false)
                    else confirmReport.open()
                }
            }
        ]

        ColumnLayout {
            width: parent.width
            spacing: Kirigami.Units.largeSpacing

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: true
                type: Kirigami.MessageType.Information
                text: t("banner.readonly_title") + " — " + t("banner.readonly_body")
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: !appController.busy && appController.permissionDenied
                type: Kirigami.MessageType.Warning
                text: t("banner.permission_title") + ": " + t("banner.permission_body")
                actions: [
                    Kirigami.Action {
                        text: t("action.copy_udev")
                        icon.name: "edit-copy"
                        onTriggered: appController.copyUdevCommand()
                    }
                ]
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: !appController.busy && appController.warningKey.length > 0
                type: Kirigami.MessageType.Warning
                text: t(appController.warningKey)
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: appController.statusMessage.length > 0
                type: appController.statusError ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
                text: appController.statusMessage
            }

            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: appController.busy
                running: appController.busy
            }

            // Empty / Sleeping state placeholder for device tabs
            Kirigami.PlaceholderMessage {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: root.currentSection < 4 && !appController.busy && !appController.deviceOnline && !appController.permissionDenied
                icon.name: appController.mouseSleeping ? "system-suspend" : "input-mouse"
                text: {
                    if (appController.linkStateCode === "protocol_mismatch") return t("status.protocol_mismatch")
                    if (appController.linkStateCode === "error") return t("status.error")
                    return appController.mouseSleeping ? t("status.sleeping_title") : t("status.no_device_title")
                }
                explanation: {
                    if (appController.linkStateCode === "protocol_mismatch") return t("status.protocol_mismatch_body")
                    if (appController.linkStateCode === "error") return t("status.error_body")
                    return appController.mouseSleeping ? t("status.sleeping_body") : t("status.no_device_body")
                }
                helpfulAction: Kirigami.Action {
                    text: t("action.refresh")
                    icon.name: "view-refresh"
                    onTriggered: appController.refreshDevices()
                }
            }

            // ===== SECTION 0: OVERVIEW =====
            Kirigami.FormLayout {
                Layout.fillWidth: true
                visible: root.currentSection === 0 && !appController.busy && appController.deviceOnline

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.device_info")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.model") + ":"
                    text: appController.modelName || t("value.unknown")
                    font.bold: true
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.sensor") + ":"
                    text: appController.sensorName || t("value.unknown")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.connection") + ":"
                    text: t("conn." + appController.connectionCode)
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.usb_ids") + ":"
                    text: appController.usbIds
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.firmware") + ":"
                    text: appController.mouseFirmware || t("value.unknown")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.receiver_firmware") + ":"
                    text: appController.receiverFirmware || t("value.unknown")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.checksums") + ":"
                    text: appController.checksumSummary || t("value.unknown")
                }

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.battery")
                }
                RowLayout {
                    Kirigami.FormData.label: t("field.battery_level") + ":"
                    spacing: Kirigami.Units.smallSpacing
                    Controls.ProgressBar {
                        from: 0
                        to: 100
                        value: appController.batteryKnown ? appController.batteryPercent : 0
                        implicitWidth: 160
                    }
                    Controls.Label {
                        text: appController.batteryKnown ? (appController.batteryPercent + "%") : t("value.unknown")
                    }
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.battery_state") + ":"
                    text: appController.batteryChargingState >= 0
                          ? (appController.batteryChargingState === 1 ? t("value.charging") : t("value.discharging"))
                          : t("value.unknown")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.battery_voltage") + ":"
                    text: appController.batteryVoltageMv > 0
                          ? (appController.batteryVoltageMv + " " + t("value.mv"))
                          : t("value.unknown")
                }
            }

            // ===== SECTION 1: PERFORMANCE & DPI =====
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                visible: root.currentSection === 1 && !appController.busy && appController.deviceOnline

                Kirigami.FormLayout {
                    Layout.fillWidth: true

                    Kirigami.Separator {
                        Kirigami.FormData.isSection: true
                        Kirigami.FormData.label: t("section.sensor")
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.polling_rate") + ":"
                        text: appController.pollingRateHz > 0
                              ? (appController.pollingRateHz + " " + t("value.hz"))
                              : t("value.unknown")
                        font.bold: true
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.lod") + ":"
                        text: appController.lodText || t("value.unknown")
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.debounce") + ":"
                        text: appController.debounceMs >= 0
                              ? (appController.debounceMs + " " + t("value.ms"))
                              : t("value.unknown")
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.motion_sync") + ":"
                        text: root.triLabel(appController.motionSyncState)
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.ripple_control") + ":"
                        text: root.triLabel(appController.rippleControlState)
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.angle_snapping") + ":"
                        text: root.triLabel(appController.angleSnappingState)
                    }
                    Controls.Label {
                        Kirigami.FormData.label: t("field.sensor_mode") + ":"
                        text: {
                            const key = "mode." + appController.sensorModeCode
                            const label = t(key)
                            return label === key ? t("value.unknown") : label
                        }
                    }
                }

                Kirigami.Heading {
                    level: 3
                    text: t("section.dpi_stages")
                }

                Controls.Label {
                    visible: appController.dpiStages.length === 0
                    text: t("value.unknown")
                }

                Repeater {
                    model: appController.dpiStages
                    delegate: Kirigami.AbstractCard {
                        Layout.fillWidth: true
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Rectangle {
                                width: 16
                                height: 16
                                radius: 8
                                visible: modelData.colorValid
                                color: modelData.color
                                border.color: Kirigami.Theme.textColor
                                border.width: 1
                            }
                            Controls.Label {
                                visible: !modelData.colorValid
                                text: t("value.unknown_color")
                            }
                            Controls.Label {
                                text: t("value.stage_prefix") + " " + (modelData.index + 1)
                                font.bold: modelData.active
                            }
                            Controls.Label {
                                text: {
                                    if (!modelData.valid) return t("value.unknown")
                                    return modelData.xDpi === modelData.yDpi
                                        ? (modelData.xDpi + " DPI")
                                        : (modelData.xDpi + " × " + modelData.yDpi + " DPI")
                                }
                                Layout.fillWidth: true
                            }
                            Controls.Label {
                                visible: modelData.active
                                text: t("value.active_stage")
                                color: Kirigami.Theme.positiveTextColor
                                font.bold: true
                            }
                        }
                    }
                }
            }

            // ===== SECTION 2: POWER & LIGHTING =====
            Kirigami.FormLayout {
                Layout.fillWidth: true
                visible: root.currentSection === 2 && !appController.busy && appController.deviceOnline

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.power")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.sleep_timer") + ":"
                    text: appController.sleepTimerSec >= 0
                          ? (appController.sleepTimerSec + " " + t("value.seconds"))
                          : t("value.unknown")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.peak_timeout") + ":"
                    text: {
                        if (appController.peakTimeoutState === 0) return t("value.off")
                        if (appController.peakTimeoutState < 0 || appController.peakTimeoutSec < 0) return t("value.unknown")
                        return appController.peakTimeoutSec + " " + t("value.seconds")
                    }
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.long_range") + ":"
                    text: root.triLabel(appController.longRangeState)
                }

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.lighting")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.dpi_led") + ":"
                    text: root.triLabel(appController.dpiLedEnabledState)
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.led_off_delay") + ":"
                    text: appController.ledOffDelaySec >= 0
                          ? (appController.ledOffDelaySec + " " + t("value.seconds"))
                          : t("value.unknown")
                }
                Controls.Label {
                    Kirigami.FormData.label: t("field.leds_off_moving") + ":"
                    text: root.triLabel(appController.ledsOffMovingState)
                }
            }

            // ===== SECTION 3: BUTTONS =====
            Kirigami.FormLayout {
                Layout.fillWidth: true
                visible: root.currentSection === 3 && !appController.busy && appController.deviceOnline

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.buttons")
                }

                Repeater {
                    model: appController.buttons
                    delegate: Controls.Label {
                        Kirigami.FormData.label: t("btn.slot_" + modelData.index) + ":"
                        text: modelData.valid ? root.buttonActionLabel(modelData.actionCode) : t("value.unknown")
                    }
                }
                Controls.Label {
                    visible: appController.buttons.length === 0
                    text: t("value.unknown")
                }
            }

            // ===== SECTION 4: SETTINGS =====
            Kirigami.FormLayout {
                Layout.fillWidth: true
                visible: root.currentSection === 4

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.appearance")
                }

                Controls.ComboBox {
                    Kirigami.FormData.label: t("field.language") + ":"
                    model: [
                        { code: "system", label: t("lang.system") },
                        { code: "en", label: t("lang.en") },
                        { code: "ru", label: t("lang.ru") }
                    ]
                    textRole: "label"
                    currentIndex: {
                        if (appController.languagePreference === "en") return 1
                        if (appController.languagePreference === "ru") return 2
                        return 0
                    }
                    onActivated: function(idx) {
                        appController.languagePreference = model[idx].code
                    }
                }

                Controls.ComboBox {
                    Kirigami.FormData.label: t("field.theme") + ":"
                    visible: appController.themeSupported
                    model: [
                        { code: "system", label: t("theme.system") },
                        { code: "light", label: t("theme.light") },
                        { code: "dark", label: t("theme.dark") }
                    ]
                    textRole: "label"
                    currentIndex: {
                        if (appController.themePreference === "light") return 1
                        if (appController.themePreference === "dark") return 2
                        return 0
                    }
                    onActivated: function(idx) {
                        appController.themePreference = model[idx].code
                    }
                }

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: t("section.safety")
                }

                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: "• " + t("safety.line1") + "\n• " + t("safety.line2") + "\n• " + t("safety.line3")
                }

                Controls.Button {
                    text: t("action.copy_udev")
                    icon.name: "edit-copy"
                    onClicked: appController.copyUdevCommand()
                }
            }
        }
    }
}
