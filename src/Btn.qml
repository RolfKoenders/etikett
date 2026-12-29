import QtQuick
import QtQuick.Templates as T

// A button with a symbol, a word, or both. `primary` is the one thing to do.
T.Button {
    id: control
    property string glyph
    property bool primary: false
    property bool danger: false
    property bool quiet: false
    property string hint: ""
    property string keys: ""
    property int glyphSize: 16

    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    implicitHeight: Ui.control
    implicitWidth: Math.max(implicitHeight, contentItem.implicitWidth + leftPadding + rightPadding)
    leftPadding: text ? 12 : 0
    rightPadding: leftPadding
    opacity: enabled ? 1 : 0.38
    Accessible.name: text || hint

    readonly property color ink: primary ? Ui.accentInk : checked ? Ui.accent : danger && hovered ? Ui.bad : Ui.text

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.glyph !== ""
                name: control.glyph
                color: control.ink
                size: control.glyphSize
            }
            Txt {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.text !== ""
                text: control.text
                color: control.ink
                font.bold: control.primary
            }
        }
    }
    background: Rectangle {
        radius: Ui.corner
        color: control.primary ? (control.down ? Qt.darker(Ui.accent, 1.15) : control.hovered ? Qt.lighter(Ui.accent, 1.07) : Ui.accent)
             : control.checked ? Ui.soft
             : control.down || control.hovered ? Ui.hover
             : control.quiet ? "transparent" : Ui.field
        border.width: control.visualFocus ? 2 : control.checked ? 1 : 0
        border.color: control.visualFocus && control.primary ? Ui.text : Ui.accent
        Behavior on color { ColorAnimation { duration: 90 } }
    }
    Tip { visible: control.hovered && control.hint !== ""; text: control.hint; keys: control.keys }
}
