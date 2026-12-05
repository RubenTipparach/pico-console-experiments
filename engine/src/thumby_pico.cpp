// The Thumby runner: a 72x40 SSD1306 over SPI, six buttons, and a loop.
//
// The Thumby is an RP2040 like the PicoSystem, with 2 MB of flash, a one bit
// 72x40 OLED and no 32blit board config, so this is written against the Pico
// SDK directly. It is the only file in the repo that knows the Thumby's pins,
// which is the Thumby's half of rule 6: board differences live in the engine,
// never in a game.
//
// Pins, from TinyCircuits' own Thumby library (Thumby.h) and the CircuitPython
// board definition, which agree:
//
//   OLED   SPI0  SCK 18  MOSI 19  CS 16  DC 17  RESET 20
//   dpad   left 3  up 4  right 5  down 6   (pulled up, low when pressed)
//   A 27   B 24
//   speaker 28
//
// USB serial is switched on for one reason: it carries the Pico SDK's reset
// interfaces, so an uploader can put a running Thumby back into BOOTSEL by
// opening the port at 1200 baud (or with picotool), without the player
// having to power cycle it holding the dpad down. Nothing is printed.

#include "pse/thumby.hpp"

#include <initializer_list>

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"

namespace pse {
namespace thumby {
namespace {

constexpr uint k_pin_sck = 18;
constexpr uint k_pin_mosi = 19;
constexpr uint k_pin_cs = 16;
constexpr uint k_pin_dc = 17;
constexpr uint k_pin_reset = 20;
constexpr uint k_pin_speaker = 28;

struct ButtonPin {
    uint pin;
    uint8_t bit;
};

constexpr ButtonPin k_buttons[] = {
    {3, k_mono_left}, {5, k_mono_right}, {4, k_mono_up},
    {6, k_mono_down}, {27, k_mono_a},    {24, k_mono_b},
};

// The panel is a 128 column controller with 72 columns of glass, starting
// at column 28. Five pages of eight rows make the forty.
constexpr uint8_t k_first_column = 28;
constexpr uint8_t k_last_column = k_first_column + k_mono_width - 1;

void command(uint8_t value) {
    gpio_put(k_pin_dc, 0);
    gpio_put(k_pin_cs, 0);
    spi_write_blocking(spi0, &value, 1);
    gpio_put(k_pin_cs, 1);
}

void init_display() {
    spi_init(spi0, 10 * 1000 * 1000);
    gpio_set_function(k_pin_sck, GPIO_FUNC_SPI);
    gpio_set_function(k_pin_mosi, GPIO_FUNC_SPI);

    for (uint pin : {k_pin_cs, k_pin_dc, k_pin_reset}) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_OUT);
        gpio_put(pin, 1);
    }

    gpio_put(k_pin_reset, 0);
    sleep_ms(10);
    gpio_put(k_pin_reset, 1);
    sleep_ms(10);

    // TinyCircuits' sequence, byte for byte (Thumby.cpp, Thumby::begin).
    static const uint8_t k_init[] = {
        0xAE,        // display off
        0xD5, 0x80,  // clock divide
        0xD3, 0x00,  // display offset
        0x40,        // start line 0
        0xA4,        // follow RAM
        0xA6,        // not inverted
        0x8D, 0x14,  // charge pump on
        0x20, 0x00,  // horizontal addressing
        0xA1,        // segment remap
        0xC8,        // COM scan descending
        0x81, 30,    // contrast
        0xD9, 0xF1,  // precharge
        0xDB, 0x20,  // VCOM detect
        0xA8, 39,    // multiplex: forty rows
        0xDA, 0x12,  // COM pins
        0xAD, 0x30,  // internal IREF
        0xAF,        // display on
    };
    for (uint8_t value : k_init) command(value);
}

void show(const MonoCanvas& canvas) {
    command(0x21);
    command(k_first_column);
    command(k_last_column);
    command(0x22);
    command(0);
    command(k_mono_height / 8 - 1);
    gpio_put(k_pin_dc, 1);
    gpio_put(k_pin_cs, 0);
    spi_write_blocking(spi0, canvas.data(), k_mono_bytes);
    gpio_put(k_pin_cs, 1);
}

void init_buttons() {
    for (const ButtonPin& button : k_buttons) {
        gpio_init(button.pin);
        gpio_set_dir(button.pin, GPIO_IN);
        gpio_pull_up(button.pin);
    }
    // The speaker is not used yet. Held low so it does not float and hum.
    gpio_init(k_pin_speaker);
    gpio_set_dir(k_pin_speaker, GPIO_OUT);
    gpio_put(k_pin_speaker, 0);
}

uint8_t read_buttons() {
    uint8_t held = 0;
    for (const ButtonPin& button : k_buttons) {
        if (!gpio_get(button.pin)) held |= button.bit;
    }
    return held;
}

// Steps of 10 ms, like the 32blit SDK's update(), and a frame every 20.
constexpr uint32_t k_tick_us = 10000;
constexpr uint32_t k_frame_us = 20000;
// After a stall (a long flash write, a debugger), catch up this much at most
// rather than running the sim flat out to make up lost time.
constexpr int k_max_catch_up = 5;

MonoCanvas g_canvas;

}  // namespace

void run(const MonoGame& game) {
    stdio_init_all();
    init_buttons();
    init_display();

    game.init();

    uint8_t previous = 0;
    uint64_t next_tick = time_us_64();
    uint64_t next_frame = next_tick;
    for (;;) {
        const uint64_t now = time_us_64();
        int steps = 0;
        while (now >= next_tick && steps < k_max_catch_up) {
            MonoInput input;
            input.held = read_buttons();
            input.pressed = static_cast<uint8_t>(input.held & ~previous);
            previous = input.held;
            game.update(input);
            next_tick += k_tick_us;
            steps++;
        }
        if (steps == k_max_catch_up) next_tick = now + k_tick_us;

        if (now >= next_frame) {
            game.render(g_canvas);
            show(g_canvas);
            next_frame = now + k_frame_us;
        }
        sleep_us(500);
    }
}

}  // namespace thumby
}  // namespace pse
