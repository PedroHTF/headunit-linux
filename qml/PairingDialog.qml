import QtQuick
import QtQuick.Layouts

// Pedido de pareamento Bluetooth: aparece por cima de tudo (menos a câmera de ré).
Rectangle {
    id: root
    readonly property var req: bluetooth.pairingRequest
    color: Theme.dark ? "#CC000000" : "#99000000"
    MouseArea { anchors.fill: parent }

    Card {
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 620)
        height: content.implicitHeight + 48
        padding: 24
        ColumnLayout {
            id: content
            anchors.fill: parent
            spacing: 14
            Text { text: "Pareamento Bluetooth"; color: Theme.primary; font.pixelSize: Theme.fontLarge }
            Text {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                color: Theme.text; font.pixelSize: Theme.fontNormal
                text: root.req.kind === "confirm" ? "Confira se \"" + root.req.name + "\" mostra este código:"
                    : root.req.kind === "display" ? "Digite este código em \"" + root.req.name + "\":"
                    : "\"" + root.req.name + "\" quer se conectar à central."
            }
            Text {
                Layout.alignment: Qt.AlignHCenter
                visible: root.req.code !== undefined && root.req.code !== ""
                text: root.req.code || ""
                color: Theme.text; font.pixelSize: 56; font.bold: true; font.letterSpacing: 6
            }
            Text {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                visible: root.req.kind === "confirm"
                text: "Toque em Parear aqui e também no celular."
                color: Theme.textDim; font.pixelSize: Theme.fontSmall
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 12
                IconButton {
                    width: 150; height: 52; radius: 14; fontSize: 17
                    text: root.req.kind === "display" ? "Cancelar" : "Recusar"
                    onClicked: bluetooth.rejectPairing()
                }
                IconButton {
                    visible: root.req.kind !== "display"
                    width: 150; height: 52; radius: 14; fontSize: 17; highlighted: true
                    text: root.req.kind === "authorize" ? "Permitir" : "Parear"
                    onClicked: bluetooth.acceptPairing()
                }
            }
        }
    }
}
