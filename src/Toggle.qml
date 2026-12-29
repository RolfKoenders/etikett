import QtQuick
import QtQuick.Templates as T

T.Switch {
    id: control
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    implicitHeight: 28
    implicitWidth: contentItem.implicitWidth + 48
    opacity: enabled ? 1 : 0.38
    indicator: Rectangle {
        x: control.mirrored ? 0 : control.width - width
        anchors.verticalCenter: parent.verticalCenter
        width: 34; height: 18
        radius: Math.min(9, Ui.radius * 2)
        color: control.checked ? Ui.accent : Ui.hover
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? Ui.text : control.checked ? Ui.accent : Ui.strong
        Rectangle {
            x: control.checked ? parent.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            width: 10; height: 10
            radius: Math.min(5, Ui.radius * 2)
            color: control.checked ? Ui.accentInk : Ui.text
            Behavior on x { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
        }
        Behavior on color { ColorAnimation { duration: 110 } }
    }
    contentItem: Txt {
        text: control.text
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.mirrored ? 44 : 0
        rightPadding: control.mirrored ? 0 : 44
        elide: Text.ElideRight
    }
}
