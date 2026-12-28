# Glow Reef

An original block-placing game for the ESP32-S31-Korvo-1 (V1.1) with its 4.3" 800x480 LCD subboard.
Pieces are two to nine blocks. Place three at a time on a 10x10 reef that starts with a few blocks already down. Full rows and columns clear. The game ends when no piece fits.

![Mid-game: glowing sea shapes on a dark 10 by 10 board, with the score and three waiting pieces on the right](https://raw.githubusercontent.com/tyeth/glow-reef/main/docs/screenshot.png)

## Install from your browser

[![Try it with ESP Launchpad](https://espressif.github.io/esp-launchpad/assets/try_with_launchpad.png)](https://espressif.github.io/esp-launchpad/minimal-launchpad/?flashConfigURL=https://raw.githubusercontent.com/tyeth/glow-reef/main/launchpad.toml)

1. Plug a USB cable into the board's USB-to-UART port.
2. Open the link above in desktop Chrome or Edge.
3. Connect, choose the board's serial port, and wait for flashing to finish.

This erases the whole flash, including anything already on the board.

## Flash from the command line

Use the board's USB-to-UART port:

    pip install -U esptool
    esptool --chip esp32s31 -b 460800 write-flash 0x0 firmware/glow-reef-merged.bin

Writing the merged image also resets the saved best score and settings.

## Build from source

Needs ESP-IDF v6.1.1. All drivers are in `components/`, so nothing is downloaded during the build.

    idf.py --preview set-target esp32s31
    idf.py -p PORT flash monitor

## Controls

Touch: drag a piece from the right onto the reef. It rides just above your finger and snaps to the nearest fit. Pieces that fit nowhere are dim and stay put.
Or tap a piece, tap the reef to aim, and tap the outline to place. Sliding a finger over the reef reads out each square.

| Button | Tap | Hold |
|---|---|---|
| SET | next piece | hear score and piece |
| PLAY | place, or new game when over | voice on or off |
| VOL- | previous place that fits | volume down |
| VOL+ | next place that fits | volume up |

Serial, 115200 baud: a/d previous or next place, space place, p next piece, s status, b print board, v voice, -/+ volume, N new game, ? help.

Sound: higher rows play higher notes, and left or right columns play from the left or right speaker. A high chime means the spot clears a line.

## Scoring

One point per block placed. Each block cleared scores three, multiplied by the number of lines cleared together.

## Code

- `main/game.c` rules, `main/ui.c` input and drawing, `main/audio.c` mixer: portable C
- `main/board.c` LCD, touch, buttons, codec; `main/app_main.c` main loop
- `make -f host/Makefile` runs the tests on a PC and writes screenshots to `out/`
- `tools/` regenerates the font and speech data

## Third-party parts

- `components/esp_lcd_touch*`, `components/esp_codec_dev`: Espressif, licences inside each folder
- Lettering: Comic Relief, SIL Open Font License (`licenses/`)
- Speech recorded from eSpeak NG
