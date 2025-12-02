#include <stdio.h>
#include "multi_audio_internal.h"
#include "hardware/clocks.h"

// Legacy single-channel frequency update
void update_pio_frequency(uint32_t sample_freq) {
    uint32_t system_clock_frequency = clock_get_hz(clk_sys);
    assert(system_clock_frequency < 0x40000000);
    uint32_t divider = system_clock_frequency * 4 / sample_freq; // avoid arithmetic overflow
    assert(divider < 0x1000000);
    PIO pio = (PICO_AUDIO_I2S_PIO == 0) ? pio0 : pio1;
    pio_sm_set_clkdiv_int_frac(pio, shared_state.pio_sm, divider >> 8u, divider & 0xffu);
    shared_state.freq = sample_freq;
}

// Multi-channel frequency update
void update_pio_frequency_channel(uint8_t channel_index, uint32_t sample_freq) {
    // Validate channel index
    assert(channel_index < MAX_CHANNELS);
    assert(channel_states[channel_index].pio != NULL);

    uint32_t system_clock_frequency = clock_get_hz(clk_sys);
    assert(system_clock_frequency < 0x40000000);
    uint32_t divider = system_clock_frequency * 4 / sample_freq; // avoid arithmetic overflow
    assert(divider < 0x1000000);

    // Set clock divider for this specific channel's PIO state machine
    pio_sm_set_clkdiv_int_frac(channel_states[channel_index].pio,
                               channel_states[channel_index].sm,
                               divider >> 8u, divider & 0xffu);

    // Update the global frequency (assuming all channels share same frequency)
    shared_state.freq = sample_freq;
}

// Multi-channel wrapper functions
static audio_buffer_t *wrap_consumer_take_channel(audio_connection_t *connection, bool block, uint8_t channel_index) {
    // Validate channel index
    assert(channel_index < MAX_CHANNELS);
    assert(channel_states[channel_index].pio != NULL);
    
    // Support dynamic frequency shifting for this specific channel
    if (connection->producer_pool->format->sample_freq != shared_state.freq) {
        update_pio_frequency_channel(channel_index, connection->producer_pool->format->sample_freq);
    }
    
#if PICO_AUDIO_I2S_MONO_INPUT
#if PICO_AUDIO_I2S_MONO_OUTPUT
    return mono_to_mono_consumer_take(connection, block);
#else
    return mono_to_stereo_consumer_take(connection, block);
#endif
#else
#if PICO_AUDIO_I2S_MONO_OUTPUT
    unsupported;
#else
    return stereo_to_stereo_consumer_take(connection, block);
#endif
#endif
}

static void wrap_producer_give_channel(audio_connection_t *connection, audio_buffer_t *buffer, uint8_t channel_index) {
    // Validate channel index
    assert(channel_index < MAX_CHANNELS);
    assert(channel_states[channel_index].pio != NULL);
    
    // Support dynamic frequency shifting for this specific channel
    if (connection->producer_pool->format->sample_freq != shared_state.freq) {
        update_pio_frequency_channel(channel_index, connection->producer_pool->format->sample_freq);
    }
    
#if PICO_AUDIO_I2S_MONO_INPUT
#if PICO_AUDIO_I2S_MONO_OUTPUT
    assert(false);
#else
    assert(false);
#endif
#else
#if PICO_AUDIO_I2S_MONO_OUTPUT
    unsupported;
#else
    return stereo_to_stereo_producer_give(connection, buffer);
#endif
#endif
}

// Original single-channel wrapper functions for backward compatibility
static audio_buffer_t *wrap_consumer_take(audio_connection_t *connection, bool block) {
    // support dynamic frequency shifting
    if (connection->producer_pool->format->sample_freq != shared_state.freq) {
        update_pio_frequency(connection->producer_pool->format->sample_freq);
    }
#if PICO_AUDIO_I2S_MONO_INPUT
#if PICO_AUDIO_I2S_MONO_OUTPUT
    return mono_to_mono_consumer_take(connection, block);
#else
    return mono_to_stereo_consumer_take(connection, block);
#endif
#else
#if PICO_AUDIO_I2S_MONO_OUTPUT
    unsupported;
#else
    return stereo_to_stereo_consumer_take(connection, block);
#endif
#endif
}

static void wrap_producer_give(audio_connection_t *connection, audio_buffer_t *buffer) {
    // support dynamic frequency shifting
    if (connection->producer_pool->format->sample_freq != shared_state.freq) {
        update_pio_frequency(connection->producer_pool->format->sample_freq);
    }
#if PICO_AUDIO_I2S_MONO_INPUT
#if PICO_AUDIO_I2S_MONO_OUTPUT
    assert(false);
#else
    assert(false);
#endif
#else
#if PICO_AUDIO_I2S_MONO_OUTPUT
    unsupported;
#else
    return stereo_to_stereo_producer_give(connection, buffer);
#endif
#endif
}

// Legacy single-channel connection structures
struct buffer_copying_on_consumer_take_connection m2s_audio_i2s_ct_connection = {
    .core = {
        .consumer_pool_take = wrap_consumer_take,
        .consumer_pool_give = consumer_pool_give_buffer_default,
        .producer_pool_take = producer_pool_take_buffer_default,
        .producer_pool_give = producer_pool_give_buffer_default,
    }
};

struct producer_pool_blocking_give_connection m2s_audio_i2s_pg_connection = {
    .core = {
        .consumer_pool_take = consumer_pool_take_buffer_default,
        .consumer_pool_give = consumer_pool_give_buffer_default,
        .producer_pool_take = producer_pool_take_buffer_default,
        .producer_pool_give = wrap_producer_give,
    }
};

// Multi-channel connection structures - one per channel
static struct buffer_copying_on_consumer_take_connection m2s_audio_i2s_ct_connections[MAX_CHANNELS];
static struct producer_pool_blocking_give_connection m2s_audio_i2s_pg_connections[MAX_CHANNELS];

// Channel-specific wrapper functions that bind to specific channels
static audio_buffer_t *wrap_consumer_take_ch0(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 0);
}
static audio_buffer_t *wrap_consumer_take_ch1(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 1);
}
static audio_buffer_t *wrap_consumer_take_ch2(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 2);
}
static audio_buffer_t *wrap_consumer_take_ch3(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 3);
}
static audio_buffer_t *wrap_consumer_take_ch4(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 4);
}
static audio_buffer_t *wrap_consumer_take_ch5(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 5);
}
static audio_buffer_t *wrap_consumer_take_ch6(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 6);
}
static audio_buffer_t *wrap_consumer_take_ch7(audio_connection_t *connection, bool block) {
    return wrap_consumer_take_channel(connection, block, 7);
}

static void wrap_producer_give_ch0(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 0);
}
static void wrap_producer_give_ch1(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 1);
}
static void wrap_producer_give_ch2(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 2);
}
static void wrap_producer_give_ch3(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 3);
}
static void wrap_producer_give_ch4(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 4);
}
static void wrap_producer_give_ch5(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 5);
}
static void wrap_producer_give_ch6(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 6);
}
static void wrap_producer_give_ch7(audio_connection_t *connection, audio_buffer_t *buffer) {
    wrap_producer_give_channel(connection, buffer, 7);
}

// Function pointer arrays for channel-specific functions
static audio_buffer_t *(*channel_consumer_take_functions[])(audio_connection_t *, bool) = {
    wrap_consumer_take_ch0, wrap_consumer_take_ch1, wrap_consumer_take_ch2, wrap_consumer_take_ch3,
    wrap_consumer_take_ch4, wrap_consumer_take_ch5, wrap_consumer_take_ch6, wrap_consumer_take_ch7
};

static void (*channel_producer_give_functions[])(audio_connection_t *, audio_buffer_t *) = {
    wrap_producer_give_ch0, wrap_producer_give_ch1, wrap_producer_give_ch2, wrap_producer_give_ch3,
    wrap_producer_give_ch4, wrap_producer_give_ch5, wrap_producer_give_ch6, wrap_producer_give_ch7
};

// Initialize multi-channel connections
void init_multi_channel_connections() {
    for (uint8_t ch = 0; ch < MAX_CHANNELS; ch++) {
        m2s_audio_i2s_ct_connections[ch] = (struct buffer_copying_on_consumer_take_connection) {
            .core = {
                .consumer_pool_take = channel_consumer_take_functions[ch],
                .consumer_pool_give = consumer_pool_give_buffer_default,
                .producer_pool_take = producer_pool_take_buffer_default,
                .producer_pool_give = producer_pool_give_buffer_default,
            }
        };
        
        m2s_audio_i2s_pg_connections[ch] = (struct producer_pool_blocking_give_connection) {
            .core = {
                .consumer_pool_take = consumer_pool_take_buffer_default,
                .consumer_pool_give = consumer_pool_give_buffer_default,
                .producer_pool_take = producer_pool_take_buffer_default,
                .producer_pool_give = channel_producer_give_functions[ch],
            }
        };
    }
}

// Multi-channel connection function
bool multi_audio_i2s_connect_channel(audio_buffer_pool_t *producer, uint8_t channel_index, bool buffer_on_give) {
    
    assert(channel_index < MAX_CHANNELS);
    assert(channel_states[channel_index].pio != NULL);
    
    printf("Connecting multi-channel PIO I2S audio for channel %d\n", channel_index);
    
    // Validate producer format
    assert(producer->format->format == AUDIO_BUFFER_FORMAT_PCM_S16);
    
    // Set up consumer format to match producer
    pio_i2s_consumer_format.format = AUDIO_BUFFER_FORMAT_PCM_S16;
    pio_i2s_consumer_format.sample_freq = producer->format->sample_freq;
#if PICO_AUDIO_I2S_MONO_OUTPUT
    pio_i2s_consumer_format.channel_count = 1;
    pio_i2s_consumer_buffer_format.sample_stride = 2;
#else
    pio_i2s_consumer_format.channel_count = 2;
    pio_i2s_consumer_buffer_format.sample_stride = 4;
#endif

    // Create consumer pool if it doesn't exist
    if (!audio_i2s_consumer) {
        audio_i2s_consumer = audio_new_consumer_pool(&pio_i2s_consumer_buffer_format, 2, 256);
    }

    // Update frequency for this channel
    update_pio_frequency_channel(channel_index, producer->format->sample_freq);

    __mem_fence_release();

    // Select appropriate connection type
    audio_connection_t *connection;
    if (buffer_on_give) {
        connection = &m2s_audio_i2s_pg_connections[channel_index].core;
    } else {
        connection = &m2s_audio_i2s_ct_connections[channel_index].core;
    }
    
    audio_complete_connection(connection, producer, audio_i2s_consumer);
    return true;
}