import QtQuick
import QtQuick.Templates as T

T.ToolTip {
    id: tip
    property string keys
    delay: 500
    x: parent ? (parent.width - implicitWidth) / 2 : 0
    y: -implicitHeight - 6
    margins: 6
    padding: 7
    implicitWidth: contentItem.implicitWidth + 14
    implicitHeight: contentItem.implicitHeight + 14
    contentItem: Row {
        spacing: 10
        Txt { text: tip.text; font.pixelSize: Ui.small }
        Txt { text: tip.keys; visible: tip.keys !== ""; font.pixelSize: Ui.small; color: Ui.accent }
    }
    background: Rectangle { color: Ui.bg; border.color: Ui.strong; radius: Ui.corner }
}
