# Denistone Pedal Creator

The software for the Denistone guitar pedal: its firmware, the effects, the PC tools, and **Denistone Pedal
Creator**, the web app that designs a pedal's chain of effects, builds the firmware for it and flashes it.
Hosted at https://pedal.denistone.tech (deployed from
[denistone-server](https://github.com/buccasam/denistone-server)).

![The pedal](images/pedal_webapp.png)

The pedal's hardware (PCB, enclosure, how to build one) is in
[GuitarPedalSTM32](https://github.com/buccasam/GuitarPedalSTM32), where this code lived until it moved here. It
started as a fork of [GuitarML/GuitarPedalSTM32](https://github.com/GuitarML/GuitarPedalSTM32).

## Quick start

```bash
git clone --recurse-submodules https://github.com/buccasam/denistone-pedal-creator.git
cd denistone-pedal-creator
python3 software/tools/web/serve.py      # then open http://localhost:8000 in Chrome or Edge
```

What each part needs (the Arm toolchain, `make`, `g++`, Python) is in [DEVELOPMENT.md](DEVELOPMENT.md).

## Layout

| | |
|---|---|
| [`software/pedal/`](software/pedal/) | the firmware's own code: platform, effects, the engine that runs a chain, the chains |
| [`software/stm32h7b0vbt6_guitar_pedal/`](software/stm32h7b0vbt6_guitar_pedal/) | the STM32 project and its Makefile (`make CHAIN=<name>`, `make flash`) |
| [`software/tools/web/`](software/tools/web/) | the web app (`serve.py` and the page); how it works for its users: [WORKFLOW.md](software/tools/web/WORKFLOW.md) |
| [`software/tools/render/`](software/tools/render/), [`vpedal/`](software/tools/vpedal/), [`bench/`](software/tools/bench/) | run a chain on the PC: render audio, play through an audio interface, measure CPU costs |
| [`software/deps/`](software/deps/) | code from elsewhere (DaisySP and miniaudio as submodules) |
| `chains/`, `presets/`, `triggers/`, `builds/`, `samples/` | your own files (git-ignored): choose this folder in the web app and it keeps them here |

## Docs

- [DEVELOPMENT.md](DEVELOPMENT.md): setup, building and flashing, debugging, writing and porting effects, the web app
- [ARCHITECTURE.md](ARCHITECTURE.md): how the code is laid out and where it's going
- [software/tools/web/WORKFLOW.md](software/tools/web/WORKFLOW.md): the web app's modes, files and flow

## Licence

MIT ([LICENSE.txt](LICENSE.txt)); code in `software/deps/` keeps its own licence.
