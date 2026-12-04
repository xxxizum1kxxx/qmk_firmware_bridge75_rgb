# Bridge75

[Project README](../../../readme.md) | [中文说明](../../../README.zh-CN.md) | [Testing Checklist](TESTING.md)

The **Shortcut Bridge75** uses a **Westberry Tech WB32FQ95** MCU in an LQFP64 package (`wb32-dfu` bootloader, `342d:dfa0`), paired with a **WCH CH582F** wireless module over UART (`PA9`/`PA10`) for Bluetooth and 2.4GHz connectivity, an external **SPI Flash** (`SPIDQ`, 8 KB wear-leveling EEPROM backing store), and **WS2812** RGB LEDs on `PB10`. This Bridge75 port and its custom WB32 GPIO+DMA WS2812 driver are based on [`emolitor/qmk_firmware`](https://github.com/emolitor/qmk_firmware) and [`emolitor/qmk_userspace_via`](https://github.com/emolitor/qmk_userspace_via).

## Variants

| Target | Name | USB VID:PID | LED Count | RGB Animations | Keymaps |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `shortcut/bridge75/ansi` | Bridge75 ANSI | `0xFFFE:0x003E` | 81 | 17 RGB Matrix effects | `default`, `via` |
| `shortcut/bridge75/ansi_norgb` | Bridge75 NoRGB | `0xFFFE:0x003E` | 6 (indicators only) | None | `default`, `via` |
| `shortcut/bridge75/iso` | Bridge75 ISO | `0xFFFE:0x0094` | 83 | 17 RGB Matrix effects | `default`, `via` |

## Custom Implementation & Behavioral Notes

* **WS2812 GPIO+DMA Driver (`ws2812_custom.c`)**: Uses a non-circular, double-buffered sequential block DMA transfer (`WS2812_DRIVER = custom`, block size `504`, `389 ns` per phase at 72 MHz, `5 ms` safety timeout) driving `PB10` via GPIO `BSRR`. This replaces both PWM+DMA (which leaks stale CCR pulses across chunk boundaries on WB32) and bitbang (which blocks wireless UART interrupts).
* **RGB Toggle & HUD Indicators**:
  * RGB Matrix can be toggled with `FN + Z` (`RM_TOGG`) or dimmed with `FN + .` (`RM_VALD`).
  * HUD indicators remain active on demand even when RGB Matrix backlight is disabled via `FN + Z` or VIA (`Effect = 0`), while stopping WS2812 DMA flushes when no indicator is active to save power.
  * Holding `FN` highlights mapped layer keys in **orange** (`RGB_ADJ_ORANGE`) in WIN mode and **blue** (`RGB_ADJ_BLUE`) in MAC mode.
  * While holding `FN`, `ESC` displays charging status (white) or battery level (green >90%, blue >50%, yellow >10%, red 1–10%).
  * CapsLock lights solid white when active.
  * Channel indicator (`~` for USB on RGB variants; `1`/`2`/`3`/`4` for BT1–BT3/2.4G):
    * **Fast-blinking soft blue** (`128 ms` / ~3.9 Hz): Bluetooth pairing (`MD_STATE_PAIRING`).
    * **Fast-blinking soft green** (`128 ms` / ~3.9 Hz): 2.4GHz pairing (`MD_STATE_PAIRING`).
    * **Slow-blinking white** (`800 ms`): Disconnected / reconnecting (always shown both globally and while holding `FN`).
    * **Solid white**: Shown globally for `1.5 s` (`CONNECTED_CONFIRM_MS`) upon switching to or completing connection on a channel, and persistently while holding `FN` when connected.
* **Wireless & VIA Protocol**:
  * Bluetooth devices advertise as `Bridge75 BT1`, `Bridge75 BT2`, and `Bridge75 BT3` (`MD_BT_NAME = "Bridge75 BT$"`).
  * RAW HID (VIA v13) uses QMK's native `host_driver_t.send_raw_hid` (`md_raw.c`) over both wired USB and the 2.4GHz dongle (`05ac:024f`), with CH582F `MD_SND_CMD_RAW` (`0x91`) no-ACK handling in `../wireless/module.c`.
  * `wireless_send_nkro()` handles >6-key rollover in wireless mode to prevent stuck or duplicate keypresses.
* **Power Management & Deep Sleep**:
  * Wired USB mode disables RGB and cuts `LED_POWER_EN_PIN` after ~2.6 minutes of inactivity (`USB_RGB_TIMEOUT_MS`), waking on the next keypress.
  * Wireless mode enters STOP LP4 deep sleep after 5 minutes (`LPWR_TIMEOUT = 300000`) and resets on wake (`WB32_WAKE_RESET_HACK`). `bootmagic_scan()` checks `PWR->GPREG0 == 0x5AA5` so deep-sleep wakes skip the bootmagic delay and reboot directly into the active session.
  * `FN + \` (`USBSLP`) toggles sleep-inhibit mode (persisted in EEPROM).

## Building & Linting

```bash
# Strict lint (using Podman + ghcr.io/qmk/qmk_cli)
podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
  bash -c "git config --global --add safe.directory '*' && qmk lint -kb shortcut/bridge75/ansi -km default --strict"

# Compile default or bundled via keymap
qmk compile -kb shortcut/bridge75/ansi -km default
qmk compile -kb shortcut/bridge75/ansi -km via
```

## Flashing & VIA

1. Completely power off / unplug the keyboard, hold `ESC` (`[0,0]`), and plug in the USB cable to enter `wb32-dfu` (`342d:dfa0`).
2. Flash the compiled firmware:
   ```bash
   qmk flash -kb shortcut/bridge75/ansi -km via
   ```
3. To configure via [VIA](https://usevia.app), enable **Show Design tab** in VIA Settings and load:
   * ANSI: [`ansi/keymaps/via/shortcut_bridge75_ansi_via.json`](ansi/keymaps/via/shortcut_bridge75_ansi_via.json)
   * ISO: [`iso/keymaps/via/shortcut_bridge75_iso_via.json`](iso/keymaps/via/shortcut_bridge75_iso_via.json)
