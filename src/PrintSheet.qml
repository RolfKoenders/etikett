import QtQuick
import QtQuick.Layouts

// How many and how dark, then Enter.
Sheet {
    id: sheet
    title: qsTr("Print")
    contentWidth: 360
    property int copies: 1
    property bool whole: true
    readonly property int labels: (whole ? editor.records : 1) * copies
    signal printing(bool whole)
    // Of every label in a batch, not only the one in view.
    property var troubles: []
    function look() { troubles = whole && editor.records > 1 ? editor.batchProblems() : editor.problems }
    onWholeChanged: if (visible) look()
    onAboutToShow: { copies = 1; whole = true; look(); reach() }
    readonly property bool possible: !editor.blank && editor.paper !== 2 && printer.radio !== "missing"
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
        printer.print(editor.pages(whole), copies, editor.paper)
        printing(whole)
        close()
    }

    Repeater {
        model: sheet.troubles.slice(0, 4)
        RowLayout {
            required property string modelData
            Layout.fillWidth: true
            spacing: 10
            Glyph { name: "triangle-exclamation-point"; color: Ui.warn; Layout.alignment: Qt.AlignTop }
            Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; text: parent.modelData }
        }
    }
    Txt { visible: sheet.troubles.length > 4; Layout.leftMargin: 26; font.pixelSize: 12; color: Ui.dim; text: qsTr("and %Ln more", "", sheet.troubles.length - 4) }
    RowLayout {
        Layout.fillWidth: true
        Shortcut { sequences: ["Return", "Enter", "Ctrl+P"]; enabled: sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.go() }
        Shortcut { sequences: ["Up", "+", "="]; enabled: sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.copies = Math.min(99, sheet.copies + 1) }
        Shortcut { sequences: ["Down", "-"]; enabled: sheet.opened && !copiesField.input.activeFocus; onActivated: sheet.copies = Math.max(1, sheet.copies - 1) }
        Txt { Layout.fillWidth: true; text: qsTr("Copies") }
        Stepper { id: copiesField; objectName: "copies"; implicitWidth: 132; value: sheet.copies; from: 1; to: 99; onMoved: value => sheet.copies = value }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: editor.records > 1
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
            text: editor.blank ? qsTr("There is nothing on the label to print")
                : editor.paper === 2 ? qsTr("Can't print on endless paper yet, it has no gap to stop at. Choose another paper")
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
