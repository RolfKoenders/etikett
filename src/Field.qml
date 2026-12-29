import QtQuick
import QtQuick.Templates as T

T.TextField {
    id: control
    property string glyph
    implicitWidth: 200
    implicitHeight: Ui.control
    leftPadding: glyph ? 32 : 10
    rightPadding: 10
    verticalAlignment: TextInput.AlignVCenter
    color: Ui.text
    selectionColor: Ui.accent
    selectedTextColor: Ui.accentInk
    placeholderTextColor: Ui.dim
    font.family: Ui.mono
    font.pixelSize: Ui.size
    selectByMouse: true
    background: Rectangle {
        radius: Ui.corner
        color: Ui.field
        border.color: control.activeFocus ? Ui.accent : "transparent"
        Glyph { x: 10; anchors.verticalCenter: parent.verticalCenter; name: control.glyph; color: Ui.dim; size: 14 }
    }
    Txt {
        x: control.leftPadding
        width: control.width - control.leftPadding - control.rightPadding
        height: control.height
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        visible: !control.text && !control.preeditText
        text: control.placeholderText
        color: Ui.dim
    }
}
