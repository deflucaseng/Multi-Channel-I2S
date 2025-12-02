#include <stdio.h>
#include "multi_audio_internal.h"
#include "multi_audio_i2s.pio.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"

// Global state definitions
struct shared_state_t shared_state;
struct channel_state_t channel_states[MAX_CHANNELS];
audio_format_t pio_i2s_consumer_format;
audio_buffer_format_t pio_i2s_consumer_buffer_format = {
    .format = &pio_i2s_consumer_format,
};

// Forward declarations for IRQ handlers
void __isr __time_critical_func(multi_audio_i2s_dma_irq_handler)(void);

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