import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How many and how dark, then Enter.
Sheet {
    id: sheet
    title: qsTr("Print")
    contentWidth: 360
    property int copies: 1
    property bool whole: true
    // Cards of the library to print. Without any, it is the label in the editor.
    property var cards: []
    readonly property bool fromLibrary: cards.length > 0
    // What they are together: the name of a label or a set.
    property string subject: ""
    // The cards by the paper they need, and which of those is in the printer.
    property var rolls: []
    property var left: []
    property int roll: 0
    readonly property int labels: (fromLibrary ? rolls.length ? rolls[roll].count : 0 : whole ? editor.records : 1) * copies
    signal printing(bool whole)
    // And what is left for other paper.
    signal printingCards(var cards, var later)
    function show(some, name) {
        const sorted = library.byPaper(some)
        rolls = sorted.rolls
        left = sorted.left
        roll = 0
        subject = name
        cards = some
        open()
    }
    onClosed: cards = []
    onRollChanged: if (visible) look()
    // With a choice of paper there is less room for the rest.
    readonly property bool choosing: fromLibrary && rolls.length > 1
    readonly property int told: choosing ? 1 : 4
    // Of every label in a batch, not only the one in view.
    property var troubles: []
    function look() { troubles = fromLibrary ? left.concat(rolls.length ? rolls[roll].problems : []) : whole && editor.records > 1 ? editor.batchProblems() : editor.problems }
    onWholeChanged: if (visible) look()
    onAboutToShow: { copies = 1; whole = true; look(); reach() }
    readonly property bool possible: (fromLibrary ? rolls.length > 0 : !editor.blank && editor.paper !== 2) && printer.radio !== "missing"
    readonly property string radio: printer.radio
    onRadioChanged: if (visible) reach()

    // By the time the copies are set, the printer is there or known to be off.
    // Not with labels left from last time, which are still to be picked up.
    function reach() {
        if (printer.state === "off" && printer.radio === "on" && printer.remaining === 0)
            printer.connectPrinter()
    }
    onOpened: contentItem.forceActiveFocus()

    function go() {
        if (!possible)
            return
        if (fromLibrary) {
            printer.print(library.pages(rolls[roll].cards), copies, rolls[roll].paper)
            printingCards(rolls[roll].cards, rolls.filter((r, at) => at !== roll).reduce((all, r) => all.concat(r.cards), []))
        } else {
            printer.print(editor.pages(whole), copies, editor.paper)
            printing(whole)
        }
        close()
    }

    function paperName(r) { return qsTr("%1 × %2 mm").arg(r.length).arg(r.width) + (r.paper === 1 ? ", " + qsTr("Marked") : "") }
    Txt { objectName: "printSubject"; Layout.fillWidth: true; visible: sheet.fromLibrary && text !== ""; text: sheet.subject; color: Ui.dim; elide: Text.ElideRight }
    RowLayout {
        Layout.fillWidth: true
        visible: sheet.fromLibrary && sheet.rolls.length === 1
        Txt { Layout.fillWidth: true; text: qsTr("Paper") }
        Txt { objectName: "printPaper"; text: sheet.rolls.length ? sheet.paperName(sheet.rolls[0]) : "" }
    }
    RowLayout {
        objectName: "paperWarning"
        Layout.fillWidth: true
        visible: sheet.choosing
        spacing: 10
        Glyph { name: "triangle-exclamation-point"; color: Ui.warn; Layout.alignment: Qt.AlignTop }
        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; text: qsTr("These labels need different paper. Choose what is in the printer now. The others stay selected for the next roll.") }
    }
    ListView {
        id: papers
        objectName: "papers"
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 104)
        visible: sheet.choosing
        clip: true
        spacing: 4
        boundsBehavior: Flickable.StopAtBounds
        model: visible ? sheet.rolls : []
        ScrollBar.vertical: ScrollBar { policy: papers.contentHeight > papers.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        delegate: Btn {
            id: paper
            required property int index
            required property var modelData
            width: papers.width
            implicitHeight: 32
            checked: sheet.roll === index
            Accessible.role: Accessible.RadioButton
            Accessible.name: sheet.paperName(modelData)
            onClicked: sheet.roll = index
            onActiveFocusChanged: if (activeFocus) papers.positionViewAtIndex(index, ListView.Contain)
            contentItem: RowLayout {
                Txt { Layout.leftMargin: 12; Layout.fillWidth: true; text: sheet.paperName(paper.modelData); color: paper.ink }
                Txt { Layout.rightMargin: 12; text: qsTr("%Ln labels", "", paper.modelData.count); color: Ui.dim }
            }
        }
    }
    Repeater {
        model: sheet.troubles.slice(0, sheet.told)
        RowLayout {
            required property string modelData
            Layout.fillWidth: true
            spacing: 10
            Glyph { name: "triangle-exclamation-point"; color: Ui.warn; Layout.alignment: Qt.AlignTop }
            Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; text: parent.modelData }
        }
    }
    Txt { visible: sheet.troubles.length > sheet.told; Layout.leftMargin: 26; font.pixelSize: 12; color: Ui.dim; text: qsTr("and %Ln more", "", sheet.troubles.length - sheet.told) }
    RowLayout {
        Layout.fillWidth: true
        Shortcut { sequences: ["Return", "Enter", "Ctrl+P"]; enabled: sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.go() }
        Shortcut { sequences: ["Up", "+", "="]; enabled: sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.copies = Math.min(99, sheet.copies + 1) }
        Shortcut { sequence: "Right"; enabled: papers.visible && sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.roll = Math.min(sheet.rolls.length - 1, sheet.roll + 1) }
        Shortcut { sequence: "Left"; enabled: papers.visible && sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.roll = Math.max(0, sheet.roll - 1) }
        Shortcut { sequences: ["Down", "-"]; enabled: sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.copies = Math.max(1, sheet.copies - 1) }
        Txt { Layout.fillWidth: true; text: qsTr("Copies") }
        Stepper { id: copiesField; objectName: "copies"; implicitWidth: 132; value: sheet.copies; from: 1; to: 99; onMoved: value => sheet.copies = value }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: !sheet.fromLibrary && editor.records > 1
        Txt { Layout.fillWidth: true; text: qsTr("Batch") }
        Segments {
            value: sheet.whole
            options: [{ value: true, text: qsTr("All %1").arg(editor.records) }, { value: false, text: qsTr("Only this one") }]
            onPicked: value => sheet.whole = value
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Txt { Layout.fillWidth: true; text: qsTr("Darkness") }
        Segments {
            value: printer.density
            options: [{ value: 0, text: qsTr("Light") }, { value: 1, text: qsTr("Medium") }, { value: 2, text: qsTr("Dark") }]
            onPicked: value => printer.density = value
        }
    }
    Txt {
        Layout.fillWidth: true
        Layout.topMargin: -4
        visible: !sheet.choosing
        wrapMode: Text.Wrap
        font.pixelSize: 12
        color: Ui.dim
        text: qsTr("How black it prints. Go lighter when small codes or fine lines run together.")
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        Rectangle {
            Layout.preferredWidth: 8; Layout.preferredHeight: 8
            Layout.leftMargin: 4; Layout.rightMargin: 4
            radius: 4
            color: !sheet.possible || printer.problem ? Ui.bad : printer.state === "ready" ? Ui.good : printer.state === "off" ? Ui.strong : Ui.warn
        }
        Txt {
            objectName: "printStatus"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 12
            text: !sheet.fromLibrary && editor.blank ? qsTr("There is nothing on the label to print")
                : !sheet.fromLibrary && editor.paper === 2 ? qsTr("Can't print on endless paper yet, it has no gap to stop at. Choose another paper")
                : printer.problem ? printer.problem
                : printer.radio === "missing" ? qsTr("This computer has no Bluetooth")
                : printer.radio === "off" ? qsTr("Bluetooth is off")
                : printer.state === "searching" ? qsTr("Looking for the printer")
                : printer.state === "connecting" ? qsTr("Connecting to the printer")
                : printer.state === "ready" ? qsTr("Ready to print") : qsTr("Not connected")
        }
        Btn { visible: printer.radio === "off"; text: qsTr("Turn Bluetooth on"); onClicked: printer.turnRadioOn() }
    }
    Btn {
        objectName: "printNow"
        enabled: sheet.possible
        Layout.fillWidth: true
        Layout.topMargin: 4
        implicitHeight: 40
        primary: true
        glyph: "printer"
        text: printer.state === "off" ? qsTr("Connect and print") : qsTr("Print %Ln labels", "", sheet.labels)
        onClicked: sheet.go()
    }
}
