import QtQuick
import QtQuick.Layouts

Sheet {
    id: sheet
    title: qsTr("Wi-Fi code")
    onOpened: network.forceActiveFocus()

    function done() {
        if (!network.text)
            return
        editor.set("text", etikett.wifiCode(network.text, password.text, hiddenNetwork.checked))
        password.text = ""
        close()
    }

    Txt { Layout.preferredWidth: 380; wrapMode: Text.Wrap; color: Ui.dim; text: qsTr("Whoever scans it joins the network. The password can be read from the code by anyone who sees it.") }
    Field { id: network; Layout.fillWidth: true; glyph: "wifi"; placeholderText: qsTr("Network name"); onAccepted: password.forceActiveFocus() }
    Field { id: password; Layout.fillWidth: true; glyph: "key-round"; placeholderText: qsTr("Password, or nothing for an open network"); onAccepted: sheet.done() }
    Toggle { id: hiddenNetwork; Layout.fillWidth: true; text: qsTr("The network is hidden") }
    Btn { Layout.alignment: Qt.AlignRight; primary: true; text: qsTr("Make the code"); enabled: network.text !== ""; onClicked: sheet.done() }
}
