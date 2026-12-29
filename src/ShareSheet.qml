import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One's own labels in one file, for someone else to add to their library.
Sheet {
    id: sheet
    title: qsTr("Share labels")
    // What the library shows, so a search has already made a choice.
    property var labels: []
    property var offered: []
    property var left: []
    readonly property var chosen: offered.filter(l => !left.includes(l.id))
    contentWidth: 420

    onAboutToShow: {
        offered = labels
        left = []
        nameField.text = ""
        nameField.forceActiveFocus()
    }
    function flip(id) { left = left.includes(id) ? left.filter(l => l !== id) : left.concat([id]) }
    function go() {
        if (nameField.text.trim() && chosen.length)
            files.save("label", "set", nameField.text.trim().replace(/[\/\n]/g, "-") + ".etikett")
    }
    function save(url) {
        const saved = library.share(chosen.map(l => l.id), nameField.text, url)
        if (saved)
            close()
        return saved
    }

    Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; color: Ui.dim; text: qsTr("They go into one file. Whoever opens it with Etikett gets them as a group in the library.") }
    Field { id: nameField; objectName: "setName"; Layout.fillWidth: true; glyph: "layers"; maximumLength: 60; placeholderText: qsTr("Name of the set, such as Spice jars"); onAccepted: sheet.go() }
    RowLayout {
        Layout.fillWidth: true
        Txt { Layout.fillWidth: true; text: qsTr("%Ln labels", "", sheet.chosen.length); color: Ui.dim }
        Btn { quiet: true; implicitHeight: 24; leftPadding: 8; text: sheet.left.length ? qsTr("Select all") : qsTr("Select none"); onClicked: sheet.left = sheet.left.length ? [] : sheet.offered.map(l => l.id) }
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 220)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sheet.offered
        ScrollBar.vertical: ScrollBar { policy: list.contentHeight > list.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        delegate: Btn {
            id: row
            required property var modelData
            readonly property bool taken: !sheet.left.includes(modelData.id)
            width: list.width
            implicitHeight: 30
            quiet: true
            Accessible.name: modelData.name || qsTr("Untitled")
            Accessible.checkable: true
            Accessible.checked: taken
            onClicked: sheet.flip(modelData.id)
            contentItem: RowLayout {
                spacing: 10
                Glyph { Layout.leftMargin: 8; name: row.taken ? "square-check" : "square"; size: 15; color: row.taken ? Ui.accent : Ui.dim }
                Txt { Layout.fillWidth: true; text: row.modelData.name || qsTr("Untitled"); elide: Text.ElideRight; color: row.taken ? Ui.text : Ui.dim }
                Txt { visible: row.taken && row.modelData.password; text: qsTr("Wi-Fi password"); font.pixelSize: Ui.small; color: Ui.bad }
                Txt { visible: row.taken && row.modelData.rows > 0; Layout.rightMargin: 12; text: qsTr("Table with %Ln rows", "", row.modelData.rows); font.pixelSize: Ui.small; color: Ui.bad }
                Item { implicitWidth: 2 }
            }
        }
    }
    RowLayout {
        objectName: "shareWarning"
        Layout.fillWidth: true
        visible: sheet.chosen.some(l => l.password || l.rows > 0)
        spacing: 10
        Glyph { name: "triangle-exclamation-point"; size: 15; color: Ui.bad }
        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; text: qsTr("Whoever gets the file can read the passwords and tables in it.") }
    }
    Btn {
        objectName: "shareNow"
        Layout.fillWidth: true
        implicitHeight: 40
        primary: true
        enabled: nameField.text.trim() !== "" && sheet.chosen.length > 0
        glyph: "share-2"
        text: qsTr("Save the file")
        onClicked: sheet.go()
    }
}
