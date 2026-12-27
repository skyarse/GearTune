pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: diagram
    required property int textSize
    required property var buttons
    required property string underside
    required property color ink
    required property int highlighted
    signal hoverChanged(int slot, bool active)

    implicitHeight: textSize * 20.5
    readonly property bool hasBottom: buttons.some(button => button.index === 5)

    component Marker: Rectangle {
        id: pin
        required property int slot
        width: diagram.textSize * 1.8
        height: width
        radius: width / 2
        color: diagram.highlighted === slot ? "#192346" : "#405ce5"
        scale: diagram.highlighted === slot ? 1.16 : 1
        border.color: "white"
        border.width: 2
        HoverHandler { onHoveredChanged: diagram.hoverChanged(pin.slot, hovered) }
        Text {
            anchors.centerIn: parent
            text: pin.slot + 1
            color: "white"
            font.pixelSize: diagram.textSize - 1
            font.bold: true
        }
    }

    Image {
        id: mouse
        anchors.horizontalCenter: parent.horizontalCenter
        height: parent.height * (diagram.hasBottom ? 0.84 : 0.94)
        width: height * 170 / 260
        source: "art/mouse.svg"
        sourceSize: Qt.size(510, 780)
        mipmap: true
        // Positions on the top view. The sixth button is on the underside.
        readonly property var points: [Qt.point(0.28, 0.19), Qt.point(0.72, 0.19),
            Qt.point(0.5, 0.19), Qt.point(0.08, 0.46), Qt.point(0.08, 0.33)]
        Repeater {
            model: diagram.buttons
            delegate: Marker {
                required property var modelData
                slot: modelData.index
                visible: slot >= 0 && slot < mouse.points.length
                x: visible ? mouse.width * mouse.points[slot].x - width / 2 : 0
                y: visible ? mouse.height * mouse.points[slot].y - height / 2 : 0
            }
        }
    }
    Row {
        visible: diagram.hasBottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        spacing: 6
        Marker { slot: 5 }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: diagram.underside
            font.pixelSize: diagram.textSize - 1
            color: diagram.ink
        }
    }
}
