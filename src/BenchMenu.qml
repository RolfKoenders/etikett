import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T

T.Menu {
    id: contextual
    signal edit()
    signal paste()
    readonly property bool some: editor.selectedCount > 0

    implicitWidth: 240
    implicitHeight: contentHeight + 12
    padding: 6
    margins: 6
    background: Rectangle { color: Ui.bg; border.color: Ui.strong; radius: Ui.radius }
    contentItem: ListView {
        implicitHeight: contentHeight
        model: contextual.contentModel
        interactive: false
        currentIndex: contextual.currentIndex
    }
    component Entry: T.MenuItem {
        id: entry
        property string glyph
        property string keys
        width: 228
        implicitHeight: 30
        opacity: enabled ? 1 : 0.4
        contentItem: Item {
            Glyph { x: 8; anchors.verticalCenter: parent.verticalCenter; name: entry.glyph; size: 14; color: Ui.dim }
            Txt { x: 32; anchors.verticalCenter: parent.verticalCenter; text: entry.text; font.pixelSize: 12 }
            Txt { anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: entry.keys; font.pixelSize: 10; color: Ui.dim }
        }
        background: Rectangle { radius: Ui.corner; color: entry.highlighted ? Ui.hover : "transparent" }
    }
    Entry { glyph: "pencil"; text: qsTr("Edit"); keys: "Enter"; enabled: editor.selectedCount === 1; onTriggered: contextual.edit() }
    Entry { glyph: "copy"; text: qsTr("Copy"); keys: "Ctrl+C"; enabled: contextual.some; onTriggered: editor.copy() }
    Entry { glyph: "clipboard-paste"; text: qsTr("Paste"); keys: "Ctrl+V"; onTriggered: contextual.paste() }
    Entry { glyph: "copy-plus"; text: qsTr("Duplicate"); keys: "Ctrl+D"; enabled: contextual.some; onTriggered: editor.duplicateSelection() }
    Entry { glyph: "rotate-cw"; text: qsTr("Turn"); keys: "R"; enabled: contextual.some; onTriggered: editor.rotate() }
    Entry { glyph: "maximize"; text: qsTr("Fill the label"); keys: "F"; enabled: contextual.some; onTriggered: editor.fillLabel() }
    Entry { glyph: "contrast"; text: qsTr("White on black"); keys: "X"; enabled: contextual.some; onTriggered: editor.toggle("invert") }
    Entry { glyph: editor.current.locked ? "lock-open" : "lock"; text: editor.current.locked ? qsTr("Unlock") : qsTr("Lock in place"); keys: "K"; enabled: contextual.some; onTriggered: editor.toggle("locked") }
    Entry { glyph: "bring-to-front"; text: qsTr("Forward"); keys: "]"; enabled: editor.selectedCount === 1; onTriggered: editor.restack(1) }
    Entry { glyph: "send-to-back"; text: qsTr("Backward"); keys: "["; enabled: editor.selectedCount === 1; onTriggered: editor.restack(-1) }
    Entry { glyph: "trash"; text: qsTr("Delete"); keys: "Del"; enabled: contextual.some; onTriggered: editor.removeSelection() }
}
