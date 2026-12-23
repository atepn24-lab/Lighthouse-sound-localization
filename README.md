# Lighthouse
<p align="center">
  <strong>Embedded Acoustic Localization & Directional Spraying Prototype</strong><br/>
  <sub>STM32F411 · 5-channel I²S microphone array · GCC-PHAT / TDOA / DOA · ESP32 voice-trigger extension · PyTorch</sub>
</p>

<p align="center">
  <img src="docs/hardware/photos/lighthouse-prototype-final.png" alt="Lighthouse directional acoustic sprayer prototype" width="560"/>
</p>

<p align="center"><em>Physical Lighthouse prototype</em></p>

## Overview

**Lighthouse** is an embedded acoustic-localization prototype designed to estimate the direction of a sound source and orient a water-spraying mechanism toward it.

The primary system uses a circular array of five INMP441 digital MEMS microphones. An STM32F411 acquires the microphone signals through three I²S peripherals and processes them using pairwise GCC-PHAT correlation, time-difference-of-arrival (TDOA) estimation and SRP-PHAT-based direction search. The resulting direction estimate is used by the actuator-control code to steer a stepper-driven mechanism and control the pump.

The repository also contains a separate **GO voice-trigger extension**. It uses a sixth INMP441 microphone connected to an ESP32, with a host computer running a PyTorch keyword-recognition model. This extension is distinct from the five-microphone localization array: it does not calculate TDOA or DOA.

## System architecture

### Five-microphone localization and actuation

```mermaid
flowchart TD
    A[Acoustic event] --> B[5 × INMP441 array]
    B --> C[3 I²S receive peripherals]
    C --> D[Circular DMA acquisition]
    D --> E[Sample reconstruction and filtering]
    E --> F[10 pairwise GCC-PHAT correlations]
    F --> G[TDOA estimates]
    G --> H[SRP-PHAT direction search]
    H --> I[DOA estimate]
    I --> J[Stepper steering]
    J --> K[Pump control]
```

### Separate GO voice-trigger extension

```mermaid
flowchart LR
    A[6th INMP441] --> B[ESP32 audio acquisition]
    B -->|Framed PCM over USB serial| C[Host PC]
    C --> D[Python / PyTorch CNN]
    D -->|GO detection: G| B
    B -->|UART1 · 115200 baud| E[STM32 command handler]
```

The voice-trigger path and the five-microphone localization path are separate subsystems. The ESP32 forwards the one-byte `G` command to the STM32; it does not transmit the sixth microphone's audio into the STM32 localization pipeline.

## Core hardware and interfaces

| Subsystem | Components / configuration |
|---|---|
| Main controller | STM32F411CEU6 Black Pill |
| Localization array | 5 × INMP441 digital MEMS microphones |
| Audio acquisition | I²S1, I²S2 and I²S3; circular DMA |
| Audio format | Philips 24-bit I²S; nominal 16 kHz (CubeMX reports 15.957 kHz) |
| Localization processing | GCC-PHAT, TDOA and SRP-PHAT-style DOA estimation |
| Actuation | Stepper-driven steering mechanism and water pump |
| Voice-trigger controller | ESP32 development board (PlatformIO target: `esp32dev`) |
| Voice-trigger input | 1 additional INMP441 microphone |
| Keyword recognition | Host-side Python application using PyTorch |

### ESP32–STM32 command link

The ESP32 forwards the single-byte `G` command to STM32 USART1 over UART1 at **115200 baud, 8N1**.

| Signal | Connection |
|---|---|
| ESP32 GPIO16 TX | STM32 PA10 / USART1 RX |
| ESP32 GPIO17 RX | STM32 PA9 / USART1 TX |
| Ground | Common GND |

The ESP32–host USB serial connection uses **400000 baud** for framed audio transfer. Detailed packet handling and setup instructions are documented in the [GO recognition guide](extensions/go-word-recognition/README.md).

## Repository structure

```text
.
├── Core/                         # STM32 application source
├── Drivers/                      # STM32 HAL and CMSIS dependencies
├── firmware/
│   └── esp32/                    # ESP32 PlatformIO project
├── extensions/
│   └── go-word-recognition/      # Python, PyTorch models and scripts
├── docs/
│   ├── algorithms/               # Localization processing notes
│   ├── architecture/             # System architecture
│   ├── hardware/
│   │   ├── cad/                  # Fusion 360, STEP and STL models
│   │   ├── photos/               # Prototype and hardware photographs
│   │   └── videos/               # Demonstration recordings
│   ├── presentation/             # Project presentation
│   └── verification/             # Validation plan and test records
├── tools/
│   └── audio_capture/            # Audio capture utility
├── archive/                      # Historical development snapshots
└── Lighthouse.ioc                # STM32CubeMX configuration
```

