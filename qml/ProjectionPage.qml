import QtQuick
import QtQuick.Layouts
import HeadUnit.Projection

// CarPlay / Android Auto pelo dongle USB. Com o celular conectado, mostra a tela dele.
Item {
    id: page
    readonly property bool connected: projection.state === "connected"

    // ---- Celular projetando
    Item {
        anchors.fill: parent
        visible: page.connected

        ProjectionView {
            id: view
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: strip.left }
            controller: projection
            // Vários dedos (pinça no mapa do Android Auto). No PC, o mouse vale como um dedo.
            MultiPointTouchArea {
                anchors.fill: parent
                mouseEnabled: true
                maximumTouchPoints: 5
                function send(points, state) {
                    const list = []
                    for (let i = 0; i < points.length; ++i) {
                        const p = points[i]
                        list.push({ id: p.pointId, state: state,
                                    x: Math.max(0, Math.min(1, p.x / width)), y: Math.max(0, Math.min(1, p.y / height)) })
                    }
                    projection.touchPoints(list)
                }
                onPressed: points => send(points, "down")
                onUpdated: points => send(points, "move")
                onReleased: points => send(points, "up")
                onCanceled: points => send(points, "up")
            }
        }

        // Atalhos para o celular (o resto se faz na própria tela dele).
        Rectangle {
            id: strip
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
            width: 64
            color: Theme.surface
            Column {
                anchors.centerIn: parent
                spacing: 12
                IconButton { size: 52; fontSize: 22; text: "⌂"; onClicked: projection.key("home") }
                IconButton { size: 52; fontSize: 22; text: "‹"; visible: projection.phoneType === "Android Auto"; onClicked: projection.key("back") }
                // Aceso enquanto o celular ouve o microfone da central (Siri/Assistente ou ligação).
                IconButton { size: 52; fontSize: 18; text: "🎙"; highlighted: projection.micActive; onClicked: projection.key("siri") }
            }
            Text {
                anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 8 }
                text: projection.fps + " fps"; color: Theme.textDim; font.pixelSize: 11
            }
        }
    }

    // ---- Sem celular: estado do dongle
    Card {
        anchors.fill: parent
        anchors.margins: 16
        visible: !page.connected
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width * 0.8
            spacing: 12
            Text { Layout.alignment: Qt.AlignHCenter; text: "⧉"; color: Theme.primary; font.pixelSize: 72 }
            Text {
                Layout.alignment: Qt.AlignHCenter
                text: projection.state === "ready" ? "Dongle pronto" : "Procurando o dongle"
                color: Theme.text; font.pixelSize: Theme.fontTitle
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: Theme.textDim; font.pixelSize: Theme.fontNormal
                text: projection.state === "ready"
                      ? "Conecte o celular: iPhone abre o CarPlay, Android abre o Android Auto. Pelo cabo no dongle, ou sem fio depois de parear pelo Bluetooth."
                      : "Ligue o dongle CarPlay/Android Auto (tipo Carlinkit) numa porta USB da central."
            }
            Text {
                Layout.fillWidth: true
                visible: projection.lastError !== ""
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: projection.lastError; color: Theme.danger; font.pixelSize: Theme.fontSmall
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: Theme.textDim; font.pixelSize: Theme.fontSmall
                text: (projection.simulated ? "Dongle simulado: conecte um celular pela janela Simulador. " : "Dongle USB real. ")
                      + (projection.decoderAvailable ? "" : "Atenção: compilado sem FFmpeg, o vídeo do dongle real não aparece.")
            }
        }
    }
}
