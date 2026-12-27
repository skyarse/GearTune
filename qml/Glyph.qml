import QtQuick
import QtQuick.Shapes

// All paths share a 24-unit grid so the stroke weight follows the icon size.
Item {
    id: icon
    required property string name
    property color ink: "white"
    property int size: 20
    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true
    // Keep shape paths clipped by the scroll viewport on the Qt software renderer.
    layer.enabled: GraphicsInfo.api === GraphicsInfo.Software

    Shape {
        width: 24
        height: 24
        scale: icon.size / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: icon.ink
            strokeWidth: 1.8
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: {
                    switch (icon.name) {
                    case "overview": return "M3 5Q3 3 5 3H8Q10 3 10 5V8Q10 10 8 10H5Q3 10 3 8ZM14 5Q14 3 16 3H19Q21 3 21 5V8Q21 10 19 10H16Q14 10 14 8ZM3 16Q3 14 5 14H8Q10 14 10 16V19Q10 21 8 21H5Q3 21 3 19ZM14 16Q14 14 16 14H19Q21 14 21 16V19Q21 21 19 21H16Q14 21 14 19Z"
                    case "target": return "M3.5 12a8.5 8.5 0 1 1 17 0a8.5 8.5 0 1 1 -17 0M12 1V6M12 18V23M1 12H6M18 12H23M10 12a2 2 0 1 0 4 0a2 2 0 1 0 -4 0"
                    case "bolt": return "M14 2L4 14H11L10 22L20 10H13Z"
                    case "mouse": return "M5 9a7 7 0 1 1 14 0v6a7 7 0 1 1 -14 0ZM12 6V10"
                    case "settings": return "M10 2h4l.7 2.5 1.9 1.1 2.6-.6 2 3.5-1.8 2v3l1.8 2-2 3.5-2.6-.6-1.9 1.1L14 22h-4l-.7-2.5-1.9-1.1-2.6.6-2-3.5 1.8-2v-3l-1.8-2 2-3.5 2.6.6 1.9-1.1ZM8.5 12a3.5 3.5 0 1 0 7 0a3.5 3.5 0 1 0 -7 0"
                    case "refresh": return "M20.5 9A9 9 0 0 0 4 7M21 3V9H15M3.5 15A9 9 0 0 0 20 17M3 21V15H9"
                    case "save": return "M12 3V15M7 10L12 15L17 10M3 15V19Q3 21 5 21H19Q21 21 21 19V15"
                    case "lock": return "M7 10V7a5 5 0 1 1 10 0V10M5 12Q5 10 7 10H17Q19 10 19 12V19Q19 21 17 21H7Q5 21 5 19ZM12 14V17"
                    case "info": return "M2.5 12a9.5 9.5 0 1 0 19 0a9.5 9.5 0 1 0 -19 0M12 11V16M12 7.5V7.7"
                    case "check": return "M5 12L10 17L19 7"
                    case "chip": return "M5 7Q5 5 7 5H17Q19 5 19 7V17Q19 19 17 19H7Q5 19 5 17ZM9 9H15V15H9ZM9 2V5M15 2V5M9 19V22M15 19V22M2 9H5M2 15H5M19 9H22M19 15H22"
                    case "battery": return "M2 8Q2 6 4 6H17Q19 6 19 8V16Q19 18 17 18H4Q2 18 2 16ZM22 10V14M6 10V14M10 10V14M14 10V14"
                    case "lamp": return "M9 17C9 14 5 13 5 9a7 7 0 1 1 14 0C19 13 15 14 15 17ZM10 21H14"
                    case "copy": return "M8 10Q8 8 10 8H19Q21 8 21 10V19Q21 21 19 21H10Q8 21 8 19ZM4 16Q3 16 3 14V5Q3 3 5 3H14Q16 3 16 4"
                    case "sliders": return "M3 7H6M12 7H21M6 7a3 3 0 1 0 6 0a3 3 0 1 0 -6 0M3 17H12M18 17H21M12 17a3 3 0 1 0 6 0a3 3 0 1 0 -6 0"
                    default: return ""
                    }
                }
            }
        }
    }
}
