import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Templates as T

ApplicationWindow {
    id: win
    width: 1240
    height: 780
    minimumWidth: 860
    minimumHeight: 560
    visible: true
    title: (editor.name || qsTr("New label")) + " · Etikett"
    color: Ui.bg

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool typing: activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    readonly property bool covered: symbolSheet.visible || fontSheet.visible || tableSheet.visible || wifiSheet.visible
                                    || printerSheet.visible || printSheet.visible || helpSheet.visible || libraryPage.visible
    // Whether bare keys mean something here.
    readonly property bool keys: !typing && !covered
    // Not a button or slider reached with Tab, which has a use for some of them.
    readonly property bool free: keys && !(activeFocusItem instanceof T.AbstractButton) && !(activeFocusItem instanceof T.Slider)
    readonly property bool printing: printer.state === "printing"
    readonly property bool busy: printing || printer.waiting
    property string note: ""

    onActiveChanged: { printer.watching = active; if (active) editor.refreshTime() }
    Component.onCompleted: { bench.forceActiveFocus(); showArrived(); if (printer.known && printer.radio === "on") printer.connectPrinter() }

    function say(text) { note = text; noteTimer.restart() }
    Timer { id: noteTimer; interval: 4500; onTriggered: win.note = "" }

    function addText() { editor.add("text", {}, bench.pointer()); inspector.focusContent() }
    function addCode(format) { editor.add("code", { format: format }, bench.pointer()); inspector.focusContent() }
    function addShape(form) { editor.add("shape", { form: form, thickness: form === "line" ? 2 : 3 }, form === "line" ? bench.pointer() : Qt.point(-1, -1)) }
    property bool replacingSymbol: false
    function pickSymbol(replace) { replacingSymbol = replace; symbolSheet.open() }
    // What is being typed belongs to the label it is typed on, so that ends first.
    function newLabel() { bench.forceActiveFocus(); library.save(); editor.newLabel() }
    function paste(at) { if (!editor.paste(at)) say(qsTr("There is nothing to paste that fits on a label")) }
    // A set someone made, just added: straight to its labels.
    function showArrived() {
        if (!library.arrived)
            return
        openLibrary()
        libraryPage.filter = library.arrived
        library.shown()
    }
    function openLibrary() { libraryPage.visible = true; libraryPage.show() }
    function toggleHelp() { helpSheet.opened ? helpSheet.close() : helpSheet.open() }

    Connections {
        target: files
        function onPicked(purpose, url) {
            if (purpose === "add" && !editor.addPictureFile(url) || purpose === "replace" && !editor.replacePicture(url))
                win.say(qsTr("That file isn't a picture Etikett can read"))
            else if (purpose === "import" && library.importFile(url))
                libraryPage.visible = false
            else if (purpose === "table") {
                const read = editor.loadTable(url)
                tableSheet.show(read ? editor.tableText() : "", !read)
            } else if (purpose === "png")
                win.say(editor.exportPicture(url) ? qsTr("Exported") : qsTr("The picture can't be saved there"))
            else if (purpose === "label")
                win.say(editor.exportLabel(url) ? qsTr("Exported") : qsTr("The label can't be saved there"))
            else if (purpose === "set" && shareSheet.save(url))
                win.say(qsTr("Exported"))
        }
        function onFailed(message) { win.say(message) }
    }
    Connections {
        target: printer
        function onFinished() { win.say(qsTr("Printed")) }
    }
    Connections {
        target: library
        function onErrorChanged() { if (library.error) win.say(library.error) }
        function onArrivedChanged() { win.showArrived() }
    }

    // ---- Keys ----
    Shortcut { sequence: "T"; enabled: win.keys; onActivated: win.addText() }
    Shortcut { sequence: "C"; enabled: win.keys; onActivated: win.addCode("QRCode") }
    Shortcut { sequence: "Shift+C"; enabled: win.keys; onActivated: win.addCode("Code128") }
    Shortcut { sequence: "I"; enabled: win.keys; onActivated: files.open("picture", "add") }
    Shortcut { sequence: "Y"; enabled: win.keys; onActivated: win.pickSymbol(false) }
    Shortcut { sequence: "S"; enabled: win.keys; onActivated: win.addShape("rounded") }
    Shortcut { sequence: "L"; enabled: win.keys; onActivated: win.addShape("line") }
    Shortcut { sequences: ["Return", "Enter", "F2"]; enabled: win.free && editor.selectedCount === 1; onActivated: inspector.focusContent() }
    Shortcut { sequence: "Space"; enabled: win.free && !win.busy; onActivated: printSheet.open() }
    Shortcut { sequence: "Ctrl+P"; enabled: !win.covered && !win.busy; onActivated: printSheet.open() }
    Shortcut { sequence: "O"; enabled: win.keys; onActivated: win.openLibrary() }
    Shortcut { sequence: "Ctrl+O"; enabled: !win.covered; onActivated: win.openLibrary() }
    Shortcut { sequence: "N"; enabled: win.keys; onActivated: win.newLabel() }
    Shortcut { sequence: "Ctrl+N"; enabled: !win.covered; onActivated: win.newLabel() }
    Shortcut { sequence: "P"; enabled: win.keys; onActivated: printerSheet.open() }
    Shortcut { sequence: "G"; enabled: win.keys; onActivated: bench.grid = !bench.grid }
    Shortcut { sequence: "R"; enabled: win.keys; onActivated: editor.rotate() }
    Shortcut { sequence: "F"; enabled: win.keys; onActivated: editor.fillLabel() }
    Shortcut { sequence: "X"; enabled: win.keys && editor.selectedCount > 0; onActivated: editor.toggle("invert") }
    Shortcut { sequence: "K"; enabled: win.keys && editor.selectedCount > 0; onActivated: editor.toggle("locked") }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; enabled: !win.covered; onActivated: bench.zoomBy(1.25) }
    Shortcut { sequence: "Ctrl+-"; enabled: !win.covered; onActivated: bench.zoomBy(0.8) }
    Shortcut { sequence: "Ctrl+0"; enabled: !win.covered; onActivated: bench.zoom = 1 }
    Shortcut { sequence: "["; enabled: win.keys; onActivated: editor.restack(-1) }
    Shortcut { sequence: "]"; enabled: win.keys; onActivated: editor.restack(1) }
    Shortcut { sequence: "Tab"; enabled: win.free; onActivated: editor.selectNext(1) }
    Shortcut { sequence: "Shift+Tab"; enabled: win.free; onActivated: editor.selectNext(-1) }
    Shortcut { sequence: "Ctrl+B"; enabled: !win.covered && editor.current.type === "text"; onActivated: editor.toggle("bold") }
    Shortcut { sequence: "Ctrl+I"; enabled: !win.covered && editor.current.type === "text"; onActivated: editor.toggle("italic") }
    Shortcut { sequence: "Ctrl+D"; enabled: !win.covered; onActivated: editor.duplicateSelection() }
    Shortcut { sequence: "Ctrl+E"; enabled: !win.covered; onActivated: files.save("png", "png", (editor.name || "label").replace(/[\/\n]/g, "-") + ".png") }
    Shortcut { sequences: [StandardKey.SelectAll]; enabled: win.keys; onActivated: editor.selectAll() }
    Shortcut { sequences: [StandardKey.Copy]; enabled: win.keys; onActivated: editor.copy() }
    Shortcut { sequences: [StandardKey.Cut]; enabled: win.keys; onActivated: editor.cut() }
    Shortcut { sequences: [StandardKey.Paste]; enabled: win.keys; onActivated: win.paste(bench.pointer()) }
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: win.keys; onActivated: editor.removeSelection() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: !win.covered; onActivated: editor.undo() }
    Shortcut { sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]; enabled: !win.covered; onActivated: editor.redo() }
    Shortcut { sequence: "Left"; enabled: win.free; onActivated: editor.nudgeSelection(-1, 0) }
    Shortcut { sequence: "Right"; enabled: win.free; onActivated: editor.nudgeSelection(1, 0) }
    Shortcut { sequence: "Up"; enabled: win.free; onActivated: editor.nudgeSelection(0, -1) }
    Shortcut { sequence: "Down"; enabled: win.free; onActivated: editor.nudgeSelection(0, 1) }
    Shortcut { sequence: "Shift+Left"; enabled: win.keys; onActivated: editor.nudgeSelection(-8, 0) }
    Shortcut { sequence: "Shift+Right"; enabled: win.keys; onActivated: editor.nudgeSelection(8, 0) }
    Shortcut { sequence: "Shift+Up"; enabled: win.keys; onActivated: editor.nudgeSelection(0, -8) }
    Shortcut { sequence: "Shift+Down"; enabled: win.keys; onActivated: editor.nudgeSelection(0, 8) }
    Shortcut { sequence: "PgUp"; enabled: !win.covered && editor.records > 1; onActivated: editor.record = editor.record - 1 }
    Shortcut { sequence: "PgDown"; enabled: !win.covered && editor.records > 1; onActivated: editor.record = editor.record + 1 }
    Shortcut { sequence: "Escape"; enabled: !win.covered; onActivated: bench.busy ? bench.cancel() : win.typing || !win.free ? bench.forceActiveFocus() : editor.clearSelection() }
    Shortcut { sequence: "?"; enabled: !win.typing && (!win.covered || helpSheet.opened); onActivated: win.toggleHelp() }
    Shortcut { sequence: "F1"; enabled: !win.covered || helpSheet.opened; onActivated: win.toggleHelp() }
    // Not Qt.quit(), which would leave a label half printed.
    Shortcut { sequence: "Q"; enabled: win.keys; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ---- Top ----
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 8
                Btn { objectName: "libraryButton"; glyph: "layout-grid"; text: qsTr("Library"); hint: qsTr("All your labels, and templates"); keys: "O"; focusPolicy: Qt.NoFocus; onClicked: win.openLibrary() }
                Btn { quiet: true; glyph: "plus"; hint: qsTr("New label"); keys: "N"; focusPolicy: Qt.NoFocus; onClicked: win.newLabel() }
                TextInput {
                    id: nameField
                    objectName: "name"
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    text: editor.name
                    color: Ui.text
                    selectionColor: Ui.accent
                    selectedTextColor: Ui.accentInk
                    font.family: Ui.mono
                    font.pixelSize: 15
                    font.bold: true
                    clip: true
                    selectByMouse: true
                    maximumLength: 80
                    onEditingFinished: {
                        if (text !== editor.name)
                            editor.name = text
                        text = Qt.binding(() => editor.name)
                    }
                    onAccepted: bench.forceActiveFocus()
                    Txt { visible: !nameField.text; text: qsTr("New label"); color: Ui.dim; font.pixelSize: 15 }
                    HoverHandler { cursorShape: Qt.IBeamCursor }
                }
                Btn { quiet: true; glyph: "undo-2"; hint: qsTr("Undo"); keys: "Ctrl+Z"; enabled: editor.canUndo; focusPolicy: Qt.NoFocus; onClicked: editor.undo() }
                Btn { quiet: true; glyph: "redo-2"; hint: qsTr("Redo"); keys: "Ctrl+Shift+Z"; enabled: editor.canRedo; focusPolicy: Qt.NoFocus; onClicked: editor.redo() }
                Btn { quiet: true; glyph: "keyboard"; hint: qsTr("Shortcuts"); keys: "?"; focusPolicy: Qt.NoFocus; onClicked: helpSheet.open() }

                // The printer, always in sight.
                Btn {
                    id: printerButton
                    objectName: "printerButton"
                    focusPolicy: Qt.NoFocus
                    hint: qsTr("Printer")
                    keys: "P"
                    onClicked: printerSheet.open()
                    contentItem: Item {
                        implicitWidth: pill.implicitWidth + 24
                        implicitHeight: pill.implicitHeight
                        Row {
                            id: pill
                            anchors.centerIn: parent
                            spacing: 8
                            Rectangle {
                                id: lamp
                                anchors.verticalCenter: parent.verticalCenter
                                width: 8; height: 8; radius: 4
                                color: printer.problem ? Ui.bad : printer.state === "off" ? Ui.strong : printer.state === "ready" ? Ui.good : Ui.warn
                                SequentialAnimation on opacity {
                                    running: printer.state !== "off" && printer.state !== "ready"
                                    loops: Animation.Infinite
                                    onRunningChanged: if (!running) lamp.opacity = 1
                                    NumberAnimation { to: 0.25; duration: 500 }
                                    NumberAnimation { to: 1; duration: 500 }
                                }
                            }
                            Txt {
                                anchors.verticalCenter: parent.verticalCenter
                                text: printer.state === "searching" ? qsTr("Looking for the printer") : printer.state === "connecting" ? qsTr("Connecting")
                                    : printer.state === "printing" ? qsTr("Printing") : printer.state === "ready" ? (printer.problem ? qsTr("Needs a hand") : qsTr("Ready")) : qsTr("Not connected")
                            }
                            Glyph {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: printer.state === "ready" && printer.battery >= 0
                                name: printer.charging ? "battery-charging" : printer.battery > 70 ? "battery-full" : printer.battery > 30 ? "battery-medium" : "battery-low"
                                color: printer.battery <= 15 && !printer.charging ? Ui.bad : Ui.dim
                                size: 18
                            }
                        }
                    }
                }
                Btn {
                    objectName: "printButton"
                    primary: true
                    glyph: win.busy ? "square" : "printer"
                    glyphSize: win.busy ? 12 : 16
                    text: win.printing ? qsTr("Stop, %1 of %2").arg(printer.done).arg(printer.total) : printer.waiting ? qsTr("Cancel") : qsTr("Print")
                    hint: win.printing ? qsTr("Stops after this label") : ""
                    keys: "Space"
                    focusPolicy: Qt.NoFocus
                    onClicked: win.busy ? printer.cancel() : printSheet.open()
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Ui.line }

            // ---- Middle ----
            GridLayout {
                id: middle
                // Half of a laptop's screen: a tiled window gets no say in its
                // size. The panel goes below, and the label keeps the width.
                readonly property bool stacked: win.width < win.minimumWidth && win.height >= 680
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: stacked ? 3 : 5
                rowSpacing: 0
                columnSpacing: 0

                Column {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 60
                    topPadding: 10
                    spacing: 4
                    Repeater {
                        model: [
                            { glyph: "type", hint: qsTr("Text"), keys: "T", act: () => { editor.add("text"); inspector.focusContent() } },
                            { glyph: "qr-code", hint: qsTr("QR code"), keys: "C", act: () => { editor.add("code"); inspector.focusContent() } },
                            { glyph: "barcode", hint: qsTr("Barcode"), keys: "Shift+C", act: () => { editor.add("code", { format: "Code128" }); inspector.focusContent() } },
                            { glyph: "image", hint: qsTr("Picture"), keys: "I", act: () => files.open("picture", "add") },
                            { glyph: "shapes", hint: qsTr("Symbol"), keys: "Y", act: () => win.pickSymbol(false) },
                            { glyph: "squircle", hint: qsTr("Frame"), keys: "S", act: () => win.addShape("rounded") },
                            { glyph: "minus", hint: qsTr("Line"), keys: "L", act: () => win.addShape("line") }
                        ]
                        Btn {
                            id: tool
                            required property var modelData
                            x: 10
                            width: 40
                            implicitHeight: 40
                            quiet: true
                            glyph: modelData.glyph
                            glyphSize: 20
                            focusPolicy: Qt.NoFocus
                            Accessible.name: modelData.hint
                            onClicked: modelData.act()
                            Tip { x: win.rightToLeft ? -implicitWidth - 8 : tool.width + 8; y: (tool.height - implicitHeight) / 2; visible: tool.hovered; text: tool.modelData.hint; keys: tool.modelData.keys }
                        }
                    }
                }
                Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Ui.line }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // Never pushes the panel out of the window.
                    Layout.minimumWidth: 0
                    spacing: 0

                    // Labels that wait for the printer to be found.
                    Rectangle {
                        objectName: "waitingBar"
                        Layout.fillWidth: true
                        visible: printer.waiting
                        implicitHeight: 48
                        color: Ui.soft
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 8
                            spacing: 12
                            Glyph { name: "bluetooth-searching"; color: Ui.accent }
                            Txt { Layout.fillWidth: true; text: qsTr("%Ln labels will print once the printer is connected", "", printer.total); elide: Text.ElideRight }
                            Btn { visible: printer.nearby.length > 1; text: qsTr("Which one is yours?"); onClicked: printerSheet.open() }
                            Btn { text: qsTr("Cancel"); onClicked: printer.cancel() }
                        }
                    }

                    // What stands in the way of a print, with what to do about it.
                    Rectangle {
                        objectName: "problemBar"
                        Layout.fillWidth: true
                        visible: printer.problem !== "" && !printerSheet.visible
                        implicitHeight: 48
                        color: Ui.mix(Ui.bg, Ui.bad, 0.18)
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 8
                            spacing: 12
                            Glyph { name: "triangle-exclamation-point"; color: Ui.bad }
                            Txt { objectName: "problemText"; Layout.fillWidth: true; text: printer.problem; elide: Text.ElideRight }
                            Btn { visible: printer.radio === "off"; text: qsTr("Turn Bluetooth on"); onClicked: printer.turnRadioOn() }
                            Btn {
                                objectName: "resume"
                                visible: printer.remaining > 0 && printer.radio === "on"
                                text: printer.done > 0 ? qsTr("Print the other %1").arg(printer.remaining) : qsTr("Try again")
                                onClicked: printer.resume()
                            }
                            Btn { quiet: true; glyph: "x"; hint: qsTr("Dismiss"); onClicked: printer.dismissProblem() }
                        }
                    }

                    Bench {
                        id: bench
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        grid: etikett.remembered("grid", false)
                        onGridChanged: etikett.remember("grid", grid)
                        onEditContent: inspector.focusContent()
                        onRefused: file => win.say(qsTr("Etikett can't use %1").arg(decodeURIComponent(String(file).split("/").pop())))
                        onMenu: (x, y) => contextMenu.popup(bench, x, y)
                        BenchMenu {
                            id: contextMenu
                            onEdit: inspector.focusContent()
                            onPaste: win.paste(bench.menuAt)
                        }
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 14
                            visible: win.note !== ""
                            width: Math.min(parent.width - 32, noteText.implicitWidth + 28)
                            height: 34
                            radius: Ui.corner
                            color: Ui.bg
                            border.color: Ui.strong
                            Txt { id: noteText; objectName: "note"; anchors.centerIn: parent; width: Math.min(implicitWidth, bench.width - 60); text: win.note; elide: Text.ElideRight }
                        }
                    }

                    // ---- Bottom ----
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Ui.line }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        Layout.leftMargin: 14
                        Layout.rightMargin: 8
                        spacing: 8
                        Txt { text: qsTr("%1 × %2 mm").arg(editor.length).arg(editor.width); font.pixelSize: Ui.small; color: Ui.dim }
                        RowLayout {
                            id: scans
                            objectName: "scans"
                            visible: editor.codeCount > 0
                            spacing: 6
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            readonly property bool fine: editor.problems.length === 0
                            Glyph { name: scans.fine ? "scan-line" : "triangle-exclamation-point"; size: 14; color: scans.fine ? Ui.good : Ui.bad }
                            Txt { Layout.fillWidth: true; Layout.minimumWidth: 0; elide: Text.ElideRight; text: scans.fine ? qsTr("Scans") : editor.problems[0] || ""; font.pixelSize: Ui.small; color: scans.fine ? Ui.dim : Ui.bad }
                        }
                        Item { visible: !scans.visible; Layout.fillWidth: true }
                        Row {
                            visible: editor.records > 1
                            spacing: 2
                            Btn { quiet: true; implicitHeight: 28; glyph: win.rightToLeft ? "chevron-right" : "chevron-left"; hint: qsTr("Previous"); keys: "PgUp"; enabled: editor.record > 0; focusPolicy: Qt.NoFocus; onClicked: editor.record = editor.record - 1 }
                            Txt { objectName: "record"; height: 28; verticalAlignment: Text.AlignVCenter; text: qsTr("%1 of %2").arg(editor.record + 1).arg(editor.records); font.pixelSize: Ui.small }
                            Btn { quiet: true; implicitHeight: 28; glyph: win.rightToLeft ? "chevron-left" : "chevron-right"; hint: qsTr("Next"); keys: "PgDn"; enabled: editor.record < editor.records - 1; focusPolicy: Qt.NoFocus; onClicked: editor.record = editor.record + 1 }
                        }
                        Row {
                            spacing: 2
                            Btn { quiet: true; implicitHeight: 28; glyph: "zoom-out"; hint: qsTr("Smaller"); keys: "Ctrl+-"; enabled: bench.zoom > 1; focusPolicy: Qt.NoFocus; onClicked: bench.zoomBy(0.8) }
                            Btn { quiet: true; implicitHeight: 28; glyph: "zoom-in"; hint: qsTr("Larger"); keys: "Ctrl++"; enabled: bench.zoom < bench.most; focusPolicy: Qt.NoFocus; onClicked: bench.zoomBy(1.25) }
                        }
                        Btn { quiet: true; implicitHeight: 28; glyph: "grid-3x3"; checked: bench.grid; hint: qsTr("Show every dot"); keys: "G"; focusPolicy: Qt.NoFocus; onClicked: bench.grid = !bench.grid }
                        Btn { quiet: true; implicitHeight: 28; glyph: "image-down"; hint: qsTr("Export a picture"); keys: "Ctrl+E"; focusPolicy: Qt.NoFocus; onClicked: files.save("png", "png", (editor.name || "label").replace(/[\/\n]/g, "-") + ".png") }
                        Btn { quiet: true; implicitHeight: 28; glyph: "file-down"; hint: qsTr("Export the label as a file"); onClicked: files.save("label", "label", (editor.name || "label").replace(/[\/\n]/g, "-") + ".etikett") }
                    }
                }
                Rectangle { Layout.columnSpan: middle.stacked ? 3 : 1; Layout.fillHeight: !middle.stacked; Layout.fillWidth: middle.stacked; implicitWidth: 1; implicitHeight: 1; color: Ui.line }

                Rectangle {
                    Layout.columnSpan: middle.stacked ? 3 : 1
                    Layout.fillHeight: !middle.stacked
                    Layout.fillWidth: middle.stacked
                    Layout.preferredWidth: 304
                    // As much as leaves the tools in view.
                    Layout.preferredHeight: Math.min(420, win.height - 400)
                    color: Ui.panel
                    Inspector {
                        id: inspector
                        objectName: "inspector"
                        anchors.fill: parent
                        onLeave: bench.forceActiveFocus()
                        onPickFont: fontSheet.open()
                        onPickSymbol: win.pickSymbol(true)
                        onPickTable: tableSheet.open()
                        onPickWifi: wifiSheet.open()
                    }
                }
            }
        }

        LibraryPage {
            id: libraryPage
            objectName: "libraryPage"
            anchors.fill: parent
            visible: false
            onClosed: { visible = false; bench.forceActiveFocus() }
            onShare: shareSheet.open()
        }
    }

    SymbolSheet {
        id: symbolSheet
        objectName: "symbolSheet"
        onPicked: name => win.replacingSymbol ? editor.set("symbol", name) : editor.add("symbol", { symbol: name })
        onClosed: bench.forceActiveFocus()
    }
    FontSheet { id: fontSheet; objectName: "fontSheet"; x: 24; onClosed: bench.forceActiveFocus() }
    TableSheet { id: tableSheet; objectName: "tableSheet"; onClosed: bench.forceActiveFocus() }
    ShareSheet { id: shareSheet; objectName: "shareSheet"; labels: libraryPage.labels; onClosed: libraryPage.takeFocus() }
    WifiSheet { id: wifiSheet; objectName: "wifiSheet"; onClosed: bench.forceActiveFocus() }
    PrinterSheet { id: printerSheet; objectName: "printerSheet"; onClosed: bench.forceActiveFocus() }
    PrintSheet { id: printSheet; objectName: "printSheet"; onPrinting: whole => { bench.only = whole ? -1 : editor.record; editor.clearSelection() } onClosed: bench.forceActiveFocus() }
    HelpSheet { id: helpSheet; objectName: "helpSheet"; onClosed: bench.forceActiveFocus() }
}
