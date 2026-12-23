# Optional extension: “GO” keyword recognition

This directory contains Lighthouse's separate speech-command path. It recognizes the spoken word **“GO”** using a sixth INMP441 microphone connected to the ESP32 PlatformIO firmware in [`firmware/esp32/`](../../firmware/esp32/). It is separate from the five-microphone STM32 acoustic-localization path and does not use GCC-PHAT, TDOA, or DOA.

## Functional overview

```mermaid
flowchart LR
    A[6th INMP441] --> B[ESP32 audio acquisition]
    B -->|framed 16 kHz mono PCM over USB serial| C[Host PC / Python]
    C --> D[Frame validation: sync, sequence, CRC16]
    D --> E[1-second audio window]
    E --> F[40-bin log-Mel spectrogram]
    F --> G[2-class CNN: NOT_GO / GO]
    G -->|GO probability ≥ 0.95| H[Send G over serial]
    H --> I[ESP32 forwards command]
    I --> J[STM32 UART1 command input]
```

The Python live detector uses 16 kHz, signed 16-bit mono PCM. It validates ESP32 audio frames using the `AA 55` sync bytes, packet type `0x01`, a 32-bit sequence number, a 256-sample payload and CRC-16/CCITT. The model evaluates one-second windows, advanced every 0.25 seconds. A trigger requires a GO probability of at least `0.95`, subject to a one-second cooldown. The script sends `G` to the ESP32, which forwards it to STM32 UART1. The UART is **115200 baud, 8N1**: **ESP32 GPIO16 TX → STM32 PA10 RX** and **ESP32 GPIO17 RX ← STM32 PA9 TX**.

The matching ESP32 PlatformIO source is included at `firmware/esp32/platformio.ini` and `firmware/esp32/src/main.cpp`. The Python detector uses 400000 baud over USB serial with the ESP32; the inter-controller UART uses 115200 baud, 8N1.

## Folder contents

```text
go-word-recognition/
├── README.md
├── requirements.txt
├── prepare_go_dataset.py
├── train.py
├── adapt_model.py
├── inference.py
├── detect_go.py
├── models/
│   ├── best_go_cnn.pth
│   ├── final_go_cnn.pth
│   ├── adapted_go_cnn.pth
│   ├── accuracy_curve.png
│   └── loss_curve.png
├── scripts/
│   ├── prepare_binary_dataset.py
│   ├── record_training_data.py
│   ├── inspect_dataset.py
│   ├── test_pytorch_dataset.py
│   ├── visualize_audio.py
│   └── visualize_spectrogram.py
└── dataset/                  # local data only; ignored by Git
```

## Environment setup

Use Python 3.10 or newer. From this directory, create a virtual environment and install dependencies:

```bash
python -m venv .venv
# Windows PowerShell
.venv\Scripts\Activate.ps1
# macOS / Linux: source .venv/bin/activate
python -m pip install --upgrade pip
pip install -r requirements.txt
```

Install matching versions of `torch` and `torchaudio` for your Python and operating-system combination. If GPU support is desired, install the PyTorch build appropriate for that GPU; CPU inference is also supported by the scripts.

## Data preparation and training

The data files are intentionally not included. The source archive supplied for this extension contained code, checkpoints and plots, but no WAV dataset or split manifests.

1. `python prepare_go_dataset.py` downloads the TensorFlow Speech Commands v0.02 archive into `dataset/` and extracts the `GO` recordings to `dataset/speech_commands/go/`.
2. `python scripts/prepare_binary_dataset.py` uses the downloaded `dataset/speech_commands_v0.02.tar.gz` archive to prepare the binary `GO` / `NOT_GO` train, validation and test directories at `dataset/binary_speech_commands/`.
3. `python train.py` trains the CNN and writes checkpoints / curves under `models/`.
4. To adapt the model to the project's own INMP441 microphone, record examples with `python scripts/record_training_data.py`. This requires a compatible ESP32 serial-audio firmware.
5. `python adapt_model.py` fine-tunes using the public and personal datasets.

The data-preparation helpers assume network access for the public Speech Commands archive. Personal recordings should be collected with consent and should not be committed to a public repository unless all speakers have agreed to publication.

## Running inference

Offline WAV classification:

```bash
python inference.py path/to/audio.wav
```

This script loads `models/best_go_cnn.pth`. Its input is expected to be mono, 16-bit PCM, 16 kHz audio.

Live ESP32 detection:

```bash
# Windows PowerShell example
$env:LIGHTHOUSE_GO_SERIAL_PORT = "COM5"
python detect_go.py
```

On macOS / Linux, set `LIGHTHOUSE_GO_SERIAL_PORT` to the relevant serial device path. Close other serial monitors first. `detect_go.py` loads `models/adapted_go_cnn.pth` and uses the framed audio protocol described above. The serial baud rate is currently configured as 400000 in the supplied scripts.

The training-data recorder is a separate older/simple stream workflow: it sends `X`, then `S`, waits for a `STREAMING` line and reads raw 16-bit samples. It does not use the framed CRC packet parser in `detect_go.py`; these scripts therefore require ESP32 firmware behavior that matches their respective protocols.

## Model architecture and audio features

The supplied CNN has three convolutional blocks (8, 16 and 32 channels), batch normalization, max pooling, adaptive average pooling to 4 × 4, a 64-unit fully connected layer, dropout and a two-class output layer. The input is a normalized log-Mel spectrogram with 40 Mel bands. The scripts use a 400-sample FFT/window, a 160-sample hop, and a 20–8000 Hz Mel range at 16 kHz. Class indices are `0 = NOT_GO` and `1 = GO`.

## Supplied checkpoint metadata

See [`models/README.md`](models/README.md). Stored metrics are reported as checkpoint metadata only; they have not been independently reproduced during packaging and should not be interpreted as a guarantee of live recognition performance.

## Important limitations and reproducibility notes

- No public or personal dataset is included. Download / record the datasets locally.
- The matching ESP32 firmware is included at `firmware/esp32/`; the public and personal audio datasets are not included.
- The `record_training_data.py` path uses a simpler raw-audio streaming exchange, different from the framed protocol in `detect_go.py`; use a matching ESP32 firmware version for each script.
- The serial port is configurable through `LIGHTHOUSE_GO_SERIAL_PORT`; default is `COM3`.
- The supplied checkpoint scores are not independently verified test evidence in this repository.
- This is an experimental host-side keyword detector, not a safety-critical voice-control system. Do not use it as the only safeguard for a pump or moving mechanism.
