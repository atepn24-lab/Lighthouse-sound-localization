# Lighthouse sound localization and GO voice trigger

Lighthouse combines a five-microphone STM32 sound-localization system with a separate, optional sixth-microphone GO voice-trigger path. The GO path uses an ESP32 for audio acquisition and a host PC for Python keyword recognition; it does not use the five-microphone localization array.

![Lighthouse prototype](docs/hardware/photos/lighthouse-prototype-final.png)

*Lighthouse directional acoustic sprayer prototype.*

## Firmware and software

- **STM32CubeIDE:** STM32F411 firmware at `Core/Src/main.c`, with CubeMX configuration in `Lighthouse.ioc`.
- **ESP32 PlatformIO:** firmware project at [`firmware/esp32/`](firmware/esp32/), configured for the `esp32dev` board and Arduino framework.
- **GO recognition:** Python application, training tools and model checkpoints at [`extensions/go-word-recognition/`](extensions/go-word-recognition/README.md).
- **Project documentation:** see [`docs/README.md`](docs/README.md).

The ESP32 GO path uses UART1 at **115200 baud, 8N1**: **ESP32 GPIO16 TX → STM32 PA10 RX** and **ESP32 GPIO17 RX ← STM32 PA9 TX**. The GO recognition microphone is a sixth microphone, separate from the STM32 five-microphone localization array.

## Target and interfaces

- MCU: STM32F411CEU6 (Black Pill board)
- Audio sensors: 5 × INMP441
- I²S: SPI1/I²S1, SPI2/I²S2 and SPI3/I²S3
- Data format: Philips 24-bit I²S
- Nominal sample-rate setting: 16 kHz (CubeMX reports 15.957 kHz)
- Receive: circular DMA
- Middleware/drivers: STM32 HAL and CMSIS, preserved in `Drivers/`

The channel mapping and pins are documented in [`docs/hardware/microphone-array.md`](docs/hardware/microphone-array.md).

## Import into STM32CubeIDE

1. Select **File → Import → General → Existing Projects into Workspace**.
2. Browse to this directory.
3. Select the detected `Lighthouse` project and finish the import.
4. Build the project using the configuration available in the workspace.

## Files that must remain with the project

Keep the complete project metadata and source tree, including `.project`, `.cproject`, `.mxproject`, `.settings/`, `Lighthouse.ioc`, `Core/`, `Drivers/`, startup source and both linker scripts. Do not copy only `main.c` into a new project.

## Configuration preservation

`Lighthouse.ioc` is included as the saved CubeMX configuration. Do not change clock, I²S, GPIO, DMA or pin assignments as part of documentation or repository cleanup. Avoid generating code from CubeMX unless you intentionally need a hardware-configuration change and have saved a backup.

## Build outputs

Generated `Debug/` and `Release/` directories and compiled artifacts are excluded by the repository `.gitignore`. STM32CubeIDE can recreate them locally.

## Verification note

This is a preserved source/configuration snapshot. It has not been independently built or flashed during packaging. See [development status](docs/development-status.md) for the distinction between implemented code and hardware-verified stages.
