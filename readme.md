English | [简体中文](README.zh-CN.md)

# Shortcut Bridge75 QMK Firmware (`wireless-3.0`)

A personal QMK firmware fork dedicated exclusively to the **Shortcut Bridge75** tri-mode mechanical keyboard (Westberry `WB32FQ95` LQFP64 MCU + WCH `CH582F` wireless module), built upon [`emolitor/qmk_firmware`](https://github.com/emolitor/qmk_firmware) and [`emolitor/qmk_userspace_via`](https://github.com/emolitor/qmk_userspace_via) (Bridge75 wireless port, custom WB32 GPIO+DMA WS2812 driver, and VIA definitions).  
This repository tracks upstream [`qmk/qmk_firmware`](https://github.com/qmk/qmk_firmware) (ChibiOS 21.11.5, VIA protocol v13) while keeping QMK core directories unmodified and isolating all hardware-specific support under `keyboards/shortcut/`.

---

## Supported Variants

| Variant Target | Name | USB VID:PID | LEDs | RGB Animations | Keymaps | VIA Definition |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `shortcut/bridge75/ansi` | Bridge75 ANSI | `0xFFFE:0x003E` | 81 | 17 RGB Matrix effects | `default`, `via` | [`shortcut_bridge75_ansi_via.json`](keyboards/shortcut/bridge75/ansi/keymaps/via/shortcut_bridge75_ansi_via.json) |
| `shortcut/bridge75/ansi_norgb` | Bridge75 NoRGB | `0xFFFE:0x003E` | 6 (indicators) | None | `default`, `via` | — (ANSI layout, no RGB animations) |
| `shortcut/bridge75/iso` | Bridge75 ISO | `0xFFFE:0x0094` | 83 | 17 RGB Matrix effects | `default`, `via` | [`shortcut_bridge75_iso_via.json`](keyboards/shortcut/bridge75/iso/keymaps/via/shortcut_bridge75_iso_via.json) |

---

## Key Features

- **Tri-Mode Connectivity**:
  - **Wired USB** (`FN + ~`) with `Remote Wakeup` (`0xa0`) and `-DNO_USB_STARTUP_CHECK` so wireless boots never stall waiting for USB enumeration.
  - **3-Channel Bluetooth** (`FN + 1` / `2` / `3`), advertised as `Bridge75 BT1` / `BT2` / `BT3` (via `MD_BT_NAME = "Bridge75 BT$"`) with BLE HID (`0x1812`) and Battery Service (`0x180f`) reporting.
  - **2.4GHz Wireless** (`FN + 4`) via the bundled dongle (`05ac:024f`). Long-press `FN + 1/2/3/4` for 3 seconds to enter pairing mode.
- **Custom WB32 GPIO+DMA 3-Phase WS2812 Driver** ([`ws2812_custom.c`](keyboards/shortcut/bridge75/ws2812_custom.c)):
  - Non-circular double-buffered sequential block DMA (`504` phases/block, `389 ns` per phase at 72 MHz, `5 ms` safety timeout).
  - Eliminates PWM+DMA timer transition glitches and bitbang UART interference with wireless traffic.
- **Built-in VIA v13 Over USB and 2.4G Wireless**:
  - Uses QMK's native `host_driver_t.send_raw_hid` (`md_raw.c`), bundled `via` keymaps, and aligned VIA JSON definitions (12 custom keycodes + 17 RGB Matrix effects).
  - Includes the `CH582F` `MD_SND_CMD_RAW` (`0x91`) no-ACK fix in [`module.c`](keyboards/shortcut/wireless/module.c), preventing 2.4G VIA queue deadlocks.
- **External SPI Flash Wear-Leveling EEPROM**:
  - 8 KB (`8192` bytes) SPI Flash backing store (`SPIDQ`), providing persistent keymaps, RGB settings, and 16 macro slots (`3,335` bytes macro buffer).
- **Power Management & Deep Sleep**:
  - Wired USB RGB inactivity timeout (~2.6 minutes, cutting `LED_POWER_EN_PIN` and restoring on keypress).
  - Wireless STOP LP4 deep sleep after 5 minutes (`LPWR_TIMEOUT = 300000`) with `WB32_WAKE_RESET_HACK` and `PWR->GPREG0` fast wake skipping `bootmagic_scan`.
  - Sleep-inhibit toggle (`FN + \`, `USBSLP`) persisted in EEPROM.
- **Wireless NKRO & USB Wakeup**:
  - Custom `wireless_send_nkro()` prevents stuck or duplicate keypresses in wireless mode.
  - `pre_process_record_kb()` + QMK `#23389` wakeup handling (`update_matrix_state_after_wakeup()`) suppresses ghost characters when waking the host from USB suspend.
- **Hardware Verification**:
  - 24/24 automated tri-mode tests passed across USB, Bluetooth BT1, and 2.4GHz wireless; see [`keyboards/shortcut/bridge75/TESTING.md`](keyboards/shortcut/bridge75/TESTING.md).

---

## FN Shortcuts & Indicator LEDs

### FN Key Shortcuts

| Shortcut | Keycode | Function |
| :--- | :--- | :--- |
| `FN + ~` | `BT_USB` | Switch to wired USB mode |
| `FN + 1` / `2` / `3` | `BT_HOST1` ~ `BT_HOST3` | Short press: switch BT channel 1/2/3; hold 3s: enter pairing mode |
| `FN + 4` | `BT_2_4G` | Short press: switch to 2.4GHz mode; hold 3s: enter 2.4GHz pairing |
| `FN + Z` | `RM_TOGG` | Toggle RGB Matrix on/off |
| `FN + X` / `C` | `RM_NEXT` / `RM_PREV` | Next / previous RGB effect (17 animations) |
| `FN + V` / `B` | `RM_HUEU` / `RM_HUED` | Increase / decrease hue |
| `FN + N` / `M` | `RM_SATU` / `RM_SATD` | Increase / decrease saturation |
| `FN + ,` / `.` | `RM_VALU` / `RM_VALD` | Increase / decrease brightness |
| `FN + \` | `USBSLP` | Toggle sleep-inhibit (disables USB RGB timeout & wireless deep sleep) |
| `FN + Win` | `PDF(MAC_B)` / `PDF(WIN_B)` | Switch between WIN and MAC base layers |
| `FN + ESC` | `EE_CLR` | Clear EEPROM (triggers once per press) |
| `FN + F1`..`F12` | Media / Brightness | Screen brightness, Mission Control, Launchpad, media playback & volume |

### Indicator LEDs

- **CapsLock**: Solid white when CapsLock is active.
- **FN Layer HUD**: While holding `FN`, mapped keys light up **orange** in WIN mode (`Layer 1`) or **blue** in MAC mode (`Layer 3`).
- **Battery / Charging (`ESC` while holding `FN`)**:
  - **White**: USB plugged in and charging
  - **Green**: > 90% | **Blue**: > 50% | **Yellow**: > 10% | **Red**: 1–10%
- **Channel & Pairing Status (`` ` `` for USB on RGB variants; `1` / `2` / `3` / `4` for BT1–BT3 / 2.4G)**:
  - **Fast-blinking soft blue** (`128 ms` / ~3.9 Hz): Bluetooth pairing (`MD_STATE_PAIRING`)
  - **Fast-blinking soft green** (`128 ms` / ~3.9 Hz): 2.4GHz pairing (`MD_STATE_PAIRING`)
  - **Slow-blinking white** (`800 ms`): Disconnected / reconnecting (always shown globally and while holding `FN`)
  - **Solid white**: Shown globally for `1.5 s` upon switching to or connecting on a channel, and persistently while holding `FN` when connected

---

## Building & Linting

### Using Podman (`ghcr.io/qmk/qmk_cli`)

```bash
# Strict lint across all 3 variants
for kb in shortcut/bridge75/ansi shortcut/bridge75/ansi_norgb shortcut/bridge75/iso; do
  podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
    bash -c "git config --global --add safe.directory '*' && qmk lint -kb $kb -km default --strict"
done

# Compile default and via keymaps for all 3 variants
for kb in shortcut/bridge75/ansi shortcut/bridge75/ansi_norgb shortcut/bridge75/iso; do
  for km in default via; do
    podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
      bash -c "git config --global --add safe.directory '*' && qmk compile -kb $kb -km $km"
  done
done
```

### Using a Local QMK CLI Environment

```bash
qmk compile -kb shortcut/bridge75/ansi -km via
```

### GitHub Actions CI

[`.github/workflows/em-build.yml`](.github/workflows/em-build.yml) runs strict lint on all 3 variants and builds the `via` firmware binaries (`shortcut_bridge75_*_via_*.bin`). It can be triggered manually (`workflow_dispatch`) or automatically on tags matching `em-*` (publishing a pre-release with all 3 `.bin` files and the ANSI/ISO VIA JSON definitions).

---

## Flashing (WB32 DFU) & VIA Setup

1. **Enter DFU Bootloader**: Turn off / unplug the keyboard, hold `ESC` (`[0,0]`), and plug in the USB cable. The device enumerates as WB32 DFU (`342d:dfa0`).
2. **Flash Firmware**:
   ```bash
   qmk flash -kb shortcut/bridge75/ansi -km via
   # or directly with wb32-dfu-updater_cli:
   wb32-dfu-updater_cli -t -s 0x08000000 -D shortcut_bridge75_ansi_via.bin
   ```
   *(Note: Fast wake skips `bootmagic_scan` via `PWR->GPREG0` on soft resets; always power-cycle completely before holding `ESC` to enter DFU.)*
3. **Configure with VIA**:
   - Open [`https://usevia.app`](https://usevia.app) in a Chromium-based browser (works over wired USB or the 2.4GHz dongle).
   - Go to **Settings** and enable **Show Design tab**.
   - Open the **Design** tab and load the JSON file for your variant:
     - ANSI: [`keyboards/shortcut/bridge75/ansi/keymaps/via/shortcut_bridge75_ansi_via.json`](keyboards/shortcut/bridge75/ansi/keymaps/via/shortcut_bridge75_ansi_via.json)
     - ISO: [`keyboards/shortcut/bridge75/iso/keymaps/via/shortcut_bridge75_iso_via.json`](keyboards/shortcut/bridge75/iso/keymaps/via/shortcut_bridge75_iso_via.json)
4. **Linux `udev` Permissions**: Non-root `udev` rules for DFU (`342d:dfa0`), USB VIA (`fffe:003e`), and 2.4G VIA (`05ac:024f`) are listed in [`keyboards/shortcut/bridge75/TESTING.md`](keyboards/shortcut/bridge75/TESTING.md).

---

## Repository Structure

- [`keyboards/shortcut/bridge75/`](keyboards/shortcut/bridge75/readme.md) — Hardware definitions, custom WS2812 DMA driver (`ws2812_custom.c`), `default` and `via` keymaps, VIA JSONs, and [testing checklist](keyboards/shortcut/bridge75/TESTING.md)
- `keyboards/shortcut/wireless/` — CH582F UART protocol, transport/HID routing, low-power STOP sleep, and suspend handling
- [`.github/workflows/em-build.yml`](.github/workflows/em-build.yml) — Lint, build, and release workflow
- [`AGENTS.md`](AGENTS.md) — Development rules, hardware quirks checklist, and regression test workflow

---

## Credits & License

- Built on [QMK Firmware](https://github.com/qmk/qmk_firmware)
- Bridge75 wireless & board port originally derived from work by Wind (`@yelishang`), Westberry Technology, and [`emolitor`](https://github.com/emolitor)
- Licensed under **GPL-2.0-or-later**
