cmake_minimum_required(VERSION 3.13)

# Include the Pico SDK import script
include(pico_sdk_import.cmake)

# Include Pico Extras for audio support
include(FetchContent)
if(DEFINED ENV{PICO_EXTRAS_PATH} AND EXISTS $ENV{PICO_EXTRAS_PATH})
    set(PICO_EXTRAS_PATH $ENV{PICO_EXTRAS_PATH})
    include(${PICO_EXTRAS_PATH}/external/pico_extras_import.cmake)
endif()

# Set project name
project(multi_audio_i2s C CXX ASM)

# Set C standard
set(CMAKE_C_STANDARD 11)

# Initialize the Pico SDK
pico_sdk_init()

# Create the multi_audio_i2s library
add_library(multi_audio_i2s
    src/multi_audio_setup.c
    src/multi_audio_connections.c
    src/multi_audio_dma.c
    src/multi_audio_legacy.c
)

# Include directories
target_include_directories(multi_audio_i2s PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/include
)

# Link required libraries
target_link_libraries(multi_audio_i2s
    pico_stdlib
    hardware_pio
    hardware_dma
    hardware_gpio
    hardware_irq
    hardware_clocks
    pico_audio
)

# Generate PIO header from .pio file
pico_generate_pio_header(multi_audio_i2s ${CMAKE_CURRENT_LIST_DIR}/multi_audio_i2s.pio)

# Compile definitions
target_compile_definitions(multi_audio_i2s PRIVATE
    PICO_AUDIO_I2S_DATA_PIN=28
    PICO_AUDIO_I2S_CLOCK_PIN_BASE=26
)

# Example program would go here when examples/ directory exists