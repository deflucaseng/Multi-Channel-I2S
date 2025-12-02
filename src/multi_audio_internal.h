#ifndef _MULTI_AUDIO_INTERNAL_H
#define _MULTI_AUDIO_INTERNAL_H

#include "include/pico/multi_audio_i2s.h"
#include "hardware/pio.h"
#include "hardware/dma.h"

// Debug pins registration
CU_REGISTER_DEBUG_PINS(audio_timing)

// Common defines
#if PICO_AUDIO_I2S_MONO_OUTPUT
#define i2s_dma_configure_size DMA_SIZE_16
#else
#define i2s_dma_configure_size DMA_SIZE_32
#endif

#define audio_pio __CONCAT(pio, PICO_AUDIO_I2S_PIO)
#define GPIO_FUNC_PIOx __CONCAT(GPIO_FUNC_PIO, PICO_AUDIO_I2S_PIO)
#define DREQ_PIOx_TX0 __CONCAT(__CONCAT(DREQ_PIO, PICO_AUDIO_I2S_PIO), _TX0)
#define MAX_CHANNELS 8

// Global state structures
struct shared_state_t {
    audio_buffer_t *playing_buffer;
    uint32_t freq;
    uint8_t pio_sm;
    uint8_t dma_channel;
};

struct channel_state_t {
    PIO pio;
    uint8_t sm;
    uint8_t dma_channel;
    uint8_t data_pin;
    uint8_t clock_pin_base;
    audio_buffer_t *playing_buffer;
};

// Global variables (defined in setup file)
extern struct shared_state_t shared_state;
extern struct channel_state_t channel_states[MAX_CHANNELS];
extern audio_format_t pio_i2s_consumer_format;
extern audio_buffer_format_t pio_i2s_consumer_buffer_format;
extern audio_buffer_pool_t *audio_i2s_consumer;
extern bool audio_enabled;

// Legacy connection structures (defined in connections file)
extern struct buffer_copying_on_consumer_take_connection m2s_audio_i2s_ct_connection;
extern struct producer_pool_blocking_give_connection m2s_audio_i2s_pg_connection;

// Function declarations for internal use
void update_pio_frequency(uint32_t sample_freq);
void update_pio_frequency_channel(uint8_t channel_index, uint32_t sample_freq);
void audio_start_dma_transfer(void);
void audio_start_dma_transfer_channel(uint8_t channel_index);

// Format conversion functions (assumed to be available from pico audio library)
audio_buffer_t *mono_to_mono_consumer_take(audio_connection_t *connection, bool block);
audio_buffer_t *mono_to_stereo_consumer_take(audio_connection_t *connection, bool block);
audio_buffer_t *stereo_to_stereo_consumer_take(audio_connection_t *connection, bool block);
void stereo_to_stereo_producer_give(audio_connection_t *connection, audio_buffer_t *buffer);
audio_buffer_t *mono_s8_to_mono_consumer_take(audio_connection_t *connection, bool block);
audio_buffer_t *mono_s8_to_stereo_consumer_take(audio_connection_t *connection, bool block);

#endif // _MULTI_AUDIO_INTERNAL_H