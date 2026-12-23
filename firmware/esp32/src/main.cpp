#include <Arduino.h>
#include <driver/i2s.h>

// ============================================================
// INMP441
// ============================================================

#define I2S_PORT I2S_NUM_0

#define I2S_SCK 18
#define I2S_WS  19
#define I2S_SD  22

// ============================================================
// SERIAL / AUDIO
// ============================================================

// USB serial: ESP32 <-> Mac/Python
#define BAUD_RATE 400000

// Hardware UART1: ESP32 -> STM32 Blackpill
#define STM32_BAUD 115200
#define STM32_RX   17
#define STM32_TX   16

#define SAMPLE_RATE 16000
#define CHUNK_SAMPLES 256

// ============================================================
// PACKET PROTOCOL
// ============================================================

#define SYNC_1 0xAA
#define SYNC_2 0x55
#define PACKET_TYPE_AUDIO 0x01
#define PAYLOAD_BYTES (CHUNK_SAMPLES * sizeof(int16_t))
#define HEADER_BYTES 9
#define CRC_BYTES 2
#define FRAME_BYTES (HEADER_BYTES + PAYLOAD_BYTES + CRC_BYTES)

// ============================================================
// I2S SETUP
// ============================================================

void setupI2S()
{
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
        .sample_rate = SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,

        // INMP441 L/R tied to GND -> LEFT channel
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,

        .communication_format = I2S_COMM_FORMAT_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = CHUNK_SAMPLES,
        .use_apll = false,
        .tx_desc_auto_clear = false,
        .fixed_mclk = 0
    };

    i2s_pin_config_t pin_config = {
        .bck_io_num = I2S_SCK,
        .ws_io_num = I2S_WS,
        .data_out_num = I2S_PIN_NO_CHANGE,
        .data_in_num = I2S_SD
    };

    esp_err_t err = i2s_driver_install(
        I2S_PORT,
        &i2s_config,
        0,
        NULL
    );

    if (err != ESP_OK) {
        Serial.printf("I2S driver install failed: %d\n", err);
        while (true) {
            delay(1000);
        }
    }

    err = i2s_set_pin(I2S_PORT, &pin_config);

    if (err != ESP_OK) {
        Serial.printf("I2S pin setup failed: %d\n", err);
        while (true) {
            delay(1000);
        }
    }

    i2s_zero_dma_buffer(I2S_PORT);
}

// ============================================================
// CRC16-CCITT
// ============================================================

uint16_t crc16_ccitt(const uint8_t *data, size_t length)
{
    uint16_t crc = 0xFFFF;

    for (size_t i = 0; i < length; i++) {
        crc ^= (uint16_t)data[i] << 8;

        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x8000) {
                crc = (crc << 1) ^ 0x1021;
            } else {
                crc <<= 1;
            }
        }
    }

    return crc;
}

// ============================================================
// LITTLE-ENDIAN HELPERS
// ============================================================

void write_u16_le(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)(value & 0xFF);
    dst[1] = (uint8_t)((value >> 8) & 0xFF);
}

void write_u32_le(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value & 0xFF);
    dst[1] = (uint8_t)((value >> 8) & 0xFF);
    dst[2] = (uint8_t)((value >> 16) & 0xFF);
    dst[3] = (uint8_t)((value >> 24) & 0xFF);
}

// ============================================================
// SEND ONE AUDIO FRAME
// ============================================================

bool sendAudioFrame(const int16_t *pcm, uint32_t sequence)
{
    uint8_t header[HEADER_BYTES];

    header[0] = SYNC_1;
    header[1] = SYNC_2;
    header[2] = PACKET_TYPE_AUDIO;
    write_u32_le(&header[3], sequence);
    write_u16_le(&header[7], PAYLOAD_BYTES);

    uint16_t crc = 0xFFFF;
    crc = crc16_ccitt(&header[2], HEADER_BYTES - 2);

    for (size_t i = 0; i < PAYLOAD_BYTES; i++) {
        uint8_t byte = ((const uint8_t *)pcm)[i];

        crc ^= (uint16_t)byte << 8;

        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x8000) {
                crc = (crc << 1) ^ 0x1021;
            } else {
                crc <<= 1;
            }
        }
    }

    uint8_t crc_bytes[CRC_BYTES];
    write_u16_le(crc_bytes, crc);

    size_t written = 0;

    written += Serial.write(header, sizeof(header));
    written += Serial.write((const uint8_t *)pcm, PAYLOAD_BYTES);
    written += Serial.write(crc_bytes, sizeof(crc_bytes));

    return written == FRAME_BYTES;
}

