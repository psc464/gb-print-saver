# GB Print Saver

Get your Game Boy Camera photos onto your PC with a second Game Boy and a flash cart.

GB Print Saver is a Game Boy ROM that pretends to be a Game Boy Printer. Print from the
camera as usual, and the ROM stores each picture in the flash cart's save file.
A small web page turns that file into PNGs.

![Two prints arrive, are saved and shown on the Game Boy](docs/demo.gif)

*Recorded in an emulator with generated test images.*

## Why?

I wanted my Game Boy Camera photos on my PC **without soldering and without special
hardware**. There are good printer emulators for microcontrollers such as the Arduino and
the Raspberry Pi Pico, but they need wiring or a custom board. I already had a second
Game Boy and a flash cart, so why not let those be the printer?

## What you need

- a Game Boy with a Game Boy Camera
- a second Game Boy with a flash cart that writes saves to an SD card
- a normal link cable that fits both

## Get your photos

1. Download `gb-print-saver.gb` from the [Releases page](../../releases), copy it to the SD card and start it
   on the second Game Boy.
2. Connect both Game Boys while they are switched off, then switch them on.
3. Print from the Game Boy Camera. The second Game Boy shows `SAVED!`.
4. Write the save to the SD card. **Many flash carts only do this when you start a different
   ROM**, so go back to the cart's menu and start one.
5. Open `converter.html` in your browser and drop the `.sav` file on it. Save the images as
   PNGs, one by one or all as a ZIP. Nothing is uploaded.
6. Only when you have your PNGs: erase the images in the ROM with SELECT+START.

| Button | Action |
|---|---|
| A | view images (left/right to browse, B to go back) |
| SELECT+START | erase all (asks first) |

**The converter finds no images, but the ROM shows them?** Then the file on the SD card is
out of date. Repeat step 4.

## Put your own images on the Game Boy

The converter also works the other way round. It scales any picture to 160×144, dithers it to
4 shades and adds it to an existing save.

1. Load your current `.sav`, add an image and download the new `.sav`. Keep a copy of the old one.
2. Replace the file on the SD card. The name must stay exactly the same.
3. Load the save into the cart. On the EverDrive GB menu: select the save file, choose
   `Copy File To SRAM`, then press START to run the last ROM. Do not start another ROM
   before that, or the cart may overwrite your new file with the old save.

## Good to know

- The number of images depends on the cart's save RAM, which the ROM detects by itself:
  22 with 128 KB, 11 with 64 KB, 5 with 32 KB, 1 with 8 KB.
- Only normal link speed is supported. Turn off fast printing in homebrew camera ROMs.
- Several copies of one print are stored once.

## Tested hardware

| Game Boys | Flash cart | Result |
|---|---|---|
| Game Boy Advance + Game Boy Pocket | no-name cart from AliExpress, apparently an EverDrive GB clone (32 KB save RAM) | printing, saving, converting and adding images all work |

Does it work with yours? Please open an issue and tell me.

## Build it yourself

You need `make`, `sdcc` 4.2 or newer and Python 3:

    make

`make test` plays the camera's side of the printer protocol against the ROM in mGBA. It also
needs `gcc` and the mGBA library with headers (`libmgba-dev` on Debian and Ubuntu).

## Save format

All numbers are little endian.

| Offset | Content |
|---|---|
| 0x000 | `GBPS`, version (1), image count, number of slots |
| 0x020 | one 16-byte entry per image: 0xA5, length (2), margins, palette, exposure, index, 0, checksum (2) |
| 0x200 | image data, 5760 bytes per slot, 2bpp tiles, 20 per row |

## Credits

- Printer protocol: [Pan Docs](https://gbdev.io/pandocs/Gameboy_Printer.html)
- Compiler: [SDCC](https://sdcc.sourceforge.net/). The ROM contains a small SDCC library
  routine (GPL with linking exception).
- Emulator for the tests: [mGBA](https://mgba.io)
- Idea and hardware testing by psc464, code written with AI (Claude).

## License and trademarks

[MIT](LICENSE). This is an unofficial hobby project, not affiliated with or endorsed by
Nintendo. Game Boy is a trademark of Nintendo.
