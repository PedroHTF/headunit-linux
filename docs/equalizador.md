# Equalizador (Linux / PipeWire)

O equalizador de 10 bandas (Configurações → Áudio → Equalizador) **altera o som de verdade**
no Linux com PipeWire. No Windows e em PCs sem PipeWire, os ajustes só são guardados.

## Como funciona

Ao abrir, o app (`src/audio/PipeWireEqualizer`) grava `headunit-eq.conf` na pasta de
configuração (`~/.config/HeadUnit/`) e sobe um processo `pipewire -c headunit-eq.conf` com um
**filter-chain**:

```
apps -> [saída virtual "Equalizador da central" (headunit_eq)]
     -> loudness grave (80 Hz) -> 10 filtros de pico (31 Hz ... 16 kHz, Q 1,41)
     -> loudness agudo (10 kHz) -> saída real (alto-falantes)
```

- A saída do equalizador vira a **saída padrão** (`wpctl set-default`): mídia, rádio, áudio do
  dongle e o que mais tocar passam por ela.
- Cada ajuste na tela vai **ao vivo**, sem cortar o som, com
  `pw-cli set-param <id> Props '{ params = [ "eq1:Gain" 3.0 ... ] channelVolumes = [ e d ] }'`.
- **Loudness**: +6 dB nos graves e +4 dB nos agudos.
- **Balanço**: volume de cada canal (esquerdo/direito) da saída do equalizador.
- **Fader** (frente/trás): precisa de 4 canais; fica para o DSP da central.
- Ao fechar o app, o processo do filtro acaba e o PipeWire volta à saída anterior.

Precisa de `pipewire`, `pipewire-bin` (`pw-cli`, `pw-dump`) e `wireplumber` (`wpctl`).
`HEADUNIT_EQ=off` desliga o filtro (só guarda os ajustes).

## Conferir

```bash
pw-dump | grep -A3 '"node.name": "headunit_eq"'   # a saída do equalizador existe?
wpctl status | grep -i equalizador                 # é a padrão (marcada com *)?
```

Validado num PipeWire 1.0 de verdade (sem placa de som): o nó sobe com a configuração gerada e
os ganhos, o loudness e o balanço mudam pelo `set-param`. Falta ouvir no carro.

## Testes

`tests/tst_pw_equalizer.cpp`: texto da configuração (10 filtros, ligações, nomes), parâmetros,
balanço, e o fluxo com comandos falsos (sobe, espera o nó, torna padrão, junta várias mudanças
num `set-param` só).
