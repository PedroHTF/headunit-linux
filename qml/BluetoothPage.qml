import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Aparelhos Bluetooth: ligar, ficar visível, procurar, parear, conectar e esquecer.
Rectangle {
    id: root
    signal closed()
    color: Theme.background
    MouseArea { anchors.fill: parent }

    function stateText(d) {
        if (bluetooth.busyAddress === d.address) return d.paired ? "Conectando…" : "Pareando…"
        if (d.connected) return "Conectado"
        if (d.paired) return "Pareado"
        return d.rssi ? "Disponível · sinal " + (d.rssi > -60 ? "forte" : d.rssi > -75 ? "médio" : "fraco") : "Disponível"
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Text { text: "Bluetooth"; color: Theme.primary; font.pixelSize: Theme.fontTitle }
            Text {
                Layout.fillWidth: true
                text: !bluetooth.available ? "sem adaptador" : bluetooth.powered ? "visível como \"" + bluetooth.adapterName + "\"" : "desligado"
                color: Theme.textDim; font.pixelSize: Theme.fontSmall
                opacity: bluetooth.discoverable || !bluetooth.powered || !bluetooth.available ? 1 : 0
            }
            Text { text: "Ligado"; color: Theme.text; font.pixelSize: Theme.fontNormal }
            Switch {
                checked: bluetooth.powered
                enabled: bluetooth.available
                onToggled: bluetooth.setPowered(checked)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            IconButton {
                width: 230; height: 44; radius: 12; fontSize: 15
                text: bluetooth.discoverable ? "◉ Visível para celulares" : "Ficar visível"
                highlighted: bluetooth.discoverable
                enabled: bluetooth.available
                onClicked: bluetooth.setDiscoverable(!bluetooth.discoverable)
            }
            IconButton {
                width: 230; height: 44; radius: 12; fontSize: 15
                text: bluetooth.discovering ? "Procurando… (parar)" : "⟳ Procurar aparelhos"
                enabled: bluetooth.available
                onClicked: bluetooth.discovering ? bluetooth.stopDiscovery() : bluetooth.startDiscovery()
            }
            BusyIndicator { running: bluetooth.discovering; visible: running; Layout.preferredHeight: 40; Layout.preferredWidth: 40 }
            Item { Layout.fillWidth: true }
            IconButton {
                visible: !!simBluetooth
                width: 210; height: 44; radius: 12; fontSize: 14
                text: "Simular pedido do celular"
                onClicked: simBluetooth.simulateIncomingPairing()
            }
        }

        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: bluetooth.status !== "" ? bluetooth.status
                  : "Para parear: toque em \"Ficar visível\" e escolha \"" + bluetooth.adapterName + "\" no celular, ou procure aqui e toque em Parear."
            color: bluetooth.status !== "" ? Theme.primary : Theme.textDim
            font.pixelSize: Theme.fontSmall
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: 8
            ListView {
                id: list
                anchors.fill: parent
                clip: true
                spacing: 6
                model: bluetooth.devices
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    required property var modelData
                    width: list.width
                    height: 64; radius: 12
                    color: Theme.surface
                    border.width: Theme.borderWidth; border.color: Theme.outline
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14; anchors.rightMargin: 10
                        spacing: 10
                        Text {
                            text: modelData.phone ? "✆" : (modelData.icon.indexOf("audio") === 0 ? "♫" : "ᛒ")
                            color: modelData.connected ? Theme.primary : Theme.textDim
                            font.pixelSize: 26
                            Layout.preferredWidth: 30
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.name; color: Theme.text; font.pixelSize: Theme.fontNormal; font.bold: modelData.connected }
                            Text { text: root.stateText(modelData) + "  ·  " + modelData.address; color: modelData.connected ? Theme.secondary : Theme.textDim; font.pixelSize: Theme.fontSmall }
                        }
                        IconButton {
                            visible: !modelData.paired
                            width: 120; height: 44; radius: 12; fontSize: 15; highlighted: true
                            text: "Parear"
                            enabled: bluetooth.busyAddress === ""
                            onClicked: bluetooth.pair(modelData.address)
                        }
                        IconButton {
                            visible: modelData.paired
                            width: 140; height: 44; radius: 12; fontSize: 15
                            text: modelData.connected ? "Desconectar" : "Conectar"
                            highlighted: !modelData.connected
                            enabled: bluetooth.busyAddress === ""
                            onClicked: modelData.connected ? bluetooth.disconnectDevice(modelData.address) : bluetooth.connectDevice(modelData.address)
                        }
                        IconButton {
                            visible: modelData.paired
                            width: 110; height: 44; radius: 12; fontSize: 15
                            text: "Esquecer"
                            onClicked: bluetooth.removeDevice(modelData.address)
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    width: parent.width * 0.8
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: bluetooth.available ? "Nenhum aparelho. Toque em \"Procurar aparelhos\"." : "Nenhum adaptador Bluetooth encontrado."
                    color: Theme.textDim; font.pixelSize: Theme.fontNormal
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Pareado e conectado, o celular vira o telefone da central (ligações e agenda). " +
                      (bluetooth.simulated ? "Bluetooth simulado." : "BlueZ.")
                color: Theme.textDim; font.pixelSize: Theme.fontSmall
            }
            IconButton { width: 140; height: 44; radius: 12; fontSize: 15; highlighted: true; text: "Concluir"; onClicked: { bluetooth.stopDiscovery(); root.closed() } }
        }
    }
}
