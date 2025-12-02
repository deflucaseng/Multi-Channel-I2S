#include <stdio.h>
#include "multi_audio_internal.h"
#include "hardware/irq.h"

// Global definition
bool audio_enabled;

// Multi-channel DMA transfer start
void audio_start_dma_transfer_channel(uint8_t channel_index) {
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

// Legacy single-channel DMA transfer start for backward compatibility
void audio_start_dma_transfer() {
    assert(!shared_state.playing_buffer);
    audio_buffer_t *ab = take_audio_buffer(audio_i2s_consumer, false);

    shared_state.playing_buffer = ab;
    if (!ab) {
        DEBUG_PINS_XOR(audio_timing, 1);
        DEBUG_PINS_XOR(audio_timing, 2);
        DEBUG_PINS_XOR(audio_timing, 1);
        // just play some silence
        static uint32_t zero;
        dma_channel_config c = dma_get_channel_config(shared_state.dma_channel);
        channel_config_set_read_increment(&c, false);
        dma_channel_set_config(shared_state.dma_channel, &c, false);
        dma_channel_transfer_from_buffer_now(shared_state.dma_channel, &zero, PICO_AUDIO_I2S_SILENCE_BUFFER_SAMPLE_LENGTH);
        return;
    }
    assert(ab->sample_count);
    // todo better naming of format->format->format!!
    assert(ab->format->format->format == AUDIO_BUFFER_FORMAT_PCM_S16);
#if PICO_AUDIO_I2S_MONO_OUTPUT
    assert(ab->format->format->channel_count == 1);
    assert(ab->format->sample_stride == 2);
#else
    assert(ab->format->format->channel_count == 2);
    assert(ab->format->sample_stride == 4);
#endif
    dma_channel_config c = dma_get_channel_config(shared_state.dma_channel);
    channel_config_set_read_increment(&c, true);
    dma_channel_set_config(shared_state.dma_channel, &c, false);
    dma_channel_transfer_from_buffer_now(shared_state.dma_channel, ab->buffer->bytes, ab->sample_count);
}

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

// Legacy single-channel DMA IRQ handler for backward compatibility
void __isr __time_critical_func(audio_i2s_dma_irq_handler)() {
#if PICO_AUDIO_I2S_NOOP
    assert(false);
#else
    uint dma_channel = shared_state.dma_channel;
    if (dma_irqn_get_channel_status(PICO_AUDIO_I2S_DMA_IRQ, dma_channel)) {
        dma_irqn_acknowledge_channel(PICO_AUDIO_I2S_DMA_IRQ, dma_channel);
        DEBUG_PINS_SET(audio_timing, 4);
        // free the buffer we just finished
        if (shared_state.playing_buffer) {
            give_audio_buffer(audio_i2s_consumer, shared_state.playing_buffer);
#ifndef NDEBUG
            shared_state.playing_buffer = NULL;
#endif
        }
        audio_start_dma_transfer();
        DEBUG_PINS_CLR(audio_timing, 4);
    }
#endif
}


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