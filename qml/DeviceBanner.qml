pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: banner
    required property int textSize
    required property bool dark
    property string name
    property string connection
    property string status
    property string dpi
    property string rate
    property string rateUnit
    property string dpiLabel
    property string rateLabel
    readonly property bool overview: name.length > 0
    readonly property bool showArt: width >= 38 * textSize && (overview || dpi.length < 9 || width >= 50 * textSize)
    readonly property int pad: Math.round(textSize * 1.8)
    implicitHeight: Math.max(10.7 * textSize, details.implicitHeight + 2 * textSize)
    radius: textSize
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0; color: banner.dark ? "#233c98" : "#254bc2" }
        GradientStop { position: 0.6; color: banner.dark ? "#3345c3" : "#4167f4" }
        GradientStop { position: 1; color: banner.dark ? "#4833a6" : "#7657e9" }
    }
    Image {
        anchors.right: parent.right
        height: parent.height
        width: Math.min(height * 2.6, parent.width * 0.55)
        source: "art/signal.svg"
        sourceSize: Qt.size(1040, 400)
        opacity: banner.showArt ? 0.85 : 0.35
    }
    Item {
        visible: banner.showArt
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * 0.29
        height: parent.height
        Repeater {
            model: 3
            Rectangle {
                required property int index
                anchors.centerIn: parent
                width: parent.height * (0.62 + index * 0.17)
                height: width
                radius: width / 2
                color: "#0affffff"
                border.color: "#38ffffff"
            }
        }
        Image {
            anchors.centerIn: parent
            width: height * 170 / 260
            height: parent.height * 0.875
            rotation: 28
            source: "art/mouse.svg"
            sourceSize: Qt.size(510, 780)
            mipmap: true
        }
    }
    component Caption: Text {
        font.pixelSize: banner.textSize
        font.weight: Font.Medium
        color: "#eef3ff"
        textFormat: Text.PlainText
    }
    component Metric: ColumnLayout {
        id: metric
        required property string label
        required property string value
        required property string unit
        spacing: 5
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.minimumWidth: 0
        Caption {
            Layout.fillWidth: true
            text: metric.label
            wrapMode: Text.Wrap
        }
        RowLayout {
            spacing: 6
            Layout.fillWidth: true
            Caption {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumWidth: implicitWidth
                Layout.alignment: Qt.AlignBaseline
                text: metric.value || "—"
                font.pixelSize: Math.round(2.4 * banner.textSize)
                minimumPixelSize: banner.textSize
                fontSizeMode: Text.HorizontalFit
                font.bold: true
                color: "white"
            }
            Caption {
                visible: metric.value.length > 0
                Layout.alignment: Qt.AlignBaseline
                text: metric.unit
                font.pixelSize: Math.round(banner.textSize * 1.2)
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
        }
    }
    ColumnLayout {
        id: details
        anchors.left: parent.left
        anchors.leftMargin: banner.pad
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * (banner.showArt ? 0.72 : 1) - 2 * banner.pad
        spacing: 6
        RowLayout {
            visible: banner.overview
            spacing: 7
            Rectangle { implicitWidth: 9; implicitHeight: 9; radius: 5; color: "#69f4c3" }
            Caption { text: banner.status }
        }
        Caption {
            visible: banner.overview
            Layout.fillWidth: true
            text: banner.name
            font.pixelSize: banner.textSize * 1.95
            font.bold: true
            color: "white"
            wrapMode: Text.Wrap
        }
        Caption { visible: banner.overview; text: banner.connection }
        RowLayout {
            visible: !banner.overview
            Layout.fillWidth: true
            spacing: banner.pad
            Metric { label: banner.dpiLabel; value: banner.dpi; unit: "DPI" }
            Rectangle { implicitWidth: 1; implicitHeight: banner.textSize * 3.8; color: "#55ffffff" }
            Metric { label: banner.rateLabel; value: banner.rate; unit: banner.rateUnit }
        }
    }
}
