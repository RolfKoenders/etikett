import QtQuick
import QtQuick.Controls
import Etikett

// The label on its tape, as large as the window allows, and everything one does
// to it with the mouse. The tape has a direction of its own, so this never
// mirrors.
Item {
    id: bench
    property bool grid: false
    readonly property bool busy: gesture !== ""
    property string gesture: ""
    property int hovered: 0
    signal editContent()
    signal menu(real x, real y)
    signal refused(url file)
    // Which labels of a batch are being printed: all of them, or this one.
    property int only: -1
    // What prints comes from the library, so nothing moves here.
    property bool elsewhere: false
    // Where the menu was opened, for what is pasted from it.
    property point menuAt: Qt.point(-1, -1)
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true
    clip: true

    // 1 is all of it in view. Anything more is looked at in parts.
    property real zoom: 1
    readonly property real fit: Math.min((width - 150) / editor.dotsX, (height - 130) / editor.dotsY, 7)
    readonly property real most: Math.max(1, 14 / fit)
    readonly property real dot: {
        const wanted = Math.max(0.1, fit * zoom)
        return wanted < 1 ? wanted : Math.floor(wanted * 4) / 4
    }
    property real panX: 0
    property real panY: 0
    readonly property real roomX: Math.max(0, (label.width + 150 - width) / 2)
    readonly property real roomY: Math.max(0, (label.height + 120 - height) / 2)
    function pan(dx, dy) {
        panX = Math.max(-roomX, Math.min(roomX, panX + dx))
        panY = Math.max(-roomY, Math.min(roomY, panY + dy))
    }
    // What is at x, y stays there.
    function zoomTo(wanted, x, y) {
        const px = (x - strip.x) / dot, py = (y - strip.y) / dot
        zoom = Math.max(1, Math.min(most, wanted))
        pan(x - px * dot - strip.x, y - py * dot - strip.y)
    }
    function zoomBy(factor) { zoomTo(zoom * factor, width / 2, height / 2) }
    onRoomXChanged: pan(0, 0)
    onRoomYChanged: pan(0, 0)
    // From one label to the next: 3 mm of backing between them.
    readonly property real pitch: (editor.dotsX + (editor.paper === 2 ? 0 : 24)) * dot
    readonly property int tapeEdge: 18
    property real slide: 0
    // How far the head got with this label, or -1 when none is being printed.
    property real burn: -1

    // Where the mouse is on the label, for whatever is added next. Not over
    // something else, or the new thing would cover it.
    function pointer() {
        return area.containsMouse ? spot(area.mouseX, area.mouseY) : Qt.point(-1, -1)
    }
    function spot(mouseX, mouseY) {
        const x = (mouseX - strip.x) / dot, y = (mouseY - strip.y) / dot
        if (x < 0 || y < 0 || x > editor.dotsX || y > editor.dotsY || editor.elementAt(x, y))
            return Qt.point(-1, -1)
        return Qt.point(x, y)
    }
    function cancel() {
        editor.cancelGesture()
        gesture = ""
    }

    Connections {
        target: printer
        function onLabelStarted(index, milliseconds) {
            if (bench.elsewhere)
                return
            if (editor.records > 1 && bench.only < 0)
                editor.record = index % editor.records
            burnRun.duration = milliseconds
            burnRun.restart()
        }
        function onLabelPrinted(index) {
            burnRun.stop()
            bench.burn = -1
            if (!bench.elsewhere)
                feed.restart()
        }
        function onFinished() { bench.elsewhere = false }
        function onFailed() {
            burnRun.stop()
            bench.burn = -1
        }
    }
    NumberAnimation { id: burnRun; target: bench; property: "burn"; from: 0; to: 1; duration: 1000 }
    SequentialAnimation {
        id: feed
        NumberAnimation { target: bench; property: "slide"; from: 0; to: -bench.pitch; duration: 420; easing.type: Easing.InOutCubic }
        PropertyAction { target: bench; property: "slide"; value: 0 }
    }

    // The backing paper, running out of the window on both sides.
    Rectangle {
        y: strip.y - bench.tapeEdge
        width: parent.width
        height: label.height + bench.tapeEdge * 2
        color: Ui.mix(Ui.bg, Ui.text, theme.light ? 0.1 : 0.12)
        Rectangle { width: parent.width; height: 1; color: Ui.line }
        Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Ui.line }
    }

    Item {
        id: strip
        x: Math.round((bench.width - label.width) / 2 + bench.panX) + bench.slide
        y: Math.round((bench.height - label.height) / 2 + bench.panY) - 4
        width: label.width
        height: label.height

        // The labels before and after it.
        Repeater {
            model: [-2, -1, 1, 2]
            Rectangle {
                required property int modelData
                x: modelData * bench.pitch
                width: label.width
                height: label.height
                radius: label.corner * bench.dot
                color: Ui.mix(Ui.bg, editor.paperColor, theme.light ? 0.75 : 0.32)
            }
        }

        LabelView {
            id: label
            objectName: "label"
            width: editor.dotsX * bench.dot
            height: editor.dotsY * bench.dot
            editor: editorObject
            grid: bench.grid && bench.burn < 0
            corner: editor.paper === 2 ? 0 : 10

            // Blank until the head has been there.
            Rectangle {
                visible: bench.burn >= 0
                x: parent.width * Math.max(0, bench.burn)
                width: parent.width - x
                height: parent.height
                color: editor.paperColor
                radius: label.corner * bench.dot
            }
            Rectangle {
                visible: bench.burn >= 0
                x: parent.width * Math.max(0, bench.burn) - 2
                y: -bench.tapeEdge
                width: 4
                height: parent.height + bench.tapeEdge * 2
                color: Ui.accent
                Rectangle {
                    anchors.right: parent.left
                    width: 46
                    height: parent.height
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 1; color: Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, 0.45) }
                    }
                }
            }

            Txt {
                anchors.centerIn: parent
                visible: editor.blank && editor.selectedCount === 0 && bench.burn < 0 && implicitWidth < label.width - 16
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Press T and type, O for a template,\nor drop a picture here")
                color: "#8a8a90"
                font.pixelSize: Math.max(13, Math.min(20, bench.dot * 5))
                lineHeight: 1.3
            }
        }
    }

    // Measures, like on a drawing.
    Item {
        id: measures
        visible: bench.slide === 0
        x: strip.x
        y: strip.y
        Row {
            id: ruler
            // Far enough from each other to read.
            readonly property int apart: bench.dot * 80 > 24 ? 10 : 50
            y: -bench.tapeEdge - 15
            Repeater {
                model: editor.length + 1
                Item {
                    required property int index
                    width: 8 * bench.dot
                    height: 10
                    Rectangle { visible: bench.dot > 0.5 || parent.index % 5 === 0; width: 1; height: parent.index % 5 === 0 ? 9 : 4; y: 9 - height; color: parent.index % 5 === 0 ? Ui.strong : Ui.line }
                    Txt {
                        visible: parent.index % ruler.apart === 0
                        x: -width / 2; y: -15
                        text: parent.index
                        color: Ui.dim
                        font.pixelSize: 10
                    }
                }
            }
        }
        Column {
            x: -26
            Repeater {
                model: editor.width + 1
                Item {
                    required property int index
                    width: 10
                    height: 8 * bench.dot
                    Rectangle { height: 1; width: parent.index % 5 === 0 ? 9 : 4; x: 9 - width; color: parent.index % 5 === 0 ? Ui.strong : Ui.line }
                }
            }
        }
    }

    MouseArea {
        id: area
        objectName: "bench"
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        enabled: printer.state !== "printing"
        cursorShape: bench.gesture === "move" || bench.gesture === "pan" ? Qt.ClosedHandCursor : bench.hovered ? Qt.OpenHandCursor : Qt.ArrowCursor

        property point from
        property point last
        // What a click without a drag does to the selection.
        property int single: 0
        property int leaveOut: 0
        function at(mouse) {
            return Qt.point((mouse.x - strip.x) / bench.dot, (mouse.y - strip.y) / bench.dot)
        }
        onPressed: mouse => {
            bench.forceActiveFocus()
            single = leaveOut = 0
            last = Qt.point(mouse.x, mouse.y)
            if (mouse.button === Qt.MiddleButton) {
                bench.gesture = "pan"
                return
            }
            const p = at(mouse)
            if (mouse.button === Qt.RightButton) {
                // Also what is locked, or it couldn't be unlocked here.
                const under = editor.elementAt(p.x, p.y) || editor.elementAt(p.x, p.y, true)
                if (!editor.isSelected(under))
                    editor.select(under)
                bench.menuAt = bench.spot(mouse.x, mouse.y)
                bench.menu(mouse.x, mouse.y)
                return
            }
            const id = editor.elementAt(p.x, p.y)
            from = p
            if (!id) {
                if (!(mouse.modifiers & Qt.ShiftModifier))
                    editor.clearSelection()
                bench.gesture = "area?"
                return
            }
            const several = editor.selectedCount > 1
            const box = editor.selectionBox
            const inside = several && p.x >= box.x && p.x < box.x + box.width && p.y >= box.y && p.y < box.y + box.height
            if (!editor.isSelected(id) && !(inside && !(mouse.modifiers & Qt.ShiftModifier)))
                editor.select(id, !!(mouse.modifiers & Qt.ShiftModifier))
            else if (mouse.modifiers & Qt.ShiftModifier)
                leaveOut = id
            else if (several)
                single = id
            bench.gesture = "move?"
        }
        onPositionChanged: mouse => {
            const p = at(mouse)
            if (bench.gesture === "pan") {
                bench.pan(mouse.x - last.x, mouse.y - last.y)
                last = Qt.point(mouse.x, mouse.y)
                return
            }
            if (!pressed) {
                bench.hovered = editor.elementAt(p.x, p.y)
                return
            }
            const dx = p.x - from.x, dy = p.y - from.y
            const far = Math.abs(dx) * bench.dot > 4 || Math.abs(dy) * bench.dot > 4
            if (bench.gesture === "move?" && far) {
                bench.gesture = "move"
                editor.beginGesture(!!(mouse.modifiers & Qt.AltModifier))
            } else if (bench.gesture === "area?" && far) {
                bench.gesture = "area"
            }
            if (bench.gesture === "move") {
                // Shift keeps it on a straight line.
                const straight = !!(mouse.modifiers & Qt.ShiftModifier), wide = Math.abs(dx) > Math.abs(dy)
                editor.dragBy(straight && !wide ? 0 : dx, straight && wide ? 0 : dy, !(mouse.modifiers & Qt.ControlModifier))
            } else if (bench.gesture === "area") {
                band.dots = Qt.rect(Math.min(p.x, from.x), Math.min(p.y, from.y), Math.abs(dx), Math.abs(dy))
                editor.selectWithin(band.dots)
            }
        }
        onReleased: {
            if (bench.gesture === "move?" && (leaveOut || single))
                editor.select(leaveOut || single, !!leaveOut)
            editor.endGesture()
            bench.gesture = ""
        }
        onCanceled: { editor.endGesture(); bench.gesture = "" }
        onExited: bench.hovered = 0
        onWheel: wheel => {
            const by = wheel.angleDelta
            if (wheel.modifiers & Qt.ControlModifier)
                bench.zoomTo(bench.zoom * Math.pow(1.2, by.y / 120), wheel.x, wheel.y)
            else if (wheel.modifiers & Qt.ShiftModifier || !bench.roomY)
                bench.pan((by.x || by.y) / 2, 0)
            else
                bench.pan(by.x / 2, by.y / 2)
        }
        onDoubleClicked: mouse => {
            const p = at(mouse)
            if (editor.elementAt(p.x, p.y))
                bench.editContent()
        }
    }

    // What lies over the paper: reach, outlines, guides and handles.
    Item {
        id: over
        x: strip.x
        y: strip.y
        visible: bench.slide === 0 && bench.burn < 0

        // What the head reaches.
        Dashes {
            visible: bench.busy || editor.blank || editor.problems.length > 0
            x: editor.safe.x * bench.dot; y: editor.safe.y * bench.dot
            width: editor.safe.width * bench.dot; height: editor.safe.height * bench.dot
            color: "#80808a"
        }

        Repeater {
            model: editor
            Item {
                id: outline
                required property int elementId
                required property int dotX
                required property int dotY
                required property int dotW
                required property int dotH
                required property bool selected
                required property bool locked
                required property string problem
                x: dotX * bench.dot; y: dotY * bench.dot
                width: dotW * bench.dot; height: dotH * bench.dot
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -1
                    visible: outline.selected || bench.hovered === outline.elementId || outline.problem !== ""
                    color: outline.problem !== "" ? "#22e0344f" : "transparent"
                    border.color: outline.problem !== "" ? "#e0344f" : outline.selected ? bench.mark : "#9a9aa4"
                    border.width: outline.selected ? 2 : 1
                }
                Glyph {
                    visible: outline.selected && outline.locked
                    x: parent.width - 18; y: 4
                    size: 14
                    name: "lock"
                    color: bench.mark
                }
            }
        }

        Repeater {
            model: editor.guides
            Rectangle {
                required property var modelData
                x: modelData.vertical ? modelData.at * bench.dot : -bench.tapeEdge
                y: modelData.vertical ? -bench.tapeEdge : modelData.at * bench.dot
                width: modelData.vertical ? 1 : label.width + bench.tapeEdge * 2
                height: modelData.vertical ? label.height + bench.tapeEdge * 2 : 1
                color: "#e0349a"
            }
        }

        Rectangle {
            id: band
            property rect dots
            visible: bench.gesture === "area"
            x: dots.x * bench.dot; y: dots.y * bench.dot
            width: dots.width * bench.dot; height: dots.height * bench.dot
            color: Qt.rgba(bench.mark.r, bench.mark.g, bench.mark.b, 0.14)
            border.color: bench.mark
        }

        Repeater {
            model: editor.selectedCount === 1 && !editor.current.locked && bench.gesture !== "move" ? ["lt", "t", "rt", "l", "r", "lb", "b", "rb"] : []
            Rectangle {
                id: handle
                required property string modelData
                readonly property rect box: editor.selectionBox
                readonly property bool corner: modelData.length === 2
                // On something small the sides would cover all of it.
                visible: corner || (modelData === "t" || modelData === "b" ? box.width : box.height) * bench.dot > 44
                x: (box.x + (modelData.includes("l") ? 0 : modelData.includes("r") ? box.width : box.width / 2)) * bench.dot - width / 2
                y: (box.y + (modelData.includes("t") ? 0 : modelData.includes("b") ? box.height : box.height / 2)) * bench.dot - height / 2
                width: 11; height: 11
                radius: Math.min(3, Ui.radius)
                color: "white"
                border.width: 2
                border.color: bench.mark
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -7
                    preventStealing: true
                    cursorShape: handle.modelData === "lt" || handle.modelData === "rb" ? Qt.SizeFDiagCursor
                               : handle.modelData === "rt" || handle.modelData === "lb" ? Qt.SizeBDiagCursor
                               : handle.modelData === "l" || handle.modelData === "r" ? Qt.SizeHorCursor : Qt.SizeVerCursor
                    property point from
                    function at(mouse) { return mapToItem(over, mouse.x, mouse.y) }
                    onPressed: mouse => { bench.forceActiveFocus(); from = at(mouse); bench.gesture = "resize"; editor.beginGesture() }
                    onPositionChanged: mouse => {
                        const p = at(mouse)
                        // Text and shapes take any shape, pictures and codes keep theirs unless Shift says so.
                        const own = ["image", "symbol"].includes(editor.current.type)
                        const shift = !!(mouse.modifiers & Qt.ShiftModifier)
                        editor.resizeBy(handle.modelData, (p.x - from.x) / bench.dot, (p.y - from.y) / bench.dot,
                                        !(mouse.modifiers & Qt.ControlModifier), handle.corner && own !== shift)
                    }
                    onReleased: { editor.endGesture(); bench.gesture = "" }
                    onCanceled: { editor.endGesture(); bench.gesture = "" }
                }
            }
        }
    }

    // The accent, dark enough to see on paper.
    readonly property color mark: {
        const c = Ui.accent, l = 0.299 * c.r + 0.587 * c.g + 0.114 * c.b
        return l > 0.55 ? Qt.darker(c, 1 + (l - 0.45) * 1.6) : c
    }

    // How large it is while it changes, where one looks anyway.
    Rectangle {
        visible: bench.gesture === "move" || bench.gesture === "resize"
        readonly property rect box: editor.selectionBox
        x: Math.max(4, Math.min(bench.width - width - 4, strip.x + (box.x + box.width / 2) * bench.dot - width / 2))
        y: strip.y + label.height + bench.tapeEdge + 10
        width: size.implicitWidth + 16
        height: 24
        radius: Ui.corner
        color: Ui.accent
        Txt {
            id: size
            anchors.centerIn: parent
            color: Ui.accentInk
            font.pixelSize: Ui.small
            text: bench.gesture === "move" ? qsTr("%1, %2 mm").arg(Ui.mm(parent.box.x)).arg(Ui.mm(parent.box.y))
                                           : qsTr("%1 × %2 mm").arg(Ui.mm(parent.box.width)).arg(Ui.mm(parent.box.height))
        }
    }

    DropArea {
        anchors.fill: parent
        onDropped: drop => {
            let x = (drop.x - strip.x) / bench.dot, y = (drop.y - strip.y) / bench.dot
            if (x < 0 || y < 0 || x > editor.dotsX || y > editor.dotsY)
                x = y = -1
            for (const url of drop.urls) {
                const name = String(url)
                if (name.endsWith(".etikett"))
                    library.importFile(url)
                else if (!(/\.(csv|tsv)$/i.test(name) ? editor.loadTable(url) : editor.addPictureFile(url, Qt.point(x, y))))
                    bench.refused(url)
            }
            if (!drop.urls.length && drop.hasText)
                editor.add("text", { text: drop.text }, Qt.point(x, y))
            drop.accept(Qt.CopyAction)
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: 8
            visible: parent.containsDrag
            color: "transparent"
            border.color: Ui.accent
            border.width: 2
            radius: Ui.radius
        }
    }
}
