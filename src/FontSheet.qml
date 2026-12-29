import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: sheet
    title: qsTr("Font")
    property var all: []
    readonly property string sample: (editor.current.text || "").split("\n")[0] || "Aa Bb 123"
    onAboutToShow: {
        if (!all.length)
            all = [""].concat(etikett.fonts())
        search.text = ""
        list.model = all
        list.currentIndex = Math.max(0, all.indexOf(editor.current.font || ""))
        search.forceActiveFocus()
    }
    // Only once it has its height does it know what is in view.
    onOpened: { list.forceLayout(); list.positionViewAtIndex(list.currentIndex, ListView.Center) }

    function choose() {
        if (list.count > 0)
            editor.set("font", list.model[list.currentIndex])
    }

    Field {
        id: search
        Layout.fillWidth: true
        glyph: "search"
        placeholderText: qsTr("Search")
        onTextEdited: { list.model = sheet.all.filter(f => f.toLowerCase().includes(text.toLowerCase())); list.currentIndex = 0 }
        onAccepted: { sheet.choose(); sheet.close() }
        // The label shows each font as one walks past it.
        Keys.onUpPressed: { list.decrementCurrentIndex(); sheet.choose() }
        Keys.onDownPressed: { list.incrementCurrentIndex(); sheet.choose() }
    }
    ListView {
        id: list
        Layout.preferredWidth: 460
        Layout.preferredHeight: Math.min(420, sheet.parent ? sheet.parent.height - 180 : 420)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: row
            required property int index
            required property string modelData
            width: ListView.view.width
            height: 46
            radius: Ui.corner
            color: ListView.isCurrentItem ? Ui.soft : hover.hovered ? Ui.hover : "transparent"
            Txt { x: 12; y: 5; text: row.modelData || qsTr("Standard font"); font.pixelSize: 10; color: Ui.dim }
            Text {
                x: 12; y: 18
                width: parent.width - 24
                height: 24
                clip: true
                text: sheet.sample
                textFormat: Text.PlainText
                font.family: row.modelData || Ui.mono
                font.pixelSize: 18
                font.bold: !!editor.current.bold
                color: Ui.text
                elide: Text.ElideRight
            }
            HoverHandler { id: hover }
            TapHandler { onTapped: { list.currentIndex = row.index; sheet.choose() } onDoubleTapped: sheet.close() }
        }
    }
}
