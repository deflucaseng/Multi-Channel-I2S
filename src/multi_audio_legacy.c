#include <stdio.h>
#include "multi_audio_internal.h"
#include "hardware/clocks.h"

// Global definition
audio_buffer_pool_t *audio_i2s_consumer;

static void pass_thru_producer_give(audio_connection_t *connection, audio_buffer_t *buffer) {
    queue_full_audio_buffer(connection->consumer_pool, buffer);
}

static void pass_thru_consumer_give(audio_connection_t *connection, audio_buffer_t *buffer) {
    queue_free_audio_buffer(connection->producer_pool, buffer);
}

static struct producer_pool_blocking_give_connection audio_i2s_pass_thru_connection = {
    .core = {
        .consumer_pool_take = consumer_pool_take_buffer_default,
        .consumer_pool_give = pass_thru_consumer_give,
        .producer_pool_take = producer_pool_take_buffer_default,
        .producer_pool_give = pass_thru_producer_give,
    }
};


bool audio_i2s_connect_extra(audio_buffer_pool_t *producer, bool buffer_on_give, uint buffer_count,
                                 uint samples_per_buffer, audio_connection_t *connection) {
    
    printf("Connecting PIO I2S audio\n");

    // Support both S8 and S16 formats
    bool is_s8_format = (producer->format->format == AUDIO_BUFFER_FORMAT_PCM_S8);
    bool is_s16_format = (producer->format->format == AUDIO_BUFFER_FORMAT_PCM_S16);
    
    if (!is_s8_format && !is_s16_format) {
        printf("Unsupported audio format: %d\n", producer->format->format);
        return false;
    }
    
    if (is_s8_format) {
        printf("Connecting 8-bit audio (will convert to 16-bit)\n");
    }
    pio_i2s_consumer_format.format = AUDIO_BUFFER_FORMAT_PCM_S16;
    // todo we could do mono
    // todo we can't match exact, so we should return what we can do
    pio_i2s_consumer_format.sample_freq = producer->format->sample_freq;
#if PICO_AUDIO_I2S_MONO_OUTPUT
    pio_i2s_consumer_format.channel_count = 1;
    pio_i2s_consumer_buffer_format.sample_stride = 2;
#else
    pio_i2s_consumer_format.channel_count = 2;
    pio_i2s_consumer_buffer_format.sample_stride = 4;
#endif

    audio_i2s_consumer = audio_new_consumer_pool(&pio_i2s_consumer_buffer_format, buffer_count, samples_per_buffer);

    update_pio_frequency(producer->format->sample_freq);

    // todo cleanup threading
    __mem_fence_release();

    if (!connection) {
        if (is_s8_format) {
            // Handle S8 format with conversion to S16
            static struct buffer_copying_on_consumer_take_connection s8_connection = {
                .core = {
#if PICO_AUDIO_I2S_MONO_OUTPUT
                    .consumer_pool_take = mono_s8_to_mono_consumer_take,
#else
                    .consumer_pool_take = mono_s8_to_stereo_consumer_take,
#endif
                    .consumer_pool_give = consumer_pool_give_buffer_default,
                    .producer_pool_take = producer_pool_take_buffer_default,
                    .producer_pool_give = producer_pool_give_buffer_default,
                }
            };
            
            if (producer->format->channel_count == 2) {
#if PICO_AUDIO_I2S_MONO_OUTPUT
                panic("trying to play stereo thru mono not yet supported");
#else
                printf("Converting 8-bit stereo to 16-bit stereo at %d Hz\n", (int) producer->format->sample_freq);
#endif
            } else {
#if PICO_AUDIO_I2S_MONO_OUTPUT
                printf("Converting 8-bit mono to 16-bit mono at %d Hz\n", (int) producer->format->sample_freq);
#else
                printf("Converting 8-bit mono to 16-bit stereo at %d Hz\n", (int) producer->format->sample_freq);
#endif
            }
            connection = &s8_connection.core;
        } else {
            // Handle S16 format (original logic)
            if (producer->format->channel_count == 2) {
#if PICO_AUDIO_I2S_MONO_INPUT
                panic("need to merge channels down\n");
#else
#if PICO_AUDIO_I2S_MONO_OUTPUT
                panic("trying to play stereo thru mono not yet supported");
#else
                printf("Copying stereo to stereo at %d Hz\n", (int) producer->format->sample_freq);
#endif
#endif
            } else {
#if PICO_AUDIO_I2S_MONO_OUTPUT
                printf("Copying mono to mono at %d Hz\n", (int) producer->format->sample_freq);
#else
                printf("Converting mono to stereo at %d Hz\n", (int) producer->format->sample_freq);
#endif
            }
            if (!buffer_count)
                connection = &audio_i2s_pass_thru_connection.core;
            else
                connection = buffer_on_give ? &m2s_audio_i2s_pg_connection.core : &m2s_audio_i2s_ct_connection.core;
        }
    }
    audio_complete_connection(connection, producer, audio_i2s_consumer);
    return true;
}


// Legacy single-channel enable/disable function for backward compatibility
void audio_i2s_set_enabled(bool enabled) {
    
    if (enabled != audio_enabled) {
#ifndef NDEBUG
        if (enabled)
        {
            puts("Enabling PIO I2S audio\n");
            printf("(on core %d\n", get_core_num());
        }
#endif
        irq_set_enabled(DMA_IRQ_0 + PICO_AUDIO_I2S_DMA_IRQ, enabled);

        if (enabled) {
            audio_start_dma_transfer();
        } else {
            // if there was a buffer in flight, it will not be freed by DMA IRQ, let's do it manually
            if (shared_state.playing_buffer) {
                give_audio_buffer(audio_i2s_consumer, shared_state.playing_buffer);
                shared_state.playing_buffer = NULL;
            }
        }

        PIO pio = (PICO_AUDIO_I2S_PIO == 0) ? pio0 : pio1;
        pio_sm_set_enabled(pio, shared_state.pio_sm, enabled);

        audio_enabled = enabled;
    }
}