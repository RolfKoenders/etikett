import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T

// Everything that opens over the window.
T.Popup {
    id: sheet
    property string title
    default property alias content: body.data
    property alias spacingInside: body.spacing

    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.round((parent.height - height) / 2)
    margins: 16
    padding: 20
    modal: true
    focus: true
    implicitWidth: contentWidth + leftPadding + rightPadding
    implicitHeight: contentHeight + topPadding + bottomPadding
    contentWidth: body.implicitWidth
    contentHeight: body.implicitHeight

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 110 }
        NumberAnimation { property: "scale"; from: 0.985; to: 1; duration: 140; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 80 } }

    T.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, theme.light ? 0.25 : 0.5) }
    background: Rectangle { color: Ui.bg; border.color: Ui.strong; radius: Ui.radius }

    contentItem: ColumnLayout {
        id: body
        spacing: 12
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        RowLayout {
            Layout.fillWidth: true
            visible: sheet.title !== ""
            Txt { Layout.fillWidth: true; text: sheet.title; font.pixelSize: 16; font.bold: true; elide: Text.ElideRight }
            Btn { quiet: true; glyph: "x"; hint: qsTr("Close"); keys: "Esc"; focusPolicy: Qt.NoFocus; onClicked: sheet.close() }
        }
    }
}
