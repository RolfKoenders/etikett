import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What is selected and how it is set, or the label itself when nothing is.
Flickable {
    id: inspector
    readonly property var current: editor.current
    readonly property string type: current.type || ""
    readonly property bool one: editor.selectedCount === 1
    signal leave()
    signal toPrint()
    signal pickFont()
    signal pickSymbol()
    signal pickTable()
    signal pickWifi()

    contentHeight: column.implicitHeight + 32
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { policy: inspector.contentHeight > inspector.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

    function focusContent() {
        if (!one) {
            return
        } else if (type === "text" || type === "code") {
            content.area.forceActiveFocus()
            content.area.selectAll()
            contentY = 0
        } else if (type === "symbol") {
            pickSymbol()
        }
    }
    function reveal(item) {
        const top = item.mapToItem(column, 0, 0).y
        contentY = Math.max(0, Math.min(top, Math.max(contentY, top + item.height + 32 - height)))
    }
    // To the first text of the label, with nothing selected.
    function fillIn() {
        contentY = 0
        fields.enter(0)
    }
    onTypeChanged: contentY = 0

    ColumnLayout {
        id: column
        x: 16; y: 16
        width: inspector.width - 32
        spacing: 16

        // ---- One element ----
        RowLayout {
            Layout.fillWidth: true
            visible: editor.selectedCount > 0
            spacing: 4
            Txt {
                Layout.fillWidth: true
                font.pixelSize: 15
                font.bold: true
                elide: Text.ElideRight
                text: editor.selectedCount > 1 ? qsTr("%Ln things", "", editor.selectedCount)
                    : inspector.type === "text" ? qsTr("Text")
                    : inspector.type === "code" ? qsTr("Code")
                    : inspector.type === "image" ? qsTr("Picture")
                    : inspector.type === "symbol" ? qsTr("Symbol") : qsTr("Shape")
            }
            Btn { quiet: true; glyph: "copy-plus"; hint: qsTr("Duplicate"); keys: "Ctrl+D"; onClicked: editor.duplicateSelection() }
            Btn {
                quiet: true
                glyph: inspector.current.locked ? "lock" : "lock-open"
                checked: !!inspector.current.locked
                hint: inspector.current.locked ? qsTr("Unlock") : qsTr("Lock in place")
                keys: "K"
                onClicked: editor.toggle("locked")
            }
            Btn { quiet: true; danger: true; glyph: "trash"; hint: qsTr("Delete"); keys: "Del"; onClicked: editor.removeSelection() }
        }

        Rectangle {
            Layout.fillWidth: true
            visible: !!inspector.current.problem
            implicitHeight: warning.implicitHeight + 20
            radius: Ui.corner
            color: Ui.mix(Ui.bg, Ui.bad, 0.16)
            RowLayout {
                id: warning
                anchors.fill: parent
                anchors.margins: 10
                spacing: 10
                Glyph { name: "triangle-exclamation-point"; color: Ui.bad; Layout.alignment: Qt.AlignTop }
                Txt { objectName: "problem"; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; text: inspector.current.problem || "" }
            }
        }

        Area {
            id: content
            objectName: "content"
            Layout.fillWidth: true
            visible: inspector.one && (inspector.type === "text" || inspector.type === "code")
            placeholder: inspector.type === "text" ? qsTr("Type here") : qsTr("A link, a number, any text")
            onEdited: text => editor.set("text", text)
            area.Keys.onEscapePressed: inspector.leave()
            function follow() {
                const now = editor.current.text
                if (now !== undefined && now !== text)
                    text = now
            }
            Connections { target: editor; function onSelectionChanged() { content.follow() } }
            Component.onCompleted: follow()
        }

        Flow {
            Layout.fillWidth: true
            Layout.topMargin: -8
            visible: content.visible
            spacing: 4
            Repeater {
                model: [{ text: qsTr("Date"), insert: "{date}" }, { text: qsTr("In a week"), insert: "{date+7d}" },
                        { text: qsTr("Time"), insert: "{time}" }, { text: qsTr("Number"), insert: "{n}" }]
                    .concat(editor.columns.map(c => ({ text: editor.isList ? qsTr("Line of the list") : c, insert: "{" + c + "}" })))
                Btn {
                    id: chip
                    required property var modelData
                    implicitHeight: 24
                    leftPadding: 8
                    text: modelData.text
                    contentItem: Txt { text: chip.modelData.text; font.pixelSize: Ui.small; color: Ui.dim; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: {
                        const all = content.area
                        if (!all.activeFocus)
                            all.cursorPosition = all.length
                        all.insert(all.cursorPosition, modelData.insert)
                        editor.set("text", all.text)
                    }
                }
            }
        }

        // ---- Text ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: inspector.type === "text"
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Btn {
                    objectName: "fontButton"
                    Layout.fillWidth: true
                    hint: qsTr("Font")
                    onClicked: inspector.pickFont()
                    contentItem: RowLayout {
                        Txt {
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            text: inspector.current.font || qsTr("Standard font")
                            font.family: inspector.current.font || Ui.mono
                            elide: Text.ElideRight
                        }
                        Glyph { name: "chevrons-up-down"; size: 14; color: Ui.dim; Layout.rightMargin: 10 }
                    }
                }
                Btn { glyph: "letter-b"; hint: qsTr("Bold"); keys: "Ctrl+B"; checked: !!inspector.current.bold; onClicked: editor.toggle("bold") }
                Btn { glyph: "italic"; hint: qsTr("Italic"); keys: "Ctrl+I"; checked: !!inspector.current.italic; onClicked: editor.toggle("italic") }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Segments {
                    Layout.fillWidth: true
                    value: inspector.current.align
                    options: [{ value: 0, glyph: "text-align-start", hint: qsTr("Left") }, { value: 1, glyph: "text-align-center", hint: qsTr("Center") }, { value: 2, glyph: "text-align-end", hint: qsTr("Right") }]
                    onPicked: value => editor.set("align", value)
                }
                Segments {
                    Layout.fillWidth: true
                    value: inspector.current.valign
                    options: [{ value: 0, glyph: "arrow-up-to-line", hint: qsTr("Top") }, { value: 1, glyph: "arrows-to-axis-dashed-horizontal", hint: qsTr("Middle") }, { value: 2, glyph: "arrow-down-to-line", hint: qsTr("Bottom") }]
                    onPicked: value => editor.set("valign", value)
                }
            }
            Toggle { Layout.fillWidth: true; text: qsTr("As large as fits"); checked: !!inspector.current.fit; onToggled: editor.set("fit", checked) }
            RowLayout {
                visible: !inspector.current.fit
                Txt { Layout.fillWidth: true; text: qsTr("Size"); color: Ui.dim }
                Stepper { name: qsTr("Size"); value: inspector.current.size || 32; from: 6; to: 400; onMoved: value => editor.set("size", value) }
            }
            RowLayout {
                Txt { Layout.fillWidth: true; text: qsTr("Line spacing"); color: Ui.dim }
                Slide { name: qsTr("Line spacing"); Layout.preferredWidth: 112; from: 60; to: 160; stepSize: 5; value: inspector.current.spacing || 100; onMoved: editor.set("spacing", value) }
            }
        }

        // ---- Code ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: inspector.type === "code"
            spacing: 8
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 4
                rowSpacing: 4
                Repeater {
                    model: [["QRCode", "QR"], ["DataMatrix", "Data Matrix"], ["Aztec", "Aztec"], ["PDF417", "PDF417"], ["Code128", "Code 128"],
                            ["Code39", "Code 39"], ["EAN13", "EAN-13"], ["EAN8", "EAN-8"], ["UPCA", "UPC-A"], ["ITF", "ITF"]]
                    Btn {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 28
                        text: modelData[1]
                        checked: inspector.current.format === modelData[0]
                        onClicked: editor.set("format", modelData[0])
                    }
                }
            }
            RowLayout {
                visible: inspector.current.format === "QRCode"
                Txt { Layout.fillWidth: true; text: qsTr("Repair"); color: Ui.dim }
                Segments {
                    value: inspector.current.level
                    options: [{ value: "L", text: "7%" }, { value: "M", text: "15%" }, { value: "Q", text: "25%" }, { value: "H", text: "30%" }]
                    onPicked: value => editor.set("level", value)
                }
            }
            Btn { Layout.fillWidth: true; visible: inspector.current.format === "QRCode"; glyph: "wifi"; text: qsTr("Make it a Wi-Fi code"); onClicked: inspector.pickWifi() }
            Toggle {
                Layout.fillWidth: true
                visible: !["QRCode", "DataMatrix", "Aztec", "PDF417"].includes(inspector.current.format)
                text: qsTr("Show the number"); checked: !!inspector.current.caption
                onToggled: editor.set("caption", checked)
            }
        }

        // ---- Picture ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: inspector.type === "image"
            spacing: 8
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 4
                rowSpacing: 4
                Repeater {
                    model: [{ value: "auto", text: qsTr("Automatic") }, { value: "drawing", text: qsTr("Drawing") }, { value: "photo", text: qsTr("Photo") },
                            { value: "atkinson", text: qsTr("Bright photo") }, { value: "pattern", text: qsTr("Pattern") }]
                    Btn {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 28
                        text: modelData.text
                        checked: inspector.current.mode === modelData.value
                        onClicked: editor.set("mode", modelData.value)
                    }
                }
            }
            RowLayout {
                Txt { Layout.fillWidth: true; text: qsTr("Darkness"); color: Ui.dim }
                Slide { name: qsTr("Darkness"); Layout.preferredWidth: 150; from: -100; to: 100; stepSize: 2; value: inspector.current.tone || 0; onMoved: editor.set("tone", value) }
            }
            Btn { Layout.fillWidth: true; glyph: "image-up"; text: qsTr("Other picture"); onClicked: files.open("picture", "replace") }
        }

        // ---- Symbol ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: inspector.type === "symbol"
            spacing: 8
            Btn { Layout.fillWidth: true; glyph: inspector.current.symbol || ""; text: qsTr("Other symbol"); onClicked: inspector.pickSymbol() }
            RowLayout {
                Txt { Layout.fillWidth: true; text: qsTr("Line"); color: Ui.dim }
                Slide { name: qsTr("Line"); Layout.preferredWidth: 150; from: 5; to: 40; stepSize: 1; value: inspector.current.stroke || 20; onMoved: editor.set("stroke", value) }
            }
        }

        // ---- Shape ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: inspector.type === "shape"
            spacing: 8
            Segments {
                Layout.fillWidth: true
                value: inspector.current.form
                options: [{ value: "rounded", glyph: "squircle", hint: qsTr("Rounded") }, { value: "rectangle", glyph: "square", hint: qsTr("Rectangle") },
                          { value: "ellipse", glyph: "circle", hint: qsTr("Ellipse") }, { value: "line", glyph: "minus", hint: qsTr("Line") }]
                onPicked: value => editor.set("form", value)
            }
            Toggle { Layout.fillWidth: true; visible: inspector.current.form !== "line"; text: qsTr("Filled"); checked: !!inspector.current.filled; onToggled: editor.set("filled", checked) }
            RowLayout {
                visible: !inspector.current.filled || inspector.current.form === "line"
                Txt { Layout.fillWidth: true; text: qsTr("Thickness"); color: Ui.dim }
                Stepper { name: qsTr("Thickness"); value: inspector.current.thickness || 1; from: 1; to: 40; onMoved: value => editor.set("thickness", value) }
            }
            RowLayout {
                visible: inspector.current.form === "rounded"
                Txt { Layout.fillWidth: true; text: qsTr("Corners"); color: Ui.dim }
                Slide { name: qsTr("Corners"); Layout.preferredWidth: 150; from: 0; to: 48; stepSize: 1; value: inspector.current.corner || 0; onMoved: editor.set("corner", value) }
            }
        }

        // ---- Any selection ----
        Section {
            visible: editor.selectedCount > 0
            title: editor.selectedCount > 1 ? qsTr("Line up") : qsTr("Place")
            aside: [
                Btn { visible: editor.selectedCount > 2; quiet: true; implicitHeight: 24; glyph: "align-horizontal-distribute-center"; hint: qsTr("Space out from left to right"); onClicked: editor.spaceOut(false) },
                Btn { visible: editor.selectedCount > 2; quiet: true; implicitHeight: 24; glyph: "align-vertical-distribute-center"; hint: qsTr("Space out from top to bottom"); onClicked: editor.spaceOut(true) }
            ]
            GridLayout {
                columns: 6
                columnSpacing: 4
                Layout.fillWidth: true
                Repeater {
                    model: [["left", "align-start-vertical", qsTr("Left")], ["center", "align-center-vertical", qsTr("Center")], ["right", "align-end-vertical", qsTr("Right")],
                            ["top", "align-start-horizontal", qsTr("Top")], ["middle", "align-center-horizontal", qsTr("Middle")], ["bottom", "align-end-horizontal", qsTr("Bottom")]]
                    Btn { required property var modelData; Layout.fillWidth: true; glyph: modelData[1]; hint: modelData[2]; onClicked: editor.align(modelData[0]) }
                }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 8
                visible: editor.selectedCount === 1
                Repeater {
                    model: [["x", "X"], ["y", "Y"], ["w", "W"], ["h", "H"]]
                    Stepper {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        glyph: modelData[1]
                        value: inspector.current[modelData[0]] || 0
                        from: modelData[0] === "x" || modelData[0] === "y" ? -400 : 4
                        to: 2400
                        // In millimeters, a dot at a time.
                        show: v => Ui.mm(v)
                        read: t => Math.round(Number.fromLocaleString(Qt.locale(), t) * 8)
                        onMoved: value => editor.set(modelData[0], value)
                    }
                }
            }
            RowLayout {
                spacing: 4
                Btn { Layout.fillWidth: true; glyph: "rotate-cw"; hint: qsTr("Turn"); keys: "R"; onClicked: editor.rotate() }
                Btn { Layout.fillWidth: true; glyph: "maximize"; hint: qsTr("Fill the label"); keys: "F"; onClicked: editor.fillLabel() }
                Btn { Layout.fillWidth: true; glyph: "contrast"; hint: qsTr("White on black"); keys: "X"; checked: !!inspector.current.invert; onClicked: editor.toggle("invert") }
                Btn { Layout.fillWidth: true; visible: editor.selectedCount === 1; glyph: "bring-to-front"; hint: qsTr("Forward"); keys: "]"; onClicked: editor.restack(1) }
                Btn { Layout.fillWidth: true; visible: editor.selectedCount === 1; glyph: "send-to-back"; hint: qsTr("Backward"); keys: "["; onClicked: editor.restack(-1) }
            }
        }

        // ---- Every text of the label ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: {
                let any = false
                for (let i = 0; i < fields.count; ++i)
                    any = fields.itemAt(i)?.fillable || any
                return any && editor.selectedCount === 0
            }
            spacing: 8
            Txt { text: qsTr("Fill in"); font.pixelSize: 15; font.bold: true }
            Repeater {
                id: fields
                objectName: "fields"
                model: editor
                // Into the first field from a row on. False when there is none.
                function enter(row) {
                    for (let i = row; i < count; ++i)
                        if (itemAt(i).fillable) {
                            itemAt(i).enter()
                            return true
                        }
                    return false
                }
                RowLayout {
                    id: field
                    required property int index
                    required property int elementId
                    required property string type
                    required property string symbol
                    required property string text
                    readonly property bool fillable: type === "text" || type === "code"
                    function enter() { words.area.forceActiveFocus(Qt.TabFocusReason) }
                    function follow() { if (words.text !== text) words.text = text }
                    onTextChanged: follow()
                    Component.onCompleted: follow()
                    Layout.fillWidth: true
                    visible: fillable
                    spacing: 10
                    Glyph { name: field.symbol; size: 14; color: words.area.activeFocus ? Ui.accent : Ui.dim }
                    Area {
                        id: words
                        objectName: "field"
                        Layout.fillWidth: true
                        // As many lines as it has, up to a few.
                        implicitHeight: Math.min(84, area.contentHeight + area.topPadding + area.bottomPadding)
                        placeholder: field.type === "text" ? qsTr("Type here") : qsTr("A link, a number, any text")
                        onEdited: text => editor.setText(field.elementId, text)
                        area.Accessible.name: field.type === "text" ? qsTr("Text") : qsTr("Code")
                        area.onActiveFocusChanged: {
                            if (!area.activeFocus)
                                return
                            if (area.focusReason === Qt.TabFocusReason || area.focusReason === Qt.BacktabFocusReason)
                                area.selectAll()
                            inspector.reveal(field)
                        }
                        area.Keys.onEscapePressed: inspector.leave()
                        area.Keys.onReturnPressed: event => field.next(event)
                        area.Keys.onEnterPressed: event => field.next(event)
                    }
                    function next(event) {
                        // With Shift it is a new line.
                        event.accepted = !(event.modifiers & Qt.ShiftModifier)
                        if (event.accepted && !fields.enter(index + 1))
                            inspector.toPrint()
                    }
                }
            }
            Txt {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: Ui.small
                color: Ui.dim
                text: qsTr("Enter goes to the next one, and then to Print. Shift+Enter starts a new line.")
            }
        }

        // ---- The label ----
        ColumnLayout {
            Layout.fillWidth: true
            visible: editor.selectedCount === 0
            spacing: 10
            Txt { text: qsTr("Label"); font.pixelSize: 15; font.bold: true }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [30, 40, 50]
                    Btn {
                        id: preset
                        required property int modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: modelData + 40
                        implicitHeight: 58
                        checked: editor.length === modelData && editor.width === 14
                        onClicked: { editor.width = 14; editor.length = modelData }
                        contentItem: Item {
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 11
                                width: preset.modelData * 1.1; height: 15
                                radius: 2
                                color: editor.paperColor
                            }
                            Txt { anchors.horizontalCenter: parent.horizontalCenter; y: 34; text: preset.modelData + " mm"; font.pixelSize: Ui.small; color: preset.checked ? Ui.accent : Ui.text }
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Stepper { objectName: "length"; Layout.fillWidth: true; Layout.preferredWidth: 1; glyph: "↔"; unit: "mm"; value: editor.length; from: 10; to: 300; onMoved: value => editor.length = value }
                Stepper { Layout.fillWidth: true; Layout.preferredWidth: 1; glyph: "↕"; unit: "mm"; value: editor.width; from: 8; to: 15; onMoved: value => editor.width = value }
            }
            Segments {
                Layout.fillWidth: true
                value: editor.paper
                options: [{ value: 0, text: qsTr("Labels"), hint: qsTr("Separate labels with a gap between them") },
                          { value: 1, text: qsTr("Marked"), hint: qsTr("Paper with a black mark on its back") }]
                onPicked: value => editor.paper = value
            }
            // From before endless paper was taken out of the choices above.
            RowLayout {
                objectName: "endlessPaper"
                Layout.fillWidth: true
                visible: editor.paper === 2
                spacing: 10
                Glyph { name: "triangle-exclamation-point"; color: Ui.warn; Layout.alignment: Qt.AlignTop }
                Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12; text: qsTr("Can't print on endless paper yet, it has no gap to stop at. Choose another paper") }
            }
            RowLayout {
                Layout.fillWidth: true
                Txt { Layout.fillWidth: true; text: qsTr("Paper color"); color: Ui.dim }
                Repeater {
                    model: [["white", "#fbfaf7", qsTr("White")], ["clear", "#dfe5e6", qsTr("Clear")], ["yellow", "#ffe680", qsTr("Yellow")],
                            ["pink", "#ffc9d6", qsTr("Pink")], ["blue", "#bfe0f7", qsTr("Blue")], ["green", "#c9ebc4", qsTr("Green")]]
                    Btn {
                        id: tint
                        required property var modelData
                        implicitWidth: 24; implicitHeight: 24
                        hint: modelData[2]
                        checked: editor.tint === modelData[0]
                        onClicked: editor.tint = modelData[0]
                        background: Rectangle {
                            radius: 12
                            color: "transparent"
                            border.width: 2
                            border.color: tint.visualFocus ? Ui.text : tint.checked ? Ui.accent : "transparent"
                            Rectangle { anchors.fill: parent; anchors.margins: 4; radius: 8; color: tint.modelData[1]; border.color: tint.hovered ? Ui.accent : Ui.line }
                        }
                    }
                }
            }
        }

        Section {
            visible: editor.selectedCount === 0
            title: qsTr("Batch")
            Txt {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: Ui.dim
                text: editor.isList ? qsTr("One label for each of %Ln lines, which goes where {1} is.", "", editor.records)
                    : editor.columns.length ? qsTr("One label for each of %Ln rows, with {%1} filled in.", "", editor.records).arg(editor.columns.join("} {"))
                    : editor.usesCounter ? qsTr("The number goes up by one on every label.")
                    : qsTr("Print many different labels in one go, from a list, a table or with a number that counts up.")
            }
            RowLayout {
                visible: !editor.columns.length && editor.usesCounter
                Txt { Layout.fillWidth: true; text: qsTr("How many"); color: Ui.dim }
                Stepper { name: qsTr("How many"); value: editor.count; from: 1; to: 999; onMoved: value => editor.count = value }
            }
            RowLayout {
                visible: editor.usesCounter
                Txt { Layout.fillWidth: true; text: qsTr("Count from"); color: Ui.dim }
                Stepper { name: qsTr("Count from"); value: editor.counterStart; from: 0; to: 99999999; onMoved: value => editor.counterStart = value }
            }
            Flow {
                Layout.fillWidth: true
                visible: editor.columns.length > 0
                spacing: 4
                Repeater {
                    model: editor.columns
                    Btn { required property string modelData; implicitHeight: 24; leftPadding: 8; glyph: "plus"; glyphSize: 11; text: editor.isList ? qsTr("Line of the list") : modelData; hint: qsTr("Put it on the label"); onClicked: editor.add("text", { text: "{" + modelData + "}" }) }
                }
            }
            RowLayout {
                spacing: 8
                Btn { Layout.fillWidth: true; glyph: "table-2"; text: editor.isList ? qsTr("Edit list") : editor.columns.length ? qsTr("Edit table") : qsTr("Use a list or table"); onClicked: inspector.pickTable() }
                Btn { visible: editor.columns.length > 0; glyph: "x"; hint: editor.isList ? qsTr("Remove the list") : qsTr("Remove the table"); onClicked: editor.clearTable() }
            }
        }

        // ---- Layers ----
        Section {
            visible: editor.elementCount > 0
            title: qsTr("On the label")
            Item {
                Layout.fillWidth: true
                implicitHeight: editor.elementCount * 30
                Repeater {
                    model: editor
                    Rectangle {
                        id: entry
                        required property int index
                        required property int elementId
                        required property string title
                        required property string symbol
                        required property string problem
                        required property bool selected
                        required property bool locked
                        // From the top down, as they lie.
                        y: (editor.elementCount - 1 - index) * 30
                        width: parent.width
                        height: 30
                        radius: Ui.corner
                        color: selected ? Ui.soft : hover.hovered ? Ui.hover : "transparent"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 10
                            Glyph { name: entry.symbol; size: 14; color: entry.selected ? Ui.accent : Ui.dim }
                            Txt { Layout.fillWidth: true; text: entry.title; elide: Text.ElideRight; font.pixelSize: 12 }
                            Glyph { visible: entry.locked; name: "lock"; size: 12; color: Ui.dim }
                            Glyph { visible: entry.problem !== ""; name: "triangle-exclamation-point"; size: 13; color: Ui.bad }
                        }
                        HoverHandler { id: hover }
                        TapHandler {
                            acceptedModifiers: Qt.NoModifier
                            // What is being typed ends before something else is selected.
                            onTapped: { inspector.leave(); editor.select(entry.elementId) }
                            onDoubleTapped: inspector.focusContent()
                        }
                        TapHandler {
                            acceptedModifiers: Qt.ShiftModifier
                            onTapped: { inspector.leave(); editor.select(entry.elementId, true) }
                        }
                    }
                }
            }
        }
    }
}
