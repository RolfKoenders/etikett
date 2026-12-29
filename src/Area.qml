import QtQuick
import QtQuick.Templates as T

// Several lines of text. `edited` is only the user's typing, so that a value
// set from outside doesn't come back as a change.
T.ScrollView {
    id: control
    property alias text: area.text
    property alias area: area
    property string placeholder
    signal edited(string text)

    implicitHeight: 84
    clip: true
    contentWidth: availableWidth
    background: Rectangle {
        radius: Ui.corner
        color: Ui.field
        border.color: area.activeFocus ? Ui.accent : "transparent"
    }
    T.TextArea {
        id: area
        padding: 10
        color: Ui.text
        selectionColor: Ui.accent
        selectedTextColor: Ui.accentInk
        font.family: Ui.mono
        font.pixelSize: Ui.size
        wrapMode: TextEdit.Wrap
        selectByMouse: true
        // Out of the text rather than a tab in it. What comes next depends on
        // what is shown by then.
        Keys.onTabPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
        Keys.onBacktabPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
        onTextEdited: control.edited(text)
        Txt {
            x: 10; y: 10
            width: parent.width - 20
            visible: !area.text && !area.preeditText
            text: control.placeholder
            color: Ui.dim
            wrapMode: Text.Wrap
        }
    }
}
