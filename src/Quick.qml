import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Etikett

// `etikett quick`: type, Enter, printed, gone. A window of one fixed size, which
// Hyprland floats by itself.
ApplicationWindow {
    id: win
    width: 520
    height: 372
    minimumWidth: width; maximumWidth: width
    minimumHeight: height; maximumHeight: height
    visible: true
    title: qsTr("Quick label")
    color: Ui.bg
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent

    // Not while it connects: the label then waits for that.
    readonly property bool working: printer.waiting || printer.state === "printing"
    property int copies: 1
    property bool asCode: false
    property bool done: false

    function make() {
        const text = field.text
        editor.newLabel()
        if (text)
            editor.add(asCode ? "code" : "text", { text: text })
        editor.clearSelection()
    }
    function go() {
        if (!working && field.text.trim())
            printer.print(editor.pages(true), copies, editor.paper)
    }
    onAsCodeChanged: make()
    Component.onCompleted: { field.text = quickText; make(); field.area.cursorPosition = field.area.length; field.area.forceActiveFocus(); if (printer.known) printer.connectPrinter() }

    Connections {
        target: printer
        function onFinished() { win.done = true; library.save(); leave.start() }
    }
    Timer { id: leave; interval: 900; onTriggered: Qt.quit() }

    Shortcut { sequence: "Escape"; onActivated: win.working ? printer.cancel() : Qt.quit() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Up"; onActivated: win.copies = Math.min(99, win.copies + 1) }
    Shortcut { sequence: "Ctrl+Down"; onActivated: win.copies = Math.max(1, win.copies - 1) }
    Shortcut { sequence: "Ctrl+K"; onActivated: win.asCode = !win.asCode }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Ui.corner
            color: Ui.field
            LabelView {
                readonly property real dot: Math.floor(Math.min((parent.width - 24) / editor.dotsX, (parent.height - 24) / editor.dotsY) * 4) / 4
                anchors.centerIn: parent
                width: editor.dotsX * dot
                height: editor.dotsY * dot
                editor: editorObject
            }
        }
        Area {
            id: field
            objectName: "quickField"
            Layout.fillWidth: true
            implicitHeight: 62
            placeholder: win.asCode ? qsTr("A link, a number, any text") : qsTr("Type and press Enter, Shift+Enter for a new line")
            onEdited: win.make()
            area.Keys.onReturnPressed: event => { if (event.modifiers & Qt.ShiftModifier) event.accepted = false; else win.go() }
            area.Keys.onEnterPressed: win.go()
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Segments {
                value: win.asCode
                options: [{ value: false, glyph: "type", hint: qsTr("Text") }, { value: true, glyph: "qr-code", hint: qsTr("QR code") }]
                onPicked: value => win.asCode = value
            }
            Stepper { value: win.copies; from: 1; to: 99; glyph: "×"; onMoved: value => win.copies = value }
            Txt {
                Layout.fillWidth: true
                font.pixelSize: Ui.small
                elide: Text.ElideRight
                color: printer.problem || editor.problems.length ? Ui.bad : Ui.dim
                text: printer.problem || editor.problems[0]
                    || (win.done ? qsTr("Printed") : printer.waiting ? qsTr("Prints once the printer is connected") : printer.state === "searching" ? qsTr("Looking for the printer") : printer.state === "connecting" ? qsTr("Connecting")
                    : printer.state === "printing" ? qsTr("Printing %1 of %2").arg(printer.done + 1).arg(printer.total) : printer.state === "ready" ? qsTr("Ready") : "")
            }
            Btn { primary: true; glyph: win.done ? "check" : "printer"; text: qsTr("Print"); enabled: !win.working && field.text.trim() !== ""; onClicked: win.go() }
        }
    }
}
