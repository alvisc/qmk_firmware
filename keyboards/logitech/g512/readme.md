# G512 Carbon

Community QMK firmware port for the Logitech G512 Carbon keyboard.

* Keyboard Maintainer: [alvisc](https://github.com/alvisc)
* Hardware Supported: Logitech G512 Carbon with STM32L100R8
* Hardware Availability: [Logitech G512](https://www.logitechg.com/products/gaming/g512-mechanical-gaming-keyboard.920-008736.html)

Make example for this keyboard (after setting up your build environment):

    make logitech/g512:default

Flashing example for this keyboard:

    make logitech/g512:default:flash

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information.

## Bootloader

Enter the bootloader in one of these ways:

* **Bootmagic reset**: Hold down the key at (0,0) in the matrix (usually Escape) and plug in the keyboard
* **Keycode in layout**: Press the key mapped to `QK_BOOT` if it is available
