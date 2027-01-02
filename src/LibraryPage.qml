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
    // Everything, the favorites, only one's own labels, one group of templates, or one set.
    property string filter: ""
    readonly property string own: "*"
    readonly property string gone: "-"
    readonly property string liked: "+"
    // A set goes by its id, since it may be called what a group is called.
    readonly property var groups: {
        const all = []
        for (const t of library.templates)
            if (!all.some(g => g.key === (t.set || t.group)))
                all.push({ key: t.set || t.group, text: t.group, set: t.set || "" })
        return all
    }
    readonly property bool hasFavorites: library.labels.concat(library.templates).some(c => c.favorite)
    onHasFavoritesChanged: if (!hasFavorites && filter === liked) filter = ""
    // In the order that was chosen, the favorites first.
    function arranged(cards) {
        const all = library.byName ? library.sorted(cards) : cards
        return all.filter(c => c.favorite).concat(all.filter(c => !c.favorite))
    }
    readonly property var labels: filter && filter !== own && filter !== liked ? []
        : arranged(library.labels.filter(l => (filter !== liked || l.favorite) && (l.name || "").toLowerCase().includes(wanted)))
    readonly property var deleted: filter && filter !== gone ? [] : library.deleted.filter(l => (l.name || "").toLowerCase().includes(wanted))
    readonly property var templates: filter === own || filter === gone ? []
        : library.templates.filter(t => (!filter || (filter === liked ? t.favorite : (t.set || t.group) === filter)) && (t.name + " " + t.group).toLowerCase().includes(wanted))
    // The favorites, the labels and then each group, with where its cards start.
    // One group by itself has its favorites in front.
    readonly property var sections: {
        const all = [], apart = !filter || filter === liked
        let from = 0
        const add = (title, items, more) => {
            if (items.length)
                all.push(Object.assign({ title: title, from: from, items: items, liked: false, gone: false, set: "" }, more))
            from += items.length
        }
        if (apart)
            add(qsTr("Favorites"), arranged(labels.concat(templates).filter(c => c.favorite)), { liked: true })
        add(qsTr("Your labels"), labels.filter(l => !apart || !l.favorite))
        for (const group of groups)
            add(group.text, arranged(templates.filter(t => (t.set || t.group) === group.key && (!apart || !t.favorite))), { set: group.set })
        add(qsTr("Recently deleted"), deleted, { gone: true })
        return all
    }
    readonly property var cards: [].concat(...sections.map(s => s.items))
    readonly property int count: labels.length + templates.length + deleted.length
    property int current: 0
    // The labels selected to be printed, by key, also those a search hides.
    property var picks: []
    readonly property var picked: picks.length ? arranged(library.labels).concat(library.templates).filter(c => picks.includes(c.key)) : []
    readonly property bool busy: printer.state === "printing" || printer.waiting
    // Says so for a moment.
    property bool finished: false
    onFinishedChanged: if (finished) finishedTimer.restart()
    Timer { id: finishedTimer; interval: 4500; onTriggered: page.finished = false }
    // What is in the trash has no key.
    function isOwn(card) { return !!(card && card.key && card.id) }
    function flip(card) { picks = picks.includes(card.key) ? picks.filter(k => k !== card.key) : picks.concat([card.key]) }
    // Does something to a card that can move it. The page follows it, or else
    // stays where it is, with the same card the current one.
    function move(card, follow, act) {
        const homeOf = () => sections.findIndex(s => s.items.some(c => c.key === card.key))
        const home = sections[homeOf()], top = flick.contentY - groupItems.itemAt(homeOf()).y
        const here = follow ? card.key : (cards[current] || {}).key
        steady = true
        act()
        for (let i = 0; i < groupItems.count; ++i)
            groupItems.itemAt(i).arrange()
        all.forceLayout()
        const at = here ? cards.findIndex(c => c.key === here) : -1
        if (at >= 0)
            current = at
        const still = sections.findIndex(s => s.title === home.title && s.set === home.set)
        if (still >= 0)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, top + groupItems.itemAt(still).y))
        steady = false
        if (follow && itemAt(current))
            reveal(itemAt(current))
    }
    property bool steady: false
    function like(card, follow) { move(card, follow, () => library.setFavorite(card.key, !card.favorite)) }
    // The label that gets another name.
    property var renaming: null
    function rename(index) {
        const item = itemAt(index)
        if (!item)
            return
        current = index
        reveal(item)
        const at = item.mapToItem(page, 0, item.height - 31)
        nameField.x = at.x
        nameField.y = at.y
        nameField.width = item.width
        nameField.text = item.info.name
        renaming = item.info
        nameField.selectAll()
        nameField.forceActiveFocus()
    }
    function endRename(keep) {
        const label = renaming
        if (!label)
            return
        renaming = null
        search.forceActiveFocus()
        // Otherwise a name that follows what is on the label would stop doing so.
        if (!keep || nameField.text === label.name)
            return
        move(label, true, () => library.rename(label.id, nameField.text))
    }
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
        const done = cards.map(c => c.key), rest = later.map(c => c.key)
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
        // Nothing is left to save, which would move the cards later on.
        library.save()
        library.refresh()
        renaming = null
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
        const card = cards[index]
        if (!card)
            return
        if (!card.key)
            return putBack(card)
        // Opening one now would lose the others.
        if (picked.length)
            return flip(card)
        const own = isOwn(card)
        if (own)
            library.open(card.id)
        else
            use(card)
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
    function itemAt(index) {
        const at = sections.findIndex(s => index >= s.from && index < s.from + s.items.length)
        return at < 0 ? null : groupItems.itemAt(at).cardItems.itemAt(index - sections[at].from)
    }
    function reveal(card) {
        if (steady)
            return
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
        const card = cards[current], kept = card && card.key
        const mine = isOwn(card) ? card.id : ""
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
            printSet(card && card.set || "")
        else if (event.key === Qt.Key_P && ctrl)
            printCards(picked.length ? picked : kept ? [card] : [])
        else if ((event.key === Qt.Key_Space && ctrl || event.key === Qt.Key_Insert) && kept)
            flip(card)
        else if (event.key === Qt.Key_B && ctrl && kept)
            like(card, true)
        else if (event.key === Qt.Key_F2 && mine)
            rename(current)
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
        property bool gone: false
        readonly property bool own: page.isOwn(info)
        readonly property bool chosen: page.current === place
        readonly property bool taken: !gone && page.picks.includes(info.key)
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
            height: 24
            spacing: 4
            Txt { Layout.fillWidth: true; text: card.info.name || qsTr("Untitled"); elide: Text.ElideRight; font.pixelSize: 12 }
            Btn { objectName: "renameCard"; visible: card.own && hover.hovered; quiet: true; implicitHeight: 24; glyph: "pencil"; glyphSize: 13; hint: qsTr("Rename"); keys: "F2"; focusPolicy: Qt.NoFocus; onClicked: page.rename(card.place) }
            Btn {
                objectName: "likeCard"
                visible: !card.gone && (hover.hovered || !!card.info.favorite)
                quiet: true
                checked: !!card.info.favorite
                implicitHeight: 24
                glyph: "star"
                glyphSize: 13
                hint: checked ? qsTr("Remove from favorites") : qsTr("Add to favorites")
                keys: "Ctrl+B"
                focusPolicy: Qt.NoFocus
                onClicked: page.like(card.info, false)
                // Only the star has a color, or a page of favorites is a page of boxes.
                background: Rectangle { radius: Ui.corner; color: parent.hovered ? Ui.hover : "transparent" }
            }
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
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 32
            Layout.rightMargin: 32
            Layout.bottomMargin: 14
            spacing: 12
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [{ key: "", text: qsTr("All") }].concat(page.hasFavorites ? [{ key: page.liked, text: qsTr("Favorites") }] : [],
                        library.labels.length ? [{ key: page.own, text: qsTr("Your labels") }] : [], page.groups,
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
            Segments {
                objectName: "libraryOrder"
                Layout.alignment: Qt.AlignTop
                implicitHeight: 26
                options: [{ value: false, glyph: "clock", hint: qsTr("Newest first") }, { value: true, glyph: "arrow-down-a-z", hint: qsTr("By name") }]
                value: library.byName
                onPicked: value => { library.byName = value; page.current = 0; flick.contentY = 0; search.forceActiveFocus() }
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
                    id: groupItems
                    model: page.sections
                    Column {
                        id: section
                        property alias cardItems: cardItems
                        function arrange() { cardFlow.forceLayout(); forceLayout() }
                        required property var modelData
                        width: parent.width
                        spacing: 10
                        bottomPadding: 10
                        Row {
                            width: parent.width
                            height: 20
                            spacing: 8
                            Glyph { visible: section.modelData.liked; anchors.verticalCenter: parent.verticalCenter; name: "star"; size: 13; color: Ui.dim }
                            Glyph { visible: section.modelData.gone; anchors.verticalCenter: parent.verticalCenter; name: "trash"; size: 13; color: Ui.dim }
                            Glyph { visible: section.modelData.set !== ""; anchors.verticalCenter: parent.verticalCenter; name: "layers"; size: 13; color: Ui.dim }
                            Txt { width: Math.min(implicitWidth, parent.width - 100); anchors.verticalCenter: parent.verticalCenter; text: section.modelData.title; color: Ui.dim; elide: Text.ElideRight }
                            Btn { objectName: section.modelData.set ? "printSet" : ""; visible: section.modelData.set !== ""; enabled: !page.busy; implicitHeight: 24; anchors.verticalCenter: parent.verticalCenter; quiet: true; glyph: "printer"; glyphSize: 13; hint: qsTr("Print the whole set"); keys: "Ctrl+Shift+P"; focusPolicy: Qt.NoFocus; onClicked: page.printSet(section.modelData.set) }
                            Btn { objectName: section.modelData.set ? "removeSet" : ""; visible: section.modelData.set !== ""; implicitHeight: 24; anchors.verticalCenter: parent.verticalCenter; quiet: true; danger: true; glyph: "trash"; glyphSize: 13; hint: qsTr("Remove this set"); focusPolicy: Qt.NoFocus; onClicked: page.removeSet(section.modelData.set) }
                            Txt { visible: section.modelData.gone; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Until you empty the trash"); color: Ui.dim; font.pixelSize: Ui.small }
                        }
                        Flow {
                            id: cardFlow
                            width: parent.width
                            spacing: 16
                            Repeater {
                                id: cardItems
                                model: section.modelData.items
                                Card {
                                    required property int index
                                    required property var modelData
                                    place: section.modelData.from + index
                                    info: modelData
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

    // A new name, typed where the old one is. A click anywhere else keeps it.
    MouseArea {
        anchors.fill: parent
        visible: page.renaming !== null
        hoverEnabled: true
        onPressed: page.endRename(true)
        onWheel: {}
        onWidthChanged: page.endRename(true)
        onHeightChanged: page.endRename(true)
        // What the field doesn't use isn't for the cards.
        Keys.onPressed: event => event.accepted = true
        Field {
            id: nameField
            objectName: "cardName"
            height: 28
            font.pixelSize: 12
            maximumLength: 80
            Accessible.name: qsTr("Name")
            onAccepted: page.endRename(true)
            Keys.onEscapePressed: page.endRename(false)
            Keys.onTabPressed: page.endRename(true)
        }
    }
}
