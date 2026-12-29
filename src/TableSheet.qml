import QtQuick
import QtQuick.Layouts

Sheet {
    id: sheet
    title: qsTr("Table")
    property bool wrong: false
    onAboutToShow: { table.text = editor.tableText(); wrong = false }
    onOpened: table.area.forceActiveFocus()
    // A file was read: show what is in it.
    function show(text) { table.text = text; wrong = text === "" }

    function done() {
        if (!table.text.trim())
            editor.clearTable()
        else if (!editor.setTable(table.text)) {
            wrong = true
            return
        }
        close()
    }

    Txt {
        Layout.preferredWidth: 560
        wrapMode: Text.Wrap
        color: Ui.dim
        text: qsTr("Paste from a spreadsheet, or type with commas. The first row names the columns: write a name in curly braces on the label and every label gets its own.")
    }
    Area {
        id: table
        Layout.fillWidth: true
        implicitHeight: 220
        placeholder: qsTr("Name, Desk\nAnna, 12\nBob, 14")
        onEdited: sheet.wrong = false
    }
    Txt { visible: sheet.wrong; text: qsTr("This needs a row with names and at least one row below it"); color: Ui.bad }
    RowLayout {
        Btn { glyph: "folder-open"; text: qsTr("Open a CSV file"); onClicked: files.open("table", "table") }
        Item { Layout.fillWidth: true }
        Btn { primary: true; text: qsTr("Use this table"); onClicked: sheet.done() }
    }
}
