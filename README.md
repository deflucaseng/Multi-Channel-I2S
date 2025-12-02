# Multi-Channel I2S Audio Library

A Raspberry Pi Pico library for multi-channel I2S audio output supporting multiple PIO blocks and independent clocking.

## Project Structure

```
├── CMakeLists.txt              # CMake configuration
├── multi_audio_i2s.pio         # PIO assembly program for I2S
├── include/
│   └── pico/
│       └── multi_audio_i2s.h   # Public API header
├── src/
│   ├── multi_audio_internal.h  # Internal declarations
│   ├── multi_audio_setup.c     # Hardware setup and initialization
│   ├── multi_audio_connections.c # Audio connections and format handling
│   ├── multi_audio_dma.c       # DMA and interrupt handling
│   └── multi_audio_legacy.c    # Backward compatibility functions
└── references/                 # Original reference implementations
```

## Features

- **Multi-channel support**: Up to 8 independent I2S channels
- **Multi-PIO support**: Use both PIO blocks (pio0 and pio1)
- **Flexible clocking**: Shared or independent clocks per channel
- **Backward compatibility**: All original single-channel functions preserved
- **DMA-driven**: Low CPU overhead with interrupt-driven DMA transfers

## API Overview

### Multi-Channel Functions

```c
// Setup multiple I2S channels
const audio_format_t *multi_audio_i2s_setup(
    const audio_format_t *intended_audio_format,
    const multi_audio_i2s_config_t *config
);

// Connect audio producer to specific channel
bool multi_audio_i2s_connect_channel(
    audio_buffer_pool_t *producer, 
    uint8_t channel_index, 
    bool buffer_on_give
);

// Enable/disable all configured channels
void multi_audio_i2s_set_enabled(bool enabled);
```

### Single-Channel Functions

```c
// Connect audio producer to single I2S output with full control
bool audio_i2s_connect_extra(audio_buffer_pool_t *producer, bool buffer_on_give, 
                             uint buffer_count, uint samples_per_buffer, 
                             audio_connection_t *connection);

// Enable/disable single-channel I2S output
void audio_i2s_set_enabled(bool enabled);
```

## Configuration

Define a multi-channel configuration:

```c
static uint8_t data_pins[2] = {28, 30};
static uint8_t clock_pin_bases[2] = {26, 32};
static uint8_t dma_channels[2] = {0, 1};
static uint8_t pio_sms[2] = {0, 1};
static uint8_t pio_blocks[2] = {0, 1};

static multi_audio_i2s_config_t config = {
    .channel_count = 2,
    .data_pins = data_pins,
    .clock_pin_bases = clock_pin_bases,
    .dma_channels = dma_channels,
    .pio_sms = pio_sms,
    .pio_blocks = pio_blocks,
    .shared_clocks = false,  // Independent clocks
    .master_clock_channel = 0
};
```

## Building

```bash
mkdir build
cd build
cmake ..
make
```

## Requirements

- Raspberry Pi Pico SDK
- CMake 3.13+
- Compatible with pico_audio library

## Pin Assignments

Each I2S channel uses:
- 1 data pin (SDATA)
- 2 clock pins (LRCLK and BCLK at clock_pin_base and clock_pin_base+1)
- 1 DMA channel
- 1 PIO state machine

## Example Usage

### Single-Channel Audio
```c
// Create audio producer
audio_buffer_pool_t *my_producer = create_my_audio_producer();

// Connect with custom buffering (supports both S8 and S16 formats)
bool connected = audio_i2s_connect_extra(
    my_producer,     // producer
    true,           // buffer_on_give (good for streaming)
    4,              // buffer_count (4 buffers)
    512,            // samples_per_buffer
    NULL            // use default connection
);

if (connected) {
    audio_i2s_set_enabled(true);  // Start playback
}
```

### Multi-Channel Audio
```c
// Setup multi-channel configuration
multi_audio_i2s_setup(&audio_format, &config);

// Connect different producers to different channels
multi_audio_i2s_connect_channel(music_producer, 0, true);    // Channel 0
multi_audio_i2s_connect_channel(sfx_producer, 1, false);     // Channel 1

// Enable all channels
multi_audio_i2s_set_enabled(true);
```

### Common Settings
- **Real-time audio**: `buffer_on_give=false, buffer_count=2, samples_per_buffer=128`
- **Music streaming**: `buffer_on_give=true, buffer_count=4, samples_per_buffer=512` 
- **Pass-through**: `buffer_count=0` (minimal latency)

See `examples/basic_example.c` for complete usage example.

## Architecture Notes

The library uses a producer/consumer pattern:
- **Producers** generate audio data
- **Consumers** output data to I2S hardware
- **Connections** handle format conversion and buffering
- **Wrappers** provide channel-specific routing

Multiple wrapper layers handle:
1. Format conversion (mono↔stereo)
2. Frequency adjustment
3. Channel routing
4. DMA management# Multi-Channel-I2S
