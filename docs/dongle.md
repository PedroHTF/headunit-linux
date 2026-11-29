# CarPlay / Android Auto pelo dongle USB

No caminho Linux não existe Zlink: a projeção vem de um **dongle USB** do tipo Carlinkit
(VID `0x1314`, PID `0x1520`/`0x1521`). O dongle faz a autenticação com o iPhone/Android e
entrega vídeo H.264 e áudio PCM; a central só mostra o vídeo, toca o áudio e devolve os toques.

O protocolo segue a engenharia reversa do projeto aberto
[node-CarPlay](https://github.com/rhysmorgan134/node-CarPlay) (MIT): cabeçalho de 16 bytes
(`0x55AA55AA`, tamanho, tipo, ~tipo), mensagem `Open` com o tamanho do vídeo, heartbeat a cada 2 s.

> **Situação:** testado com o dongle **simulado**. Com um dongle real ainda **não foi testado**.
> Espere ajustes na primeira vez.

## Usar no PC

| Como | Comando |
|---|---|
| Dongle simulado (padrão) | `headunit` → janela Simulador → "Dongle CarPlay / Android Auto" → iPhone / Android |
| Dongle real | `headunit --dongle usb` (ou desligue "Dongle simulado" no Simulador) |
| Captura com celular simulado | `headunit --page 5 --projection carplay` |

Na tela **Projeção**, toque e arraste funcionam como na tela do celular. Na faixa da direita
ficam ⌂ (início do celular), ‹ (voltar, Android Auto) e 🎙 (Siri / Assistente). Quando o
celular toca mídia, os botões próxima/anterior/play do volante passam a controlá-lo.

## Dongle real

Precisa de duas bibliotecas na compilação (o CMake avisa se faltarem):

- **libusb 1.0**: comunicação USB. Sem ela, só o dongle simulado existe.
- **FFmpeg** (libavcodec, libavutil, libswscale): decodifica o vídeo H.264. Sem ela, o
  celular conecta mas a tela fica preta.

### Linux

```bash
sudo apt install pkg-config libusb-1.0-0-dev libavcodec-dev libavutil-dev libswscale-dev
```

Permissão para usar o dongle sem ser root (arquivo `/etc/udev/rules.d/52-carlinkit.rules`):

```
SUBSYSTEM=="usb", ATTR{idVendor}=="1314", ATTR{idProduct}=="152[01]", MODE="0666"
```

Depois: `sudo udevadm control --reload-rules` e reconecte o dongle.

### Windows

- O pacote do CI (`headunit-windows`) **já inclui** o libusb 1.0.27 e o FFmpeg (LGPL, builds
  do BtbN): o dongle real funciona com `headunit.exe --dongle usb`.
- Falta só o driver: instale o **WinUSB** para o dongle com o [Zadig](https://zadig.akeo.ie/)
  (Options → List All Devices → dongle `1314:1520`/`1314:1521` → WinUSB → Replace Driver).
  Passo a passo também no `LEIA-ME-windows.txt` do pacote.
- Para compilar no Qt Creator com o dongle real: baixe os mesmos pacotes
  ([libusb-1.0.27.7z](https://github.com/libusb/libusb/releases/download/v1.0.27/libusb-1.0.27.7z) e
  [FFmpeg LGPL shared](https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-lgpl-shared.zip)),
  extraia (ex.: `C:\deps\libusb` e `C:\deps\ffmpeg`) e, em *Projects → Build → CMake*, defina
  `HEADUNIT_LIBUSB_ROOT=C:/deps/libusb` e `HEADUNIT_FFMPEG_ROOT=C:/deps/ffmpeg`. As DLLs são
  copiadas para junto do `.exe` ao compilar.

## Microfone e multitoque

- **Microfone:** quando o celular abre a Siri/Assistente ou uma ligação, o dongle manda um
  comando de áudio (`SiriStart` / `PhonecallStart`). A central abre o microfone padrão
  (16 kHz, mono, 16 bits) e envia o áudio em pedaços de 20 ms (`AudioData` com
  decodeType 5 e audioType 3, como o node-CarPlay). Fecha no `SiriStop` / `PhonecallStop` ou
  quando o celular sai. O botão 🎙 da tela Projeção fica aceso enquanto o celular escuta.
  No dongle simulado, tocar em 🎙 abre uma "Siri" de 4 s que mostra quanto áudio chegou.
- **Multitoque:** com Android Auto, cada toque vai na mensagem `MultiTouch` (0x17) com todos
  os dedos na tela (x/y de 0 a 1, ação 1 = encostou, 2 = moveu, 0 = soltou): dá para fazer
  pinça no mapa. No CarPlay continua o toque simples (`Touch`, um dedo), que é o que o
  node-CarPlay usa para ele.

## O que ainda falta

- Testar com dongle real e ajustar os tempos da inicialização (e conferir o microfone e o
  multitoque no aparelho).
