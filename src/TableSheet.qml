import QtQuick
import QtQuick.Layouts

Sheet {
    id: sheet
    title: qsTr("List or table")
    property bool wrong: false
    // Whether the first line holds names. As it looks, until the user says so.
    property var chosen: undefined
    readonly property bool names: chosen ?? editor.startsWithNames(table.text)
    onAboutToShow: show(editor.tableText(), false)
    onOpened: table.area.forceActiveFocus()
    // A file was read: show what is in it.
    function show(text, failed) {
        table.text = text
        chosen = text ? !editor.isList : undefined
        wrong = failed
    }

    function done() {
        if (!table.text.trim())
            editor.clearTable()
        else if (!editor.setTable(table.text, names)) {
            wrong = true
            return
        }
        close()
    }

    Txt {
        Layout.preferredWidth: 560
        wrapMode: Text.Wrap
        color: Ui.dim
        text: qsTr("Paste a list with a label on every line, or a table from a spreadsheet. You can also type one, with commas between the columns.")
    }
    Area {
        id: table
        Layout.fillWidth: true
        implicitHeight: 220
        placeholder: qsTr("Salt\nPepper\nPaprika")
        onEdited: text => {
            sheet.wrong = false
            if (!text.trim())
                sheet.chosen = undefined
        }
    }
    RowLayout {
        spacing: 12
        Txt { text: qsTr("The first line is") }
        Segments {
            objectName: "firstLine"
            value: sheet.names
            options: [{ value: false, text: qsTr("A label") }, { value: true, text: qsTr("Names of columns") }]
            onPicked: value => { sheet.chosen = value; sheet.wrong = false }
        }
    }
    Txt {
        Layout.preferredWidth: 560
        wrapMode: Text.Wrap
        color: Ui.dim
        text: sheet.names ? qsTr("Write a name in curly braces on the label, and every label gets its own.")
            : qsTr("Every line becomes a label. Write {1} on the label where the line goes.")
    }
    Txt { visible: sheet.wrong; text: qsTr("This needs a row with names and at least one row below it"); color: Ui.bad }
    RowLayout {
        Btn { glyph: "folder-open"; text: qsTr("Open a file"); onClicked: files.open("table", "table") }
        Item { Layout.fillWidth: true }
        Btn { primary: true; text: sheet.names ? qsTr("Use this table") : qsTr("Use this list"); onClicked: sheet.done() }
    }
}
