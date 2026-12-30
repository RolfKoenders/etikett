import QtQuick
import QtQuick.Layouts

// Everything about the printer itself.
Sheet {
    id: sheet
    title: printer.known ? printer.name : qsTr("Printer")
    contentWidth: 380
    readonly property bool ready: printer.state === "ready"
    readonly property bool working: printer.state === "searching" || printer.state === "connecting"

    // How it is.
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: how.implicitHeight + 24
        radius: Ui.corner
        color: Ui.field
        RowLayout {
            id: how
            anchors.fill: parent
            anchors.margins: 12
            spacing: 12
            Glyph {
                size: 26
                name: printer.radio === "off" || printer.radio === "missing" ? "bluetooth-off" : sheet.working ? "bluetooth-searching" : sheet.ready ? "bluetooth-connected" : "bluetooth"
                color: printer.problem ? Ui.bad : sheet.ready ? Ui.good : Ui.dim
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Txt {
                    objectName: "printerState"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: printer.problem ? printer.problem
                        : printer.radio === "missing" ? qsTr("This computer has no Bluetooth")
                        : printer.radio === "off" ? qsTr("Bluetooth is off")
                        : printer.state === "searching" ? (printer.nearby.length > 1 ? qsTr("Which one is yours?") : qsTr("Looking for the printer"))
                        : printer.state === "connecting" ? qsTr("Connecting")
                        : printer.state === "printing" ? qsTr("Printing")
                        : sheet.ready ? qsTr("Ready to print") : qsTr("Not connected")
                }
                Txt {
                    Layout.fillWidth: true
                    visible: text !== ""
                    font.pixelSize: Ui.small
                    color: Ui.dim
                    wrapMode: Text.Wrap
                    text: sheet.ready && printer.battery >= 0 ? (printer.charging ? qsTr("Battery %1%, charging").arg(printer.battery) : qsTr("Battery %1%").arg(printer.battery))
                        : printer.state === "off" && printer.radio === "on" ? qsTr("Hold the printer's button until its light is on. It doesn't have to be paired.") : ""
                }
            }
        }
    }

    Repeater {
        model: printer.state === "searching" && printer.nearby.length > 1 ? printer.nearby : []
        Btn {
            required property var modelData
            Layout.fillWidth: true
            glyph: "printer"
            text: modelData.name + "  " + modelData.address.slice(-5)
            onClicked: printer.connectTo(modelData.address, modelData.name)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Btn {
            objectName: "connect"
            Layout.fillWidth: true
            visible: printer.state === "off" && printer.radio !== "missing"
            primary: true
            text: printer.radio === "off" ? qsTr("Turn Bluetooth on") : printer.known ? qsTr("Connect") : qsTr("Find the printer")
            onClicked: printer.radio === "off" ? printer.turnRadioOn() : printer.connectPrinter()
        }
        Btn { Layout.fillWidth: true; visible: sheet.working; text: qsTr("Cancel"); onClicked: printer.cancel() }
        Btn { Layout.fillWidth: true; visible: sheet.ready; text: qsTr("Disconnect"); onClicked: printer.disconnectPrinter() }
        Btn { visible: printer.known && !sheet.working && printer.state !== "printing"; glyph: "link-broken"; hint: qsTr("Forget this printer"); onClicked: printer.forget() }
    }

    Section {
        visible: sheet.ready && printer.autoOff >= 0
        title: qsTr("Turns itself off after")
        Segments {
            Layout.fillWidth: true
            value: printer.autoOff
            options: [5, 10, 20, 30, 60].concat([5, 10, 20, 30, 60].includes(printer.autoOff) ? [] : [printer.autoOff]).sort((a, b) => a - b).map(m => ({ value: m, text: qsTr("%1 min").arg(m) }))
            onPicked: value => printer.autoOff = value
        }
    }

    Section {
        title: qsTr("Alignment")
        Txt {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: Ui.dim
            text: qsTr("Print the test label. Its cross belongs in the middle of the paper, with a tick for every millimeter. Move the print until it is.")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Stepper {
                Layout.fillWidth: true; Layout.preferredWidth: 1
                glyph: "→"; unit: "mm"; from: -24; to: 24; value: printer.nudgeX
                show: v => Ui.mm(v); read: t => Math.round(Number.fromLocaleString(Qt.locale(), t) * 8)
                onMoved: value => printer.nudgeX = value
            }
            Stepper {
                Layout.fillWidth: true; Layout.preferredWidth: 1
                glyph: "↓"; unit: "mm"; from: -24; to: 24; value: printer.nudgeY
                show: v => Ui.mm(v); read: t => Math.round(Number.fromLocaleString(Qt.locale(), t) * 8)
                onMoved: value => printer.nudgeY = value
            }
        }
        // Said here and not as the printer's problem, so it's gone with the paper.
        Txt {
            objectName: "testLabelStatus"
            Layout.fillWidth: true
            visible: editor.paper === 2
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: Ui.warn
            text: qsTr("Can't print on endless paper yet, it has no gap to stop at. Choose another paper")
        }
        Btn {
            objectName: "printTestLabel"
            Layout.fillWidth: true
            glyph: "crosshair"
            text: qsTr("Print the test label")
            enabled: editor.paper !== 2 && (printer.state === "ready" || printer.state === "off")
            onClicked: { printer.print(editor.alignmentPage(), 1, editor.paper); sheet.close() }
        }
    }
    Txt {
        visible: sheet.ready
        text: "AiYin D11s · " + printer.firmware + (printer.simulated ? " · " + qsTr("simulated") : "")
        font.pixelSize: 10
        color: Ui.dim
    }
}
