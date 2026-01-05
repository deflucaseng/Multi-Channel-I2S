/*
 * Multi-Channel I2S Audio Library for Raspberry Pi Pico
 * Consolidated implementation
 */

#include <stdio.h>
#include "pico/multi_audio_i2s.h"
#include "multi_audio_i2s.pio.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"

// ============================================================================
// Internal Definitions and Macros
// ============================================================================

// Debug pins registration
CU_REGISTER_DEBUG_PINS(audio_timing)

// DMA transfer size configuration
#if PICO_AUDIO_I2S_MONO_OUTPUT
#define i2s_dma_configure_size DMA_SIZE_16
#else
#define i2s_dma_configure_size DMA_SIZE_32
#endif

// ============================================================================
// Internal Data Structures
// ============================================================================

// Multi-channel state structure
struct channel_state_t {
    PIO pio;
    uint8_t sm;
    uint8_t dma_channel;
    uint8_t data_pin;
    uint8_t clock_pin_base;
    audio_buffer_t *playing_buffer;
};

// ============================================================================
// Global Variables
// ============================================================================

static struct channel_state_t channel_states[MAX_CHANNELS];

audio_format_t pio_i2s_consumer_format;
audio_buffer_format_t pio_i2s_consumer_buffer_format = {
    .format = &pio_i2s_consumer_format,
};

static audio_buffer_pool_t *audio_i2s_consumer;
static bool audio_enabled;
static uint32_t shared_freq;  // Shared frequency across all channels

// ============================================================================
// Forward Declarations
// ============================================================================

static void update_pio_frequency_channel(uint8_t channel_index, uint32_t sample_freq);
static void audio_start_dma_transfer_channel(uint8_t channel_index);

// Format conversion functions (from pico audio library)
extern audio_buffer_t *mono_to_mono_consumer_take(audio_connection_t *connection, bool block);
extern audio_buffer_t *mono_to_stereo_consumer_take(audio_connection_t *connection, bool block);
extern audio_buffer_t *stereo_to_stereo_consumer_take(audio_connection_t *connection, bool block);
extern void stereo_to_stereo_producer_give(audio_connection_t *connection, audio_buffer_t *buffer);
extern audio_buffer_t *mono_s8_to_mono_consumer_take(audio_connection_t *connection, bool block);
extern audio_buffer_t *mono_s8_to_stereo_consumer_take(audio_connection_t *connection, bool block);

// IRQ handlers
void __isr __time_critical_func(multi_audio_i2s_dma_irq_handler)(void);

// ============================================================================
// Frequency Update Functions
// ============================================================================

static void update_pio_frequency_channel(uint8_t channel_index, uint32_t sample_freq) {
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
    shared_freq = sample_freq;
}

// ============================================================================
// Connection Wrapper Functions
// ============================================================================

