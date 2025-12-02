/*
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _PICO_AUDIO_I2S_H
#define _PICO_AUDIO_I2S_H

#include "pico/audio.h"

/** \file audio_i2s.h
 *  \defgroup pico_audio_i2s pico_audio_i2s
 *  I2S audio output using the PIO
 *
 * This library uses the \ref hardware_pio system to implement a I2S audio interface
 *
 * \todo Must be more we need to say here.
 * \todo certainly need an example
 *
 */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef PICO_AUDIO_I2S_DMA_IRQ
#ifdef PICO_AUDIO_DMA_IRQ
#define PICO_AUDIO_I2S_DMA_IRQ PICO_AUDIO_DMA_IRQ
#else
#define PICO_AUDIO_I2S_DMA_IRQ 0
#endif
#endif

#ifndef PICO_AUDIO_I2S_PIO
#ifdef PICO_AUDIO_PIO
#define PICO_AUDIO_I2S_PIO PICO_AUDIO_PIO
#else
#define PICO_AUDIO_I2S_PIO 0
#endif
#endif

#if !(PICO_AUDIO_I2S_DMA_IRQ == 0 || PICO_AUDIO_I2S_DMA_IRQ == 1)
#error PICO_AUDIO_I2S_DMA_IRQ must be 0 or 1
#endif

#if !(PICO_AUDIO_I2S_PIO == 0 || PICO_AUDIO_I2S_PIO == 1)
#error PICO_AUDIO_I2S_PIO ust be 0 or 1
#endif

#ifndef PICO_AUDIO_I2S_MAX_CHANNELS
#ifdef PICO_AUDIO_MAX_CHANNELS
#define PICO_AUDIO_I2S_MAX_CHANNELS PICO_AUDIO_MAX_CHANNELS
#else
#define PICO_AUDIO_I2S_MAX_CHANNELS 2u
#endif
#endif

#ifndef PICO_AUDIO_I2S_BUFFERS_PER_CHANNEL
#ifdef PICO_AUDIO_BUFFERS_PER_CHANNEL
#define PICO_AUDIO_I2S_BUFFERS_PER_CHANNEL PICO_AUDIO_BUFFERS_PER_CHANNEL
#else
#define PICO_AUDIO_I2S_BUFFERS_PER_CHANNEL 3u
#endif
#endif

#ifndef PICO_AUDIO_I2S_BUFFER_SAMPLE_LENGTH
#ifdef PICO_AUDIO_BUFFER_SAMPLE_LENGTH
#define PICO_AUDIO_I2S_BUFFER_SAMPLE_LENGTH PICO_AUDIO_BUFFER_SAMPLE_LENGTH
#else
#define PICO_AUDIO_I2S_BUFFER_SAMPLE_LENGTH 576u
#endif
#endif

#ifndef PICO_AUDIO_I2S_SILENCE_BUFFER_SAMPLE_LENGTH
#ifdef PICO_AUDIO_I2S_SILENCE_BUFFER_SAMPLE_LENGTH
#define PICO_AUDIO_I2S_SILENCE_BUFFER_SAMPLE_LENGTH PICO_AUDIO_SILENCE_BUFFER_SAMPLE_LENGTH
#else
#define PICO_AUDIO_I2S_SILENCE_BUFFER_SAMPLE_LENGTH 256u
#endif
#endif

// Allow use of pico_audio driver without actually doing anything much
#ifndef PICO_AUDIO_I2S_NOOP
#ifdef PICO_AUDIO_NOOP
#define PICO_AUDIO_I2S_NOOP PICO_AUDIO_NOOP
#else
#define PICO_AUDIO_I2S_NOOP 0
#endif
#endif

#ifndef PICO_AUDIO_I2S_MONO_INPUT
#define PICO_AUDIO_I2S_MONO_INPUT 0
#endif
#ifndef PICO_AUDIO_I2S_MONO_OUTPUT
#define PICO_AUDIO_I2S_MONO_OUTPUT 0
#endif

#ifndef PICO_AUDIO_I2S_DATA_PIN
//#warning PICO_AUDIO_I2S_DATA_PIN should be defined when using AUDIO_I2S
#define PICO_AUDIO_I2S_DATA_PIN 28
#endif

