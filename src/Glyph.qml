import QtQuick

// One of Lucide's symbols in any color.
Image {
    property string name
    property color color: Ui.text
    property int size: 16

    width: size
    height: size
    sourceSize: Qt.size(size, size)
    source: name ? "image://etikett/symbol/" + name + "/" + Ui.hex(color) : ""
    fillMode: Image.PreserveAspectFit
}