// Multi-channel wrapper functions
static audio_buffer_t *wrap_consumer_take_channel(audio_connection_t *connection, bool block, uint8_t channel_index) {
    // Validate channel index
    assert(channel_index < MAX_CHANNELS);
    assert(channel_states[channel_index].pio != NULL);

    // Support dynamic frequency shifting for this specific channel
    if (connection->producer_pool->format->sample_freq != shared_freq) {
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
    if (connection->producer_pool->format->sample_freq != shared_freq) {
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

// ============================================================================
// Connection Structures
// ============================================================================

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

// ============================================================================
// Connection Initialization
// ============================================================================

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

// ============================================================================
// Setup Functions
// ============================================================================

const audio_format_t *multi_audio_i2s_setup(const audio_format_t *intended_audio_format,
                                           const multi_audio_i2s_config_t *config) {
    // Validate configuration
    assert(config->channel_count > 0 && config->channel_count <= 8);
    if (config->shared_clocks) {
        assert(config->master_clock_channel < config->channel_count);
    }

    for (uint8_t ch = 0; ch < config->channel_count; ch++) {
        // Determine which PIO block to use for this channel
        PIO audio_pio = (config->pio_blocks[ch] == 0) ? pio0 : pio1;
        uint func = (config->pio_blocks[ch] == 0) ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1;

        // Configure GPIO pins for this channel
        gpio_set_function(config->data_pins[ch], func);

        // Handle clock pin setup (shared vs independent)
        if (!config->shared_clocks || ch == config->master_clock_channel) {
            gpio_set_function(config->clock_pin_bases[ch], func);
            gpio_set_function(config->clock_pin_bases[ch] + 1, func);
        }

#if PICO_PIO_USE_GPIO_BASE
        if(config->data_pins[ch] >= 32 || config->clock_pin_bases[ch] + 1 >= 32) {
            assert(config->data_pins[ch] >= 16 && config->clock_pin_bases[ch] >= 16);
            pio_set_gpio_base(audio_pio, 16);
        }
#endif

        // Claim PIO state machine for this channel
        uint8_t sm = config->pio_sms[ch];
        pio_sm_claim(audio_pio, sm);

        // Load and configure PIO program
        const struct pio_program *program =
#if PICO_AUDIO_I2S_CLOCK_PINS_SWAPPED
            &audio_i2s_swapped_program
#else
            &audio_i2s_program
#endif
            ;
        uint offset = pio_add_program(audio_pio, program);

        // Initialize PIO program for this channel
        audio_i2s_program_init(audio_pio, sm, offset,
                              config->data_pins[ch],
                              config->clock_pin_bases[ch]);

        // Configure DMA for this channel
        uint8_t dma_channel = config->dma_channels[ch];
        dma_channel_claim(dma_channel);

        dma_channel_config dma_config = dma_channel_get_default_config(dma_channel);
        uint dreq = (config->pio_blocks[ch] == 0) ? DREQ_PIO0_TX0 : DREQ_PIO1_TX0;
        channel_config_set_dreq(&dma_config, dreq + sm);
        channel_config_set_transfer_data_size(&dma_config, i2s_dma_configure_size);

        dma_channel_configure(dma_channel, &dma_config,
                             &audio_pio->txf[sm], NULL, 0, false);

        // Set up IRQ handling for this channel
        irq_add_shared_handler(DMA_IRQ_0 + PICO_AUDIO_I2S_DMA_IRQ,
                              multi_audio_i2s_dma_irq_handler,
                              PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
        dma_irqn_set_channel_enabled(PICO_AUDIO_I2S_DMA_IRQ, dma_channel, 1);

        // Store channel state in global arrays
        channel_states[ch].pio = audio_pio;
        channel_states[ch].sm = sm;
        channel_states[ch].dma_channel = dma_channel;
        channel_states[ch].data_pin = config->data_pins[ch];
        channel_states[ch].clock_pin_base = config->clock_pin_bases[ch];
        channel_states[ch].playing_buffer = NULL;
    }

    // Initialize multi-channel connections after setup
    init_multi_channel_connections();

    return intended_audio_format;
}

// ============================================================================
// DMA Transfer Functions
// ============================================================================

// Multi-channel DMA transfer start
static void audio_start_dma_transfer_channel(uint8_t channel_index) {
    assert(channel_index < MAX_CHANNELS);
    assert(channel_states[channel_index].pio != NULL);
    assert(!channel_states[channel_index].playing_buffer);

    audio_buffer_t *ab = take_audio_buffer(audio_i2s_consumer, false);
    channel_states[channel_index].playing_buffer = ab;

    if (!ab) {
        DEBUG_PINS_XOR(audio_timing, 1);
        DEBUG_PINS_XOR(audio_timing, 2);
        DEBUG_PINS_XOR(audio_timing, 1);
        // Play silence for this channel
        static uint32_t zero;
        dma_channel_config c = dma_get_channel_config(channel_states[channel_index].dma_channel);
        channel_config_set_read_increment(&c, false);
        dma_channel_set_config(channel_states[channel_index].dma_channel, &c, false);
        dma_channel_transfer_from_buffer_now(channel_states[channel_index].dma_channel, &zero, PICO_AUDIO_I2S_SILENCE_BUFFER_SAMPLE_LENGTH);
        return;
    }

    assert(ab->sample_count);
    assert(ab->format->format->format == AUDIO_BUFFER_FORMAT_PCM_S16);
#if PICO_AUDIO_I2S_MONO_OUTPUT
    assert(ab->format->format->channel_count == 1);
    assert(ab->format->sample_stride == 2);
#else
    assert(ab->format->format->channel_count == 2);
    assert(ab->format->sample_stride == 4);
#endif

    dma_channel_config c = dma_get_channel_config(channel_states[channel_index].dma_channel);
    channel_config_set_read_increment(&c, true);
    dma_channel_set_config(channel_states[channel_index].dma_channel, &c, false);
    dma_channel_transfer_from_buffer_now(channel_states[channel_index].dma_channel, ab->buffer->bytes, ab->sample_count);
}

// ============================================================================
// DMA IRQ Handlers
// ============================================================================

// Multi-channel DMA IRQ handler
void __isr __time_critical_func(multi_audio_i2s_dma_irq_handler)() {
#if PICO_AUDIO_I2S_NOOP
    assert(false);
#else
    // Handle IRQs for all configured channels
    for (uint8_t ch = 0; ch < MAX_CHANNELS; ch++) {
        if (channel_states[ch].pio == NULL) continue; // Skip unconfigured channels

        uint dma_channel = channel_states[ch].dma_channel;
        if (dma_irqn_get_channel_status(PICO_AUDIO_I2S_DMA_IRQ, dma_channel)) {
            dma_irqn_acknowledge_channel(PICO_AUDIO_I2S_DMA_IRQ, dma_channel);
            DEBUG_PINS_SET(audio_timing, 4);

            // Free the buffer we just finished for this channel
            if (channel_states[ch].playing_buffer) {
                give_audio_buffer(audio_i2s_consumer, channel_states[ch].playing_buffer);
                channel_states[ch].playing_buffer = NULL;
            }

            // Start next DMA transfer for this channel
            audio_start_dma_transfer_channel(ch);
            DEBUG_PINS_CLR(audio_timing, 4);
        }
    }
#endif
}

// ============================================================================
// Enable/Disable Functions
// ============================================================================

// Multi-channel enable/disable function
void multi_audio_i2s_set_enabled(bool enabled) {
    if (enabled != audio_enabled) {
#ifndef NDEBUG
        if (enabled) {
            puts("Enabling multi-channel PIO I2S audio\n");
            printf("(on core %d)\n", get_core_num());
        }
#endif
        irq_set_enabled(DMA_IRQ_0 + PICO_AUDIO_I2S_DMA_IRQ, enabled);

        // Handle all configured channels
        for (uint8_t ch = 0; ch < MAX_CHANNELS; ch++) {
            if (channel_states[ch].pio == NULL) continue; // Skip unconfigured channels

            if (enabled) {
                // Start DMA transfer for this channel
                audio_start_dma_transfer_channel(ch);
            } else {
                // Clean up any buffers in flight for this channel
                if (channel_states[ch].playing_buffer) {
                    give_audio_buffer(audio_i2s_consumer, channel_states[ch].playing_buffer);
                    channel_states[ch].playing_buffer = NULL;
                }
            }

            // Enable/disable PIO state machine for this channel
            pio_sm_set_enabled(channel_states[ch].pio, channel_states[ch].sm, enabled);
        }

        audio_enabled = enabled;
    }
}
