pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

Controls.Popup {
    id: editor
    required property var ui
    readonly property int fs: ui.fs
    property var original: []
    property int count: 0
    property int active: -1
    property bool reviewing: false
    readonly property var draft: {
        const levels = []
        for (let i = 0; i < count; ++i) {
            const row = rows.itemAt(i) as DpiRow
            if (!row) return []
            levels.push({x: row.xDpi, y: row.yDpi})
        }
        return levels
    }
    readonly property bool valid: active >= 0 && active < count && draft.length === count
        && draft.every(level => inRange(level.x) && inRange(level.y))
    readonly property bool changed: valid && (count !== ui.controller.dpiStages.length
        || active !== ui.controller.activeDpiStage
        || draft.some((level, i) => level.x !== original[i].x || level.y !== original[i].y))

    // A double click on Review must never confirm a hardware write.
    Timer {
        id: confirmDelay
        interval: Application.styleHints.mouseDoubleClickInterval
    }

    function inRange(dpi) {
        return dpi >= 50 && dpi <= 30000 && dpi % 50 === 0
    }

    function begin() {
        if (ui.controller.busy || ui.controller.readOnlyMode) return
        original = ui.controller.dpiSlots()
        count = ui.controller.dpiStages.length
        active = ui.controller.activeDpiStage
        reviewing = false
        open()
    }

    function selectCount(n) {
        count = n
        active = Math.min(active, n - 1)
    }

    parent: Controls.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(ui.width - 32, Math.max(484, fs * 34))
    height: Math.min(ui.height - 30, body.implicitHeight + 2 * padding)
    padding: Math.round(fs * 1.4)
    modal: true
    focus: true
    closePolicy: Controls.Popup.CloseOnEscape
    onClosed: {
        count = 0
        original = []
    }
    background: Rectangle {
        color: editor.ui.surface
        radius: editor.fs
        border.color: editor.ui.line
    }
    Controls.Overlay.modal: Rectangle { color: "#880b1021" }

    component Caption: Text {
        font.pixelSize: editor.fs - 1
        color: editor.ui.ink
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }

    component Choice: Controls.AbstractButton {
        id: button
        property bool selected: false
        property bool primary: false
        implicitHeight: Math.max(32, editor.fs * 2.45)
        implicitWidth: Math.max(implicitHeight, contentItem.implicitWidth + editor.fs * 2)
        hoverEnabled: true
        opacity: enabled ? 1 : 0.45
        contentItem: Caption {
            text: button.text
            color: button.primary ? "white" : button.selected ? editor.ui.accent : editor.ui.ink
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 8
            color: button.primary ? (button.hovered ? "#344ed1" : "#405ce5")
                : button.selected ? editor.ui.tint : button.hovered ? editor.ui.color : editor.ui.surface
            border.width: button.visualFocus ? 2 : 1
            border.color: button.visualFocus ? editor.ui.ink : button.selected ? editor.ui.accent
                : button.primary ? "transparent" : editor.ui.line
        }
    }

    component ValueField: Rectangle {
        id: field
        required property int initial
        required property string label
        readonly property int value: Number(input.text)
        implicitHeight: Math.max(32, editor.fs * 2.45)
        implicitWidth: editor.fs * 6
        radius: 8
        color: editor.ui.surface
        border.color: !editor.inRange(value) ? "#da495c" : input.activeFocus ? editor.ui.accent : editor.ui.line
        border.width: input.activeFocus ? 2 : 1
        TextInput {
            id: input
            anchors.fill: parent
            verticalAlignment: TextInput.AlignVCenter
            horizontalAlignment: TextInput.AlignHCenter
            text: String(field.initial)
            font.pixelSize: editor.fs
            font.weight: Font.DemiBold
            color: editor.ui.ink
            selectionColor: editor.ui.accent
            selectedTextColor: editor.ui.surface
            selectByMouse: true
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /[0-9]{0,5}/ }
            Accessible.name: field.label
            onActiveFocusChanged: if (activeFocus) selectAll()
            Keys.onUpPressed: field.adjust(50)
            Keys.onDownPressed: field.adjust(-50)
        }
        function adjust(delta) {
            input.text = String(Math.max(50, Math.min(30000, value + delta)))
        }
    }

    component DpiRow: Rectangle {
        id: level
        required property int index
        required property var modelData
        readonly property bool split: modelData.x !== modelData.y
        readonly property int xDpi: horizontal.value
        readonly property int yDpi: split ? vertical.value : xDpi
        readonly property string title: editor.ui.t("value.stage_prefix") + " " + (index + 1)
        readonly property bool current: index === editor.active
        Layout.fillWidth: true
        implicitHeight: Math.max(44, editor.fs * 3.2)
        visible: index < editor.count
        radius: 9
        color: current ? editor.ui.tint : "transparent"
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 6
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                RowLayout {
                    anchors.fill: parent
                    spacing: 9
                    Rectangle {
                        implicitWidth: editor.fs + 3; implicitHeight: implicitWidth; radius: width / 2
                        color: level.current ? editor.ui.accent : editor.ui.surface
                        border.color: level.current || pick.hovered ? editor.ui.accent : editor.ui.muted
                        Glyph {
                            visible: level.current
                            anchors.centerIn: parent
                            name: "check"; size: editor.fs; ink: editor.ui.surface
                        }
                    }
                    Caption {
                        Layout.fillWidth: true
                        text: level.title
                        font.weight: level.current ? Font.DemiBold : Font.Normal
                        color: level.current || pick.hovered ? editor.ui.accent : editor.ui.ink
                    }
                }
                Controls.AbstractButton {
                    id: pick
                    anchors.fill: parent
                    visible: !editor.reviewing
                    hoverEnabled: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: level.title + " · " + editor.ui.t("value.active_stage")
                    Accessible.checked: level.current
                    onClicked: editor.active = level.index
                    background: Rectangle { radius: 6; color: "transparent"; border.color: pick.visualFocus ? editor.ui.accent : "transparent" }
                }
            }
            Choice {
                visible: !editor.reviewing && !level.split
                Layout.preferredWidth: implicitHeight
                text: "−"
                Accessible.name: level.title + " −50 DPI"
                enabled: horizontal.value > 50
                onClicked: horizontal.adjust(-50)
            }
            Caption { visible: !editor.reviewing && level.split; text: "X" }
            ValueField {
                id: horizontal
                visible: !editor.reviewing
                initial: level.modelData.x
                label: level.title + (level.split ? " X DPI" : " DPI")
            }
            Caption { visible: !editor.reviewing && level.split; text: "Y" }
            ValueField {
                id: vertical
                visible: !editor.reviewing && level.split
                initial: level.modelData.y
                label: level.title + " Y DPI"
            }
            Choice {
                visible: !editor.reviewing && !level.split
                Layout.preferredWidth: implicitHeight
                text: "+"
                Accessible.name: level.title + " +50 DPI"
                enabled: horizontal.value < 30000
                onClicked: horizontal.adjust(50)
            }
            Caption {
                visible: editor.reviewing
                text: (level.xDpi === level.yDpi ? level.xDpi : level.xDpi + " × " + level.yDpi) + " DPI"
                font.weight: Font.DemiBold
            }
        }
    }

    contentItem: ColumnLayout {
        id: body
        spacing: editor.fs
        Caption {
            Layout.fillWidth: true
            text: editor.ui.t(editor.reviewing ? "dpi.review" : "dpi.title")
            font.bold: true
            font.pixelSize: editor.fs * 1.35
        }
        Caption {
            Layout.fillWidth: true
            text: editor.ui.controller.modelName + "  ·  " + (editor.reviewing
                ? editor.ui.t("dpi.confirm").arg(editor.active + 1).arg(editor.count) : editor.ui.t("dpi.range"))
            color: editor.ui.muted
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !editor.reviewing
            spacing: 5
            Caption { Layout.fillWidth: true; text: editor.ui.t("dpi.count") }
            Repeater {
                model: editor.original.length
                delegate: Choice {
                    required property int index
                    text: String(index + 1)
                    Layout.preferredWidth: implicitHeight
                    selected: editor.count === index + 1
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: selected
                    Accessible.name: editor.ui.t("dpi.count") + " " + text
                    onClicked: editor.selectCount(index + 1)
                }
            }
        }
        Controls.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: editor.fs * 3
            Layout.preferredHeight: list.implicitHeight
            contentHeight: list.implicitHeight
            contentWidth: availableWidth
            clip: true
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            ColumnLayout {
                id: list
                width: scroll.availableWidth
                spacing: 4
                Repeater {
                    id: rows
                    model: editor.original
                    delegate: DpiRow {}
                }
            }
        }
        Caption {
            Layout.fillWidth: true
            color: editor.valid ? editor.ui.muted : (editor.ui.dark ? "#ffa9b2" : "#b21c36")
            text: editor.ui.t(!editor.valid ? "dpi.invalid" : editor.reviewing ? "dpi.history" : "dpi.choose_active")
        }
        RowLayout {
            Layout.fillWidth: true
            Choice {
                text: editor.ui.t(editor.reviewing ? "dpi.back" : "dpi.cancel")
                onClicked: {
                    if (editor.reviewing) editor.reviewing = false
                    else editor.close()
                }
            }
            Item { Layout.fillWidth: true }
            Choice {
                enabled: editor.changed && !editor.ui.controller.busy && !editor.ui.controller.readOnlyMode
                    && (!editor.reviewing || !confirmDelay.running)
                primary: true
                text: editor.ui.t(editor.reviewing ? "dpi.write" : "dpi.next")
                onClicked: {
                    if (!editor.reviewing) {
                        confirmDelay.restart()
                        editor.reviewing = true
                        scroll.contentItem.contentY = 0
                        return
                    }
                    const active = editor.active
                    const stages = editor.draft
                    editor.close()
                    editor.ui.controller.applyDpi(active, stages)
                }
            }
        }
    }
}
