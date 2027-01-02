import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Every label kept, and starting points for new ones.
Rectangle {
    id: page
    color: Ui.bg
    signal closed()
    // A new label was begun from a template, and is there to be filled in.
    signal begun()
    signal share()
    // subject: what the cards are together, when that has a name.
    signal toPrint(var cards, string subject)
    signal pickPrinter()
    property alias hushed: bars.hushed
    readonly property string wanted: search.text.trim().toLowerCase()
    // Everything, only one's own labels, one group of templates, or one set.
    property string filter: ""
    readonly property string own: "*"
    readonly property string gone: "-"
    // A set goes by its id, since it may be called what a group is called.
    readonly property var groups: {
        const all = []
        for (const t of library.templates)
            if (!all.some(g => g.key === (t.set || t.group)))
                all.push({ key: t.set || t.group, text: t.group, set: t.set || "" })
        return all
    }
    readonly property var labels: filter && filter !== own ? [] : library.labels.filter(l => (l.name || "").toLowerCase().includes(wanted))
    readonly property var deleted: filter && filter !== gone ? [] : library.deleted.filter(l => (l.name || "").toLowerCase().includes(wanted))
    readonly property var templates: filter === own || filter === gone ? []
        : library.templates.filter(t => (!filter || (t.set || t.group) === filter) && (t.name + " " + t.group).toLowerCase().includes(wanted))
    // The labels and then each group, with where its cards start.
    readonly property var sections: {
        const all = labels.length ? [{ title: qsTr("Your labels"), from: 0, items: labels, own: true, gone: false, set: "" }] : []
        let from = labels.length
        for (const group of groups) {
            const items = templates.filter(t => (t.set || t.group) === group.key)
            if (items.length)
                all.push({ title: group.text, from: from, items: items, own: false, gone: false, set: group.set })
            from += items.length
        }
        if (deleted.length)
            all.push({ title: qsTr("Recently deleted"), from: from, items: deleted, own: false, gone: true, set: "" })
        return all
    }
    readonly property int count: labels.length + templates.length + deleted.length
    property int current: 0
    // The labels selected to be printed, by key, also those a search hides.
    property var picks: []
    readonly property var picked: picks.length ? library.labels.concat(library.templates).filter(c => picks.includes(keyOf(c))) : []
    readonly property bool busy: printer.state === "printing" || printer.waiting
    // Says so for a moment.
    property bool finished: false
    onFinishedChanged: if (finished) finishedTimer.restart()
    Timer { id: finishedTimer; interval: 4500; onTriggered: page.finished = false }
    function keyOf(card) { return card.id ? "label/" + card.id : (card.set || "") + "/" + card.index }
    function flip(card) {
        const key = keyOf(card)
        picks = picks.includes(key) ? picks.filter(k => k !== key) : picks.concat([key])
    }
    function cardAt(index) { return index < labels.length ? labels[index] : templates[index - labels.length] }
    function printCards(cards, subject) {
        if (busy || !cards.length)
            return
        finished = false
        toPrint(cards, subject || (cards.length === 1 ? cards[0].name || qsTr("Untitled") : ""))
    }
    // All of it, whatever a search leaves in view.
    function printSet(id) {
        const cards = library.templates.filter(t => t.set === id)
        if (cards.length)
            printCards(cards, cards[0].group)
    }
    // What needs other paper stays selected.
    function printed(cards, later) {
        const done = cards.map(keyOf), rest = later.map(keyOf)
        picks = picks.filter(k => !done.includes(k) && !rest.includes(k)).concat(rest)
    }
    Connections {
        target: printer
        enabled: page.visible
        function onFinished() { page.noted = false; page.back = ""; page.finished = true }
    }
    // Deleting asks nothing, so it says what happened and how to take it back.
    property bool noted: false
    // The label that was put back, until something else happens.
    property string back: ""
    Connections {
        target: library
        function onChanged() {
            page.noted = page.noted && library.canRestore
            if (page.filter === page.gone && !library.deleted.length)
                page.filter = ""
        }
    }
    function remove(id) {
        library.remove(id)
        back = ""
        finished = false
        noted = library.canRestore
    }
    function removeSet(id) {
        filter = ""
        library.removeSet(id)
        back = ""
        finished = false
        noted = library.canRestore
    }
    function putBack(label) {
        noted = false
        finished = false
        back = library.putBack(label.id) ? label.name || qsTr("Untitled") : ""
    }
    readonly property int across: Math.max(2, Math.floor((width - 64 + 16) / 236))
    readonly property real cardWidth: Math.floor((width - 64 - (across - 1) * 16) / across)

    function show() {
        library.refresh()
        back = ""
        finished = false
        picks = []
        search.text = ""
        filter = ""
        current = 0
        flick.contentY = 0
        search.forceActiveFocus()
    }
    function takeFocus() { search.forceActiveFocus() }
    function pick(index) {
        if (index >= labels.length + templates.length && index < count)
            return putBack(deleted[index - labels.length - templates.length])
        // Opening one now would lose the others.
        if (picked.length && index < count)
            return flip(cardAt(index))
        const own = index < labels.length
        if (own)
            library.open(labels[index].id)
        else if (index < count)
            use(templates[index - labels.length])
        else
            return
        closed()
        if (!own)
            begun()
    }
    function use(template) {
        if (template.set)
            library.useFromSet(template.set, template.index)
        else
            library.useTemplate(template.index)
    }
    // The card above or below, in whichever group that is.
    function step(rows) {
        const here = sections.findIndex(s => current >= s.from && current < s.from + s.items.length)
        if (here < 0)
            return
        const at = current - sections[here].from, column = at % across, last = sections[here].items.length - 1
        const row = Math.floor(at / across) + rows
        if (row >= 0 && row <= Math.floor(last / across))
            current = sections[here].from + Math.min(last, row * across + column)
        else if (sections[here + rows]) {
            const next = sections[here + rows], end = next.items.length - 1
            current = next.from + Math.min(end, (rows > 0 ? 0 : Math.floor(end / across) * across) + column)
        }
    }
    function reveal(card) {
        const top = card.mapToItem(all, 0, 0).y
        if (top - 40 < flick.contentY)
            flick.contentY = Math.max(0, top - 40)
        else if (top + card.height + 24 > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, top + card.height + 24 - flick.height)
    }
    onWantedChanged: current = 0
    onFilterChanged: { current = 0; flick.contentY = 0 }
    onCountChanged: current = Math.max(0, Math.min(current, count - 1))

    Keys.onEscapePressed: picked.length ? picks = [] : closed()
    Keys.onPressed: event => {
        const ctrl = event.modifiers & Qt.ControlModifier
        const mine = current < labels.length ? labels[current].id : ""
        // Within a word, these keys are for the word.
        const inWord = search.activeFocus && (search.selectedText !== "" || search.cursorPosition < search.length)
        const side = Qt.application.layoutDirection === Qt.RightToLeft ? -1 : 1
        if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            step(event.key === Qt.Key_Up ? -1 : 1)
        else if ((event.key === Qt.Key_Left || event.key === Qt.Key_Right) && !(search.activeFocus && search.text))
            current = Math.max(0, Math.min(count - 1, current + (event.key === Qt.Key_Left ? -side : side)))
        else if (event.key === Qt.Key_Delete && mine && !inWord)
            remove(mine)
        else if (event.key === Qt.Key_D && ctrl && mine)
            library.duplicate(mine)
        else if (event.key === Qt.Key_P && ctrl && event.modifiers & Qt.ShiftModifier)
            printSet((sections.find(s => current >= s.from && current < s.from + s.items.length) || {}).set || "")
        else if (event.key === Qt.Key_P && ctrl)
            printCards(picked.length ? picked : cardAt(current) ? [cardAt(current)] : [])
        else if ((event.key === Qt.Key_Space && ctrl || event.key === Qt.Key_Insert) && cardAt(current))
            flip(cardAt(current))
        else if (event.key === Qt.Key_Z && ctrl && library.canRestore && !search.text)
            library.restore()
        else
            return
        event.accepted = true
    }

    // Clicks and scrolling stay on this page.
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: {} }

    component Card: Item {
        id: card
        property int place
        property var info
        property string picture
        property bool own: false
        property bool gone: false
        readonly property bool chosen: page.current === place
        readonly property bool taken: !gone && page.picks.includes(page.keyOf(info))
        onChosenChanged: if (chosen && page.visible) page.reveal(card)
        width: page.cardWidth
        height: Math.round(width * 0.56) + 34
        Accessible.role: Accessible.Button
        Accessible.name: info.name || qsTr("Untitled")
        Accessible.checkable: page.picked.length > 0 && !gone
        Accessible.checked: taken
        Accessible.onPressAction: page.pick(place)
        Rectangle {
            id: frame
            width: parent.width
            height: parent.height - 34
            radius: Ui.radius
            color: hover.hovered || card.chosen ? Ui.hover : Ui.panel
            border.color: card.chosen ? Ui.accent : Ui.line
            border.width: card.chosen ? 2 : 1
            Image {
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, (parent.height - 28) * card.info.length / card.info.width)
                height: width * card.info.width / card.info.length
                source: card.picture
                asynchronous: true
                smooth: true
                mipmap: true
                opacity: status === Image.Ready ? card.gone && !hover.hovered ? 0.5 : 1 : 0
                Behavior on opacity { NumberAnimation { duration: 120 } }
            }
            Btn {
                objectName: "selectCard"
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 6
                visible: !card.gone && (hover.hovered || page.picked.length > 0)
                checked: card.taken
                glyph: card.taken ? "square-check" : "square"
                hint: qsTr("Select")
                keys: "Ctrl+Space"
                focusPolicy: Qt.NoFocus
                onClicked: { page.current = card.place; page.flip(card.info) }
            }
            // A button that is off lets a click through, and the card would take it.
            MouseArea { anchors.fill: buttons; visible: buttons.visible }
            Row {
                id: buttons
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 6
                spacing: 4
                visible: !card.gone && hover.hovered
                Btn { objectName: "printCard"; glyph: "printer"; hint: qsTr("Print"); keys: "Ctrl+P"; enabled: !page.busy; focusPolicy: Qt.NoFocus; onClicked: page.printCards([card.info]) }
                Btn { visible: card.own; glyph: "copy"; hint: qsTr("Duplicate"); keys: "Ctrl+D"; focusPolicy: Qt.NoFocus; onClicked: library.duplicate(card.info.id) }
                Btn { visible: card.own; danger: true; glyph: "trash"; hint: qsTr("Move to the trash"); keys: "Del"; focusPolicy: Qt.NoFocus; onClicked: page.remove(card.info.id) }
            }
            Btn {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 6
                visible: card.gone && (hover.hovered || card.chosen)
                glyph: "undo-2"
                text: qsTr("Put back")
                focusPolicy: Qt.NoFocus
                onClicked: page.putBack(card.info)
            }
        }
        RowLayout {
            anchors.top: frame.bottom
            anchors.topMargin: 6
            width: parent.width
            Txt { Layout.fillWidth: true; text: card.info.name || qsTr("Untitled"); elide: Text.ElideRight; font.pixelSize: 12 }
            Txt { text: card.info.length + "×" + card.info.width; color: Ui.dim; font.pixelSize: Ui.small }
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { acceptedModifiers: Qt.NoModifier; onTapped: page.pick(card.place) }
        TapHandler { acceptedModifiers: Qt.ControlModifier; enabled: !card.gone; onTapped: { page.current = card.place; page.flip(card.info) } }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 32
            Layout.topMargin: 20
            Layout.bottomMargin: 12
            spacing: 12
            Txt { text: qsTr("Library"); font.pixelSize: 20; font.bold: true }
            Item { Layout.fillWidth: true }
            Field {
                id: search
                objectName: "librarySearch"
                Layout.fillWidth: true
                Layout.maximumWidth: 280
                glyph: "search"
                placeholderText: qsTr("Search")
                onAccepted: page.pick(page.current)
                // The page gets its keys before the field makes something of them.
                Keys.forwardTo: page
            }
            Btn { objectName: "stopPrint"; visible: page.busy; glyph: "square"; glyphSize: 12; text: printer.waiting ? qsTr("Cancel") : qsTr("Stop, %1 of %2").arg(printer.done).arg(printer.total); hint: printer.waiting ? "" : qsTr("Stops after this label"); focusPolicy: Qt.NoFocus; onClicked: printer.cancel() }
            Btn { objectName: "share"; visible: library.labels.length > 0; enabled: page.labels.length > 0; glyph: "share-2"; text: page.width < 860 ? "" : qsTr("Share"); hint: qsTr("Put your labels in one file, for someone else"); onClicked: page.share() }
            Btn { glyph: "folder-open"; text: page.width < 860 ? "" : qsTr("Import"); hint: qsTr("Labels and sets from a file"); onClicked: files.open("label", "import") }
            Btn { primary: true; glyph: "plus"; text: qsTr("New label"); onClicked: { library.save(); editor.newLabel(); page.closed() } }
            Btn { quiet: true; glyph: "x"; hint: qsTr("Close"); keys: "Esc"; onClicked: page.closed() }
        }
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 32
            Layout.rightMargin: 32
            Layout.bottomMargin: 14
            spacing: 6
            Repeater {
                model: [{ key: "", text: qsTr("All") }].concat(library.labels.length ? [{ key: page.own, text: qsTr("Your labels") }] : [], page.groups,
                    library.deleted.length ? [{ key: page.gone, text: qsTr("Recently deleted") }] : [])
                Chip {
                    required property int index
                    required property var modelData
                    objectName: "libraryGroup" + index
                    text: modelData.text
                    checked: page.filter === modelData.key
                    onClicked: { page.filter = modelData.key; search.forceActiveFocus() }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Ui.line }
        PrintBars { id: bars; Layout.fillWidth: true; onPickPrinter: page.pickPrinter() }
        Flickable {
            id: flick
            objectName: "libraryCards"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: all.implicitHeight + 48 + (removed.visible ? removed.height + 16 : 0)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Column {
                id: all
                x: 32
                y: 16
                width: parent.width - 64
                spacing: 12
                Repeater {
                    model: page.sections
                    Column {
                        id: section
                        required property var modelData
                        width: parent.width
                        spacing: 10
                        bottomPadding: 10
                        Row {
                            width: parent.width
                            height: 20
                            spacing: 8
                            Glyph { visible: section.modelData.gone; anchors.verticalCenter: parent.verticalCenter; name: "trash"; size: 13; color: Ui.dim }
                            Glyph { visible: section.modelData.set !== ""; anchors.verticalCenter: parent.verticalCenter; name: "layers"; size: 13; color: Ui.dim }
                            Txt { width: Math.min(implicitWidth, parent.width - 100); anchors.verticalCenter: parent.verticalCenter; text: section.modelData.title; color: Ui.dim; elide: Text.ElideRight }
                            Btn { objectName: section.modelData.set ? "printSet" : ""; visible: section.modelData.set !== ""; enabled: !page.busy; implicitHeight: 24; anchors.verticalCenter: parent.verticalCenter; quiet: true; glyph: "printer"; glyphSize: 13; hint: qsTr("Print the whole set"); keys: "Ctrl+Shift+P"; focusPolicy: Qt.NoFocus; onClicked: page.printSet(section.modelData.set) }
                            Btn { objectName: section.modelData.set ? "removeSet" : ""; visible: section.modelData.set !== ""; implicitHeight: 24; anchors.verticalCenter: parent.verticalCenter; quiet: true; danger: true; glyph: "trash"; glyphSize: 13; hint: qsTr("Remove this set"); focusPolicy: Qt.NoFocus; onClicked: page.removeSet(section.modelData.set) }
                            Txt { visible: section.modelData.gone; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Until you empty the trash"); color: Ui.dim; font.pixelSize: Ui.small }
                        }
                        Flow {
                            width: parent.width
                            spacing: 16
                            Repeater {
                                model: section.modelData.items
                                Card {
                                    required property int index
                                    required property var modelData
                                    place: section.modelData.from + index
                                    info: modelData
                                    own: section.modelData.own
                                    gone: section.modelData.gone
                                    picture: own ? "image://etikett/label/" + modelData.id + "?" + modelData.stamp
                                                 : gone ? "image://etikett/deleted/" + encodeURIComponent(modelData.id) + "?" + modelData.stamp
                                                 : modelData.set ? "image://etikett/set/" + modelData.set + "/" + modelData.index + "?" + modelData.stamp
                                                 : "image://etikett/template/" + modelData.index + "?" + translator.language
                                }
                            }
                        }
                    }
                }
                Txt { visible: page.count === 0; text: page.filter === page.own && !page.wanted ? qsTr("Your labels appear here by themselves") : qsTr("Nothing by that name"); color: Ui.dim }
            }
        }
        Rectangle {
            id: selection
            objectName: "selectionBar"
            Layout.fillWidth: true
            visible: page.picked.length > 0
            implicitHeight: 56
            color: Ui.soft
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 32
                anchors.rightMargin: 32
                spacing: 12
                Glyph { name: "square-check"; color: Ui.accent }
                Txt { objectName: "selectionText"; Layout.fillWidth: true; text: qsTr("%Ln labels selected", "", page.picked.length); elide: Text.ElideRight }
                Btn { objectName: "selectNone"; quiet: true; text: qsTr("Select none"); hint: qsTr("Select none"); keys: "Esc"; focusPolicy: Qt.NoFocus; onClicked: page.picks = [] }
                Btn { objectName: "printSelected"; primary: true; enabled: !page.busy; glyph: "printer"; text: qsTr("Print"); hint: qsTr("Print what is selected"); keys: "Ctrl+P"; focusPolicy: Qt.NoFocus; onClicked: page.printCards(page.picked) }
            }
        }
    }

    Rectangle {
        id: removed
        objectName: "removedNote"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 20 + (selection.visible ? selection.height : 0)
        visible: page.noted || page.back !== "" || page.finished
        width: Math.min(parent.width - 64, removedRow.implicitWidth + 24)
        height: 48
        radius: Ui.radius
        color: Ui.bg
        border.color: Ui.strong
        // What lies under it isn't clicked through it.
        MouseArea { anchors.fill: parent; hoverEnabled: true }
        RowLayout {
            id: removedRow
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 8
            spacing: 12
            Glyph { name: page.noted ? "trash" : "check"; color: Ui.dim }
            Txt { objectName: "removedText"; Layout.fillWidth: true; text: page.noted ? qsTr("“%1” is in the trash").arg(library.removedName || qsTr("Untitled")) : page.back ? qsTr("“%1” is back in your labels").arg(page.back) : qsTr("Printed"); elide: Text.ElideRight }
            Btn { objectName: "undoDelete"; visible: page.noted; primary: true; glyph: "undo-2"; text: qsTr("Undo"); hint: qsTr("Undo"); keys: "Ctrl+Z"; focusPolicy: Qt.NoFocus; onClicked: library.restore() }
            Btn { quiet: true; glyph: "x"; hint: qsTr("Dismiss"); focusPolicy: Qt.NoFocus; onClicked: { page.noted = false; page.back = ""; page.finished = false } }
        }
    }
}
