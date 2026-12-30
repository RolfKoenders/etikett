import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: sheet
    title: qsTr("Symbols")
    signal picked(string name)
    property var groups: []
    property int group: -1
    onAboutToShow: { search.text = ""; groups = etikett.symbolGroups(); show(-1) }

    // Those of a group, or all of them that have the words.
    function show(which) {
        group = which
        grid.model = which < 0 ? etikett.symbols(search.text, translator.language) : groups[which].symbols
        grid.currentIndex = 0
        grid.positionViewAtBeginning()
    }
    onOpened: search.forceActiveFocus()

    function choose() {
        if (grid.count > 0) {
            const name = grid.model[grid.currentIndex]
            etikett.symbolUsed(name)
            picked(name)
            close()
        }
    }

    Field {
        id: search
        objectName: "symbolSearch"
        Layout.fillWidth: true
        glyph: "search"
        placeholderText: qsTr("Search 2,200 symbols: plug, cat, winter")
        onTextEdited: sheet.show(-1)
        onAccepted: sheet.choose()
        Keys.onPressed: event => {
            const step = { [Qt.Key_Left]: -1, [Qt.Key_Right]: 1, [Qt.Key_Up]: -grid.columns, [Qt.Key_Down]: grid.columns }[event.key]
            // Left and right move the cursor while there is a word to move it in.
            if (!step || (Math.abs(step) === 1 && text && cursorPosition < text.length))
                return
            grid.currentIndex = Math.max(0, Math.min(grid.count - 1, grid.currentIndex + step))
            event.accepted = true
        }
    }
    Flow {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 4
        Chip { text: qsTr("All"); checked: sheet.group < 0; onClicked: { search.text = ""; sheet.show(-1) } }
        Repeater {
            model: sheet.groups
            Chip {
                required property int index
                required property var modelData
                objectName: "symbolGroup" + index
                text: modelData.name
                checked: sheet.group === index
                onClicked: { search.text = ""; sheet.show(index) }
            }
        }
    }
    GridView {
        id: grid
        objectName: "symbolGrid"
        readonly property int columns: 11
        Layout.preferredWidth: columns * 54
        Layout.preferredHeight: Math.min(54 * 6, sheet.parent ? sheet.parent.height - 300 : 378)
        clip: true
        cellWidth: 54
        cellHeight: 54
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: cell
            required property int index
            required property string modelData
            width: 50; height: 50
            radius: Ui.corner
            color: GridView.isCurrentItem ? Ui.soft : hover.hovered ? Ui.hover : "transparent"
            border.color: Ui.accent
            border.width: GridView.isCurrentItem ? 1 : 0
            Glyph { anchors.centerIn: parent; name: cell.modelData; size: 24 }
            HoverHandler { id: hover }
            TapHandler { onTapped: { grid.currentIndex = cell.index; sheet.choose() } }
        }
        Txt { anchors.centerIn: parent; visible: grid.count === 0; text: qsTr("No symbol by that name"); color: Ui.dim }
    }
    Txt {
        text: ((grid.model || [])[grid.currentIndex] || " ").replace(/-/g, " ")
        color: Ui.dim
        font.pixelSize: 12
    }
}