#ifndef PICO_AUDIO_I2S_CLOCK_PIN_BASE
//#warning PICO_AUDIO_I2S_CLOCK_PIN_BASE should be defined when using AUDIO_I2S
#define PICO_AUDIO_I2S_CLOCK_PIN_BASE 26
#endif

// The default order is CLOCK_PIN_BASE=LRCLK, CLOCK_PIN_BASE+1=BCLK
// The swapped order is CLOCK_PIN_BASE=BCLK,  CLOCK_PIN_BASE+1=LRCLK
#ifndef PICO_AUDIO_I2S_CLOCK_PINS_SWAPPED
#define PICO_AUDIO_I2S_CLOCK_PINS_SWAPPED 0
#endif

// todo this needs to come from a build config
/** \brief Base configuration structure used when setting up
 * \ingroup pico_audio_i2s
 */
  typedef struct multi_audio_i2s_config {
      uint8_t channel_count;              // Number of I2S channels
      uint8_t *data_pins;                 // Array of data pins (one per channel)
      uint8_t *clock_pin_bases;           // Array of clock pin bases (one per channel)
      uint8_t *dma_channels;              // Array of DMA channels (one per channel)  
      uint8_t *pio_sms;                   // Array of PIO state machines (one per channel)
      uint8_t *pio_blocks;                // Array of PIO blocks (0 or 1, one per channel)
      bool shared_clocks;                 // true = share LRCLK/BCLK across channels
      uint8_t master_clock_channel;       // Which channel provides master clock (if shared_clocks=true)
  } multi_audio_i2s_config_t;


/** \brief Set up system to output multi-channel I2S audio
 * \ingroup pico_audio_i2s
 *
 * \param intended_audio_format The desired audio format
 * \param config The multi-channel configuration to apply.
 */
const audio_format_t *multi_audio_i2s_setup(const audio_format_t *intended_audio_format,
                                            const multi_audio_i2s_config_t *config);

/** \brief Set up system to output I2S audio (legacy single-channel)
 * \ingroup pico_audio_i2s
 *
 * \param intended_audio_format \todo
 * \param config The configuration to apply.
 */
const audio_format_t *audio_i2s_setup(const audio_format_t *intended_audio_format,
                                               const audio_i2s_config_t *config);


/** \brief Connect audio producer to I2S output with full control over buffering
 * \ingroup pico_audio_i2s
 *
 * \param producer The audio buffer pool that produces audio data
 * \param buffer_on_give When true, buffering happens on producer give; when false, on consumer take
 * \param buffer_count Number of buffers in the consumer pool (0 for pass-through mode)
 * \param samples_per_buffer Number of samples per buffer
 * \param connection Custom connection implementation, or NULL to use default based on audio format
 * \return true if connection successful, false otherwise
 */
bool audio_i2s_connect_extra(audio_buffer_pool_t *producer, bool buffer_on_give, uint buffer_count,
                                 uint samples_per_buffer, audio_connection_t *connection);


/** \brief Set up system to output I2S audio
 * \ingroup pico_audio_i2s
 *
 * \param enable true to enable I2S audio, false to disable.
 */
void audio_i2s_set_enabled(bool enabled);

/** \brief Enable/disable multi-channel I2S audio output
 * \ingroup pico_audio_i2s
 *
 * \param enable true to enable all configured I2S channels, false to disable.
 */
void multi_audio_i2s_set_enabled(bool enabled);

/** \brief Connect audio producer to specific I2S channel
 * \ingroup pico_audio_i2s
 *
 * \param producer The audio buffer pool producer
 * \param channel_index The channel index (0-7)
 * \param buffer_on_give Whether to use buffer on give connection type
 * \return true if connection successful
 */
bool multi_audio_i2s_connect_channel(audio_buffer_pool_t *producer, uint8_t channel_index, bool buffer_on_give);

/** \brief Initialize multi-channel connection structures
 * \ingroup pico_audio_i2s
 * 
 * Must be called before using multi-channel connections
 */
void init_multi_channel_connections(void);

#ifdef __cplusplus
}
#endif

#endif //_AUDIO_I2S_H