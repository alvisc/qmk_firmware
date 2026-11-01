# ck351

![ck351](imgur.com image replace me!)

*A short description of the keyboard/project*

* Keyboard Maintainer: [alsc](https://github.com/alsc)
* Hardware Supported: *The PCBs, controllers supported*
* Hardware Availability: *Links to where you can find this hardware*

Make example for this keyboard (after setting up your build environment):

    make ck351:default

Flashing example for this keyboard:

    make ck351:default:flash

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information. Brand new to QMK? Start with our [Complete Newbs Guide](https://docs.qmk.fm/#/newbs).

## Bootloader

Enter the bootloader in 3 ways:

* **Bootmagic reset**: Hold down the key at (0,0) in the matrix (usually the top left key or Escape) and plug in the keyboard
* **Physical reset button**: Briefly press the button on the back of the PCB - some may have pads you must short instead
* **Keycode in layout**: Press the key mapped to `QK_BOOT` if it is available

## Raw HID RGB protocol

Raw HID reports are 32 bytes. Multi-byte fields are not used; RGB channels are
8-bit values. Responses contain `command | 0x80` in byte 0 and a status in byte
1 (`0` success, `1` unknown command, `2` invalid LED index). Other response
bytes are zero.

| Command | Request bytes | Description |
| --- | --- | --- |
| `0x01` | `[0]=cmd, [1]=LED index, [2]=R, [3]=G, [4]=B` | Set LED 0-107 and take control from QMK RGB effects |
| `0x02` | `[0]=cmd, [1]=R, [2]=G, [3]=B` | Set all LEDs and take control from QMK RGB effects |
| `0x03` | `[0]=cmd` | Resume the QMK RGB-matrix mode |

The helper script in `tools/ck351_rgb.py` requires Python and `hidapi`
(`python -m pip install hidapi`). Examples:

```sh
python3 tools/ck351_rgb.py all 255 0 0
python3 tools/ck351_rgb.py set 17 0 255 64
python3 tools/ck351_rgb.py resume
```
