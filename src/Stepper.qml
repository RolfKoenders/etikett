import QtQuick
import QtQuick.Layouts

// A number to type, step, or turn with the wheel.
Rectangle {
    id: control
    property int value: 0
    property int from: 0
    property int to: 99
    property int step: 1
    property string unit
    property string glyph
    // How the number shows and reads; whole by default.
    property var show: v => String(v)
    property var read: t => parseInt(t)
    property alias input: typed
    property string name: glyph
    signal moved(int value)

    function move(to_) {
        const v = Math.max(from, Math.min(to, to_))
        if (v !== value)
            moved(v)
    }

    implicitWidth: 112
    implicitHeight: Ui.control
    radius: Ui.corner
    color: Ui.field
    border.color: typed.activeFocus ? Ui.accent : "transparent"
    opacity: enabled ? 1 : 0.38

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Btn {
            quiet: true; glyph: "minus"; glyphSize: 12; focusPolicy: Qt.NoFocus
            Layout.preferredWidth: 28; Layout.fillHeight: true
            autoRepeat: true
            enabled: control.value > control.from
            onClicked: control.move(control.value - control.step)
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Row {
                anchors.centerIn: parent
                spacing: 5
                Txt { visible: control.glyph !== ""; text: control.glyph; color: Ui.dim }
                TextInput {
                    id: typed
                    text: control.show(control.value)
                    color: Ui.text
                    font.family: Ui.mono
                    font.pixelSize: Ui.size
                    selectionColor: Ui.accent
                    selectedTextColor: Ui.accentInk
                    selectByMouse: true
                    activeFocusOnTab: true
                    Accessible.role: Accessible.SpinBox
                    Accessible.name: control.name
                    onActiveFocusChanged: if (activeFocus) selectAll()
                    onEditingFinished: {
                        const v = control.read(text)
                        if (!isNaN(v))
                            control.move(v)
                        text = Qt.binding(() => control.show(control.value))
                    }
                    Keys.onUpPressed: { control.move(control.value + control.step); text = Qt.binding(() => control.show(control.value)) }
                    Keys.onDownPressed: { control.move(control.value - control.step); text = Qt.binding(() => control.show(control.value)) }
                }
                Txt { visible: control.unit !== ""; text: control.unit; color: Ui.dim }
            }
        }
        Btn {
            quiet: true; glyph: "plus"; glyphSize: 12; focusPolicy: Qt.NoFocus
            Layout.preferredWidth: 28; Layout.fillHeight: true
            autoRepeat: true
            enabled: control.value < control.to
            onClicked: control.move(control.value + control.step)
        }
    }
    // Only while it is being edited, or scrolling the panel would change it.
    WheelHandler {
        enabled: typed.activeFocus
        acceptedDevices: PointerDevice.Mouse
        onWheel: event => control.move(control.value + (event.angleDelta.y > 0 ? control.step : -control.step))
    }
}