// ============================================================
// HOST COMMAND HANDLING
// ============================================================

/*
 * Commands coming from Python over USB Serial:
 *
 *   S = start audio streaming
 *   X = stop audio streaming
 *   G = GO detected -> forward 'G' to STM32
 *
 * IMPORTANT:
 * During binary audio streaming we must NOT print any text to Serial,
 * because that would corrupt the framed audio protocol expected by Python.
 */
bool processHostCommands(bool stopOnX)
{
    bool shouldStop = false;

    while (Serial.available() > 0)
    {
        char command = (char)Serial.read();

        if (command == 'G')
        {
            // Forward GO to STM32 through UART1.
            Serial1.write((uint8_t)'G');
            Serial1.flush();
        }
        else if (command == 'X' && stopOnX)
        {
            while (Serial.available() > 0) {
                Serial.read();
            }

            shouldStop = true;
            break;
        }
    }

    return shouldStop;
}

// ============================================================
// CONTINUOUS AUDIO STREAM
// ============================================================

void streamAudio()
{
    int32_t raw[CHUNK_SAMPLES];
    int16_t pcm[CHUNK_SAMPLES];

    size_t bytesRead = 0;
    uint32_t sequence = 0;

    // This text is sent BEFORE binary audio starts.
    Serial.println("STREAMING");
    Serial.flush();
    delay(20);

    while (true)
    {
        // Handle commands before blocking on I2S.
        if (processHostCommands(true))
        {
            break;
        }

        esp_err_t result = i2s_read(
            I2S_PORT,
            raw,
            sizeof(raw),
            &bytesRead,
            portMAX_DELAY
        );

        if (result != ESP_OK || bytesRead == 0) {
            continue;
        }

        int samplesRead = bytesRead / sizeof(int32_t);

        if (samplesRead > CHUNK_SAMPLES) {
            samplesRead = CHUNK_SAMPLES;
        }

        // Shift by 16 bits to preserve standard signed int16 scale.
        for (int i = 0; i < samplesRead; i++) {
            pcm[i] = (int16_t)(raw[i] >> 16);
        }

        if (samplesRead == CHUNK_SAMPLES)
        {
            sendAudioFrame(pcm, sequence);
            sequence++;
        }

        // Handle commands that arrived while reading/sending audio.
        if (processHostCommands(true))
        {
            break;
        }
    }
}

// ============================================================
// SETUP
// ============================================================

void setup()
{
    // USB serial: Mac/Python <-> ESP32
    Serial.begin(BAUD_RATE);

    // Hardware UART1: ESP32 -> STM32
    // RX = GPIO16, TX = GPIO17
    Serial1.begin(
        STM32_BAUD,
        SERIAL_8N1,
        STM32_RX,
        STM32_TX
    );

    delay(1000);

    setupI2S();

    Serial.println("ESP32 READY");
    Serial.println("STM32 UART READY");
    Serial.flush();
}

// ============================================================
// LOOP
// ============================================================

void loop()
{
    /*
     * This also allows a manual UART test:
     * send 'G' to the ESP32 -> ESP32 forwards 'G' to STM32.
     */
    while (Serial.available() > 0)
    {
        char command = (char)Serial.read();

        if (command == 'S')
        {
            streamAudio();
        }
        else if (command == 'G')
        {
            // Manual GO test without starting audio streaming.
            Serial1.write((uint8_t)'G');
            Serial1.flush();
        }
    }
}
