import QtQuick
import QtQuick.Shapes

Shape {
    id: shape
    property color color: Ui.dim
    ShapePath {
        strokeColor: shape.color
        strokeWidth: 1
        strokeStyle: ShapePath.DashLine
        dashPattern: [4, 4]
        fillColor: "transparent"
        startX: 0; startY: 0
        PathLine { x: shape.width; y: 0 }
        PathLine { x: shape.width; y: shape.height }
        PathLine { x: 0; y: shape.height }
        PathLine { x: 0; y: 0 }
    }
}
