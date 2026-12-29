import QtQuick
import QtQuick.Layouts

// A part of the inspector: a word, maybe something beside it, and its content.
ColumnLayout {
    id: section
    property string title
    default property alias content: body.data
    property alias aside: aside.data

    Layout.fillWidth: true
    spacing: 10
    Rectangle { Layout.fillWidth: true; Layout.bottomMargin: 6; implicitHeight: 1; color: Ui.line }
    RowLayout {
        Layout.fillWidth: true
        visible: section.title !== ""
        Txt { Layout.fillWidth: true; text: section.title; color: Ui.dim; elide: Text.ElideRight }
        Row { id: aside; spacing: 4 }
    }
    ColumnLayout { id: body; Layout.fillWidth: true; spacing: 8 }
}
