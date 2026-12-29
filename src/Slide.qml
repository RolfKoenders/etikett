import QtQuick
import QtQuick.Templates as T

T.Slider {
    id: control
    property string name
    Accessible.name: name
    focusPolicy: Qt.TabFocus
    implicitHeight: 24
    implicitWidth: 120
    background: Rectangle {
        y: (control.height - height) / 2
        width: control.width
        height: 4
        radius: Math.min(2, Ui.radius)
        color: Ui.hover
        Rectangle {
            // From zero, which can be in the middle.
            readonly property real zero: Math.max(0, -control.from / (control.to - control.from))
            x: Math.min(zero, control.visualPosition) * parent.width
            width: Math.abs(control.visualPosition - zero) * parent.width
            height: parent.height
            radius: parent.radius
            color: Ui.accent
        }
    }
    handle: Rectangle {
        x: control.visualPosition * (control.width - width)
        y: (control.height - height) / 2
        width: 12; height: 16
        radius: Ui.corner
        color: control.pressed || control.hovered ? Ui.accent : Ui.text
        border.width: control.visualFocus ? 2 : 0
        border.color: Ui.accent
    }
}