## Getting started

### 1. STM32 firmware — STM32CubeIDE

1. Open STM32CubeIDE.
2. Select **File → Import → General → Existing Projects into Workspace**.
3. Select the repository root and import the detected Lighthouse project.
4. Build using the project configuration.

Keep the project metadata, `Lighthouse.ioc`, `Core/`, `Drivers/`, startup files and linker scripts together. The saved CubeMX configuration is part of the project; do not regenerate it merely for repository cleanup.

### 2. ESP32 firmware — PlatformIO

Open `firmware/esp32/` as a PlatformIO project. With PlatformIO Core installed:

```bash
cd firmware/esp32
pio run
pio run --target upload
pio device monitor --baud 400000
```

The project configuration selects the `esp32dev` board and Arduino framework. Confirm the correct serial upload port before flashing.

### 3. GO recognition — Python / PyTorch

The Python environment and live-detector instructions are maintained in the [GO recognition README](extensions/go-word-recognition/README.md).

A typical setup on macOS or Linux is:

```bash
cd extensions/go-word-recognition
python -m venv .venv
source .venv/bin/activate
python -m pip install --upgrade pip
pip install -r requirements.txt

# Set this to the ESP32 USB serial device on your computer.
export LIGHTHOUSE_GO_SERIAL_PORT=/dev/cu.usbserial-XXXX
python detect_go.py
```

On Windows, set `LIGHTHOUSE_GO_SERIAL_PORT` to the appropriate COM port before running the detector. Close other serial monitors that may be using the ESP32 port.

The public speech-command corpus and personal audio recordings are not included in the repository. Dataset preparation, training and model-adaptation steps are described in the [GO recognition guide](extensions/go-word-recognition/README.md).

## Design files and project media

### CAD models

The mechanical design is available in three formats:

- [Fusion 360 source (`.f3d`)](docs/hardware/cad/LighthouseCAD.f3d) — editable native design.
- [STEP model (`.step`)](docs/hardware/cad/LighthouseCAD.step) — neutral CAD exchange format.
- [STL model (`.stl`)](docs/hardware/cad/LighthouseCAD.stl) — mesh export for 3D-printing workflows.

### Prototype photographs

<p align="center">
  <img src="docs/hardware/photos/circuitfromtop.jpeg" alt="Lighthouse hardware photograph" width="31%"/>
  <img src="docs/hardware/photos/circuit.jpeg" alt="Lighthouse hardware photograph" width="31%"/>
  <img src="docs/hardware/photos/stepper.jpeg" alt="Lighthouse actuator photograph" width="31%"/>
</p>

See the full [hardware photo collection](docs/hardware/photos/).

### Demonstration videos

- [System demonstration](docs/hardware/videos/demo.mov)
- [GO voice-trigger demonstration](docs/hardware/videos/go.mov)

### Project presentation

[Open the PowerPoint presentation](docs/presentation/lighthouse_project_presentation.pptx).

## Technical documentation

| Document | Description |
|---|---|
| [System architecture](docs/architecture/system-architecture.md) | Subsystem boundaries and signal paths |
| [Localization pipeline](docs/algorithms/localization-pipeline.md) | Acquisition, GCC-PHAT, TDOA and DOA processing |
| [Microphone array and wiring](docs/hardware/microphone-array.md) | Channel assignment, MCU pins and array geometry |
| [Bill of materials](docs/hardware/bill-of-materials.md) | Identified hardware and items requiring confirmation |
| [GO recognition extension](extensions/go-word-recognition/README.md) | Audio protocol, CNN, setup and inference |
| [Development status](docs/development-status.md) | Implementation notes and available verification evidence |
| [Validation plan](docs/verification/validation-plan.md) | Test sequence and evidence requirements |
| [Documentation index](docs/README.md) | Full technical-documentation index |

## Reproducibility and validation

This repository brings together the STM32 and ESP32 firmware, host-side recognition software, model checkpoints, CAD exports, photographs, videos and project documentation.

Implementation details should be distinguished from measured validation results. In particular, the STM32 source includes the multi-I²S localization pipeline, while the supplied records identify inter-stream timing calibration and repeatable DOA measurements as items requiring explicit evidence. The GO model checkpoint metrics are stored metadata; the original training datasets and split manifests are not included for independent reproduction.

For the current evidence and known limitations, see the [development status](docs/development-status.md), [validation plan](docs/verification/validation-plan.md) and [model artifact notes](extensions/go-word-recognition/models/README.md).
