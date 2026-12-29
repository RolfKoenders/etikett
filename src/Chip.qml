import QtQuick

// A small button that narrows down what is shown.
Btn {
    id: control
    implicitHeight: 26
    leftPadding: 10
    contentItem: Txt {
        text: control.text
        font.pixelSize: 12
        color: control.checked ? Ui.accent : Ui.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
