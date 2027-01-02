import QtQuick
import QtQuick.Layouts

Sheet {
    title: qsTr("Shortcuts")
    id: sheet
    // Narrower when the window is, as half of a screen.
    readonly property real described: Math.max(150, Math.min(252, ((parent ? parent.width : 860) - 72 - 40 - 2 * 120) / 2))
    GridLayout {
        columns: 2
        columnSpacing: 40
        rowSpacing: 5
        flow: GridLayout.TopToBottom
        rows: 20
        Repeater {
            model: [
                ["T", qsTr("Text")], ["C", qsTr("QR code")], ["Shift+C", qsTr("Barcode")], ["I", qsTr("Picture")], ["Y", qsTr("Symbol")], ["S", qsTr("Frame")], ["L", qsTr("Line")],
                ["Enter", qsTr("Edit what is selected")], ["Tab", qsTr("Select the next thing")], ["Ctrl+A", qsTr("Select everything")],
                ["← ↑ ↓ →", qsTr("Nudge, with Shift 1 mm")], ["R", qsTr("Turn")], ["F", qsTr("Fill the label")], ["X", qsTr("White on black")], ["K", qsTr("Lock in place")], ["[  ]", qsTr("Backward and forward")],
                ["Space", qsTr("Print")], ["O", qsTr("Library")], ["N", qsTr("New label")], ["P", qsTr("Printer")], ["G", qsTr("Show every dot")], ["PgUp PgDn", qsTr("Walk through a batch")],
                ["Ctrl+Z", qsTr("Undo")], ["Ctrl+Shift+Z", qsTr("Redo")], ["Ctrl+C X V", qsTr("Copy, cut and paste")], ["Ctrl+D", qsTr("Duplicate")], ["Delete", qsTr("Delete")],
                ["Shift+drag", qsTr("Drag in a straight line")], ["Alt+drag", qsTr("Drag a copy")], ["Ctrl+drag", qsTr("Drag without snapping")],
                ["Ctrl+wheel", qsTr("Zoom, also with Ctrl and + or -")], ["Ctrl+0", qsTr("See the whole label")], ["Ctrl+E", qsTr("Export a picture")], ["Ctrl+B I", qsTr("Bold and italic")], ["?", qsTr("Show or hide the shortcuts")], ["Q", qsTr("Quit")],
                ["Ctrl+Space", qsTr("Select in the library")], ["Ctrl+Shift+P", qsTr("Print a whole set")], ["Ctrl+B", qsTr("Favorite in the library")], ["F2", qsTr("Rename in the library")]
            ]
            RowLayout {
                required property var modelData
                spacing: 16
                Txt { Layout.preferredWidth: 104; text: parent.modelData[0]; color: Ui.accent; font.bold: true }
                Txt { Layout.preferredWidth: sheet.described; text: parent.modelData[1]; elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10 }
            }
        }
    }
}
