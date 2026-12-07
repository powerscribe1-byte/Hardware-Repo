#pragma once

/**
 * Seeed XIAO ESP32S3 Sense pin map (Step 2 locked defaults).
 * Sources: Seeed wiki — Sense PDM mic + onboard microSD.
 */

#include "driver/gpio.h"

/* Onboard Sense PDM microphone */
#define BOARD_PDM_CLK_GPIO   GPIO_NUM_42
#define BOARD_PDM_DIN_GPIO   GPIO_NUM_41

/* Onboard microSD (SPI) — Sense expansion board; J3 pads must keep SD enabled */
#define BOARD_SD_CS_GPIO     GPIO_NUM_21
#define BOARD_SD_SCK_GPIO    GPIO_NUM_7
#define BOARD_SD_MISO_GPIO   GPIO_NUM_8
#define BOARD_SD_MOSI_GPIO   GPIO_NUM_9

/* GPIO1 start/pause only (chip GPIO1 = XIAO D0). No bookmark dual-mode in Step 2. */
#define BOARD_BTN_GPIO       GPIO_NUM_1

/* Capture format (locked) */
#define BOARD_AUDIO_SAMPLE_RATE_HZ  16000
#define BOARD_AUDIO_BITS            16
#define BOARD_AUDIO_CHANNELS        1

/* Chunk duration (locked): 5-minute WAV files */
#define BOARD_CHUNK_SECONDS         (5 * 60)

/* Board identity string returned by HELLO (not authentication) */
#define BOARD_ID_STRING             "XIAO-ESP32S3-SENSE-01"

/*
 * Known conflicts / TODOs:
 * - USER_LED also uses GPIO21 on some pinouts; SD CS wins for Step 2 (no LED UX yet).
 * - Confirm button wiring: GPIO1 is D0; add external pull-up if not using internal.
 * - PDM RX on ESP32-S3: ESP-IDF i2s_pdm driver; verify slot/clk against Sense mic.
 */
