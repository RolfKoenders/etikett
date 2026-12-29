import QtQuick
import QtQuick.Layouts

// One of a few. options: [{ value, text, glyph, hint }]
Rectangle {
    id: control
    property var options: []
    property var value
    signal picked(var value)

    implicitHeight: Ui.control
    implicitWidth: row.implicitWidth + 4
    radius: Ui.corner
    color: Ui.field

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 2
        spacing: 2
        Repeater {
            model: control.options
            Btn {
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: modelData.text ? implicitWidth : 28
                quiet: true
                leftPadding: text ? 7 : 0
                text: modelData.text || ""
                glyph: modelData.glyph || ""
                hint: modelData.hint || ""
                checked: control.value === modelData.value
                onClicked: control.picked(modelData.value)
            }
        }
    }
}
