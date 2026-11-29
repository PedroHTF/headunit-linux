import QtQuick
import QtQuick.Window
import QtQuick.Layouts

Window {
    id: root
    // Tamanho e escala em Configurações > Tela (padrão: 1280×720, a tela da central).
    width: settings.screenWidth
    height: settings.screenHeight
    visible: true
    visibility: (startFullscreen || settings.fullscreen) ? Window.FullScreen : Window.Windowed
    title: "HeadUnit — " + width + "×" + height
    color: Theme.background

    // Atalhos de teclado = botões do volante (para testar sem o simulador).
    Shortcut { sequence: "N"; onActivated: app.pressKey("next") }
    Shortcut { sequence: "B"; onActivated: app.pressKey("previous") }
    Shortcut { sequence: "Space"; onActivated: app.pressKey("playpause") }
    Shortcut { sequence: "+"; onActivated: app.pressKey("volup") }
    Shortcut { sequence: "-"; onActivated: app.pressKey("voldown") }
    Shortcut { sequence: "M"; onActivated: app.pressKey("mute") }
    Shortcut { sequence: "F"; onActivated: app.pressKey("mode") }
    Shortcut { sequence: "R"; enabled: !!simVehicle; onActivated: simVehicle.setGearByName(vehicle.gearLabel === "R" ? "P" : "R") }
    Shortcut { sequence: "T"; onActivated: app.pressKey("phone") }
    Shortcut { sequence: "Left"; enabled: !!simVehicle; onActivated: simVehicle.setSteering(vehicle.steeringDeg - 45) }
    Shortcut { sequence: "Right"; enabled: !!simVehicle; onActivated: simVehicle.setSteering(vehicle.steeringDeg + 45) }

    // Logo: ao abrir e, se configurado, toda vez que a ignição liga.
    property bool splash: showSplashOnStart
    property bool wasPowered: vehicle.powered
    property bool cameraSetupOpen: startCameraSetup
    property bool equalizerOpen: startEqualizer
    property bool bluetoothOpen: startBluetooth
    Connections {
        target: vehicle
        function onStateChanged() {
            if (vehicle.powered && !root.wasPowered && logo.onIgnition) root.splash = true
            root.wasPowered = vehicle.powered
        }
    }

    // Margens (moldura da tela) e escala da interface: tudo é desenhado em "pixels de projeto"
    // dentro de `ui` e ampliado/reduzido por settings.uiScale.
    Item {
        id: frame
        anchors.fill: parent
        anchors.leftMargin: settings.marginH
        anchors.rightMargin: settings.marginH
        anchors.topMargin: settings.marginV
        anchors.bottomMargin: settings.marginV
        clip: settings.marginH > 0 || settings.marginV > 0

        Item {
            id: ui
            width: frame.width / settings.uiScale
            height: frame.height / settings.uiScale
            scale: settings.uiScale
            transformOrigin: Item.TopLeft

            RowLayout {
                anchors.fill: parent
                spacing: 0
                layoutDirection: settings.navOnRight ? Qt.RightToLeft : Qt.LeftToRight

                NavRail {
                    id: nav
                    Layout.fillHeight: true
                    Layout.preferredWidth: 96
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    StatusBar {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        currentIndex: nav.currentIndex

                        HomePage { onNavigate: index => nav.currentIndex = index }
                        MediaPage {}
                        RadioPage {}
                        PhonePage { onOpenBluetooth: root.bluetoothOpen = true }
                        VehiclePage {}
                        ProjectionPage {}
                        SettingsPage {
                            onOpenCameraSetup: root.cameraSetupOpen = true
                            onOpenEqualizer: root.equalizerOpen = true
                        onOpenBluetooth: root.bluetoothOpen = true
                            onPreviewLogo: root.splash = true
                        }
                    }
                }
            }

            Loader {
                anchors.fill: parent
                active: app.showReverseCamera && !root.cameraSetupOpen
                sourceComponent: ReverseCameraOverlay {}
            }

            Loader {
                anchors.fill: parent
                active: root.equalizerOpen
                sourceComponent: EqualizerPage { onClosed: root.equalizerOpen = false }
            }

            Loader {
                anchors.fill: parent
                active: root.bluetoothOpen
                sourceComponent: BluetoothPage { onClosed: root.bluetoothOpen = false }
            }

            // Ligação: por cima das telas, abaixo da câmera de ré.
            Loader {
                anchors.fill: parent
                active: phone.callState !== "idle" && !app.showReverseCamera
                sourceComponent: CallOverlay {}
            }

            // Pedido de pareamento Bluetooth: por cima da ligação, abaixo da câmera de ré.
            Loader {
                anchors.fill: parent
                active: bluetooth.pairingRequest.kind !== undefined && !app.showReverseCamera
                sourceComponent: PairingDialog {}
            }

            Loader {
                anchors.fill: parent
                active: root.cameraSetupOpen
                sourceComponent: CameraSetupPage { onClosed: root.cameraSetupOpen = false }
            }

            Loader {
                anchors.fill: parent
                active: root.splash && vehicle.powered && !app.showReverseCamera
                sourceComponent: BootSplash { onFinished: root.splash = false }
            }

            PowerOffOverlay {
                anchors.fill: parent
                visible: !vehicle.powered
            }
        }
    }

    SimulatorWindow {
        mainWindow: root
        visible: showSimulator
    }
}
