import QtQuick
import QtQuick.Layouts

// What a print waits for or runs into, wherever it was started.
ColumnLayout {
    id: bars
    // The printer's own window says it already.
    property bool hushed: false
    signal pickPrinter()
    // A layout takes what height it can get, unless told otherwise.
    Layout.fillHeight: false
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
            Btn { visible: printer.nearby.length > 1; text: qsTr("Which one is yours?"); onClicked: bars.pickPrinter() }
            Btn { text: qsTr("Cancel"); onClicked: printer.cancel() }
        }
    }

    // What stands in the way of a print, with what to do about it.
    Rectangle {
        objectName: "problemBar"
        Layout.fillWidth: true
        visible: printer.problem !== "" && !bars.hushed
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
}
