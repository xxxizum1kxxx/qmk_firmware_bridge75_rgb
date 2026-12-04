[English](readme.md) | 简体中文

# Shortcut Bridge75 QMK 固件（`wireless-3.0`）

本仓库基于 [`emolitor/qmk_firmware`](https://github.com/emolitor/qmk_firmware) 与 [`emolitor/qmk_userspace_via`](https://github.com/emolitor/qmk_userspace_via)（Bridge75 无线移植、自定义 WB32 GPIO+DMA WS2812 驱动及 VIA 配置）构建，是专用于 **Shortcut Bridge75** 三模机械键盘（主控：Westberry `WB32FQ95` LQFP64 + 无线模块：WCH `CH582F`）的个人维护版 QMK 固件分支。  
仓库持续跟随上游 [`qmk/qmk_firmware`](https://github.com/qmk/qmk_firmware)（ChibiOS 21.11.5，VIA v13 协议），同时保持 QMK 核心目录零侵入，将全部硬件适配与无线驱动隔离在 `keyboards/shortcut/` 目录内。

---

## 支持的键盘变体

| 编译目标 | 型号名称 | USB VID:PID | 灯珠数 | RGB 灯效 | 内置 Keymap | VIA 定义文件 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `shortcut/bridge75/ansi` | Bridge75 ANSI | `0xFFFE:0x003E` | 81 | 17 种 RGB Matrix 动画 | `default`, `via` | [`shortcut_bridge75_ansi_via.json`](keyboards/shortcut/bridge75/ansi/keymaps/via/shortcut_bridge75_ansi_via.json) |
| `shortcut/bridge75/ansi_norgb` | Bridge75 NoRGB | `0xFFFE:0x003E` | 6（指示灯） | 无 | `default`, `via` | —（ANSI 布局，无背光动画） |
| `shortcut/bridge75/iso` | Bridge75 ISO | `0xFFFE:0x0094` | 83 | 17 种 RGB Matrix 动画 | `default`, `via` | [`shortcut_bridge75_iso_via.json`](keyboards/shortcut/bridge75/iso/keymaps/via/shortcut_bridge75_iso_via.json) |

---

## 核心特性

- **三模无线 / 有线切换**：
  - **有线 USB**（`FN + ~`）：支持 `Remote Wakeup`（`0xa0`），启用 `-DNO_USB_STARTUP_CHECK` 防止无线开机时卡死等待 USB 枚举。
  - **3 通道蓝牙**（`FN + 1` / `2` / `3`）：蓝牙广播名为 `Bridge75 BT1` / `BT2` / `BT3`（`MD_BT_NAME = "Bridge75 BT$"`），支持标准 BLE HID（`0x1812`）与电池电量服务（`0x180f`）。
  - **2.4GHz 无线**（`FN + 4`）：配合接收器（`05ac:024f`）工作。短按切通道，长按 `FN + 1/2/3/4` 满 3 秒进入配对/对码模式。
- **自定义 WB32 GPIO+DMA 三相编码 WS2812 驱动**（[`ws2812_custom.c`](keyboards/shortcut/bridge75/ws2812_custom.c)）：
  - 采用非循环双缓冲顺序块 DMA（块大小 `504` 相位，72 MHz 下每相位 `389 ns`，`5 ms` 超时保护）。
  - 彻底规避 WB32 定时器 PWM+DMA 切块毛刺与 bitbang 阻塞无线 UART 的问题。
- **原生 USB & 2.4G 无线 VIA v13 支持**：
  - 基于 QMK 原生 `host_driver_t.send_raw_hid` 实现（[`md_raw.c`](keyboards/shortcut/wireless/md_raw.c)），内置 `via` keymap 与完整对齐的 VIA JSON（12 项自定义键码 + 17 项 RGB Matrix 灯效）。
  - 修复 [`module.c`](keyboards/shortcut/wireless/module.c) 中 `CH582F` 对 `MD_SND_CMD_RAW`（`0x91`）无 UART ACK 导致的 2.4G VIA 重发死锁问题。
- **外部 SPI Flash 磨损均衡 EEPROM**：
  - 使用 `8 KB`（`8192` 字节）SPI Flash 模拟存储（`SPIDQ`），断电保留改键、灯效配置及 16 个宏槽位（`3,335` 字节宏缓冲区）。
- **低功耗与深睡优化**：
  - 有线模式静置约 2.6 分钟自动关闭 RGB 并切断 `LED_POWER_EN_PIN` 供电，按键即亮。
  - 无线模式静置 5 分钟进入 STOP LP4 深睡（`LPWR_TIMEOUT = 300000`），通过 `WB32_WAKE_RESET_HACK` 与 `PWR->GPREG0` 实现深睡唤醒快速重启且不误进 Bootloader。
  - 支持 `FN + \`（`USBSLP`）切换禁止休眠开关并写入 EEPROM 持久化。
- **无线 NKRO 与 USB 唤醒防误触**：
  - 保留自定义 `wireless_send_nkro()`，规避无线模式无协议标志引发的粘键/连发问题。
  - 通过 `pre_process_record_kb()` 与 QMK `#23389` 唤醒矩阵同步（`update_matrix_state_after_wakeup()`），唤醒主机时不向锁屏密码框误输入按键。
- **实机验证完备**：
  - 已完成 USB、蓝牙 BT1、2.4G 三模全量自动化实机回归（**24 / 24 PASS**），详见 [`keyboards/shortcut/bridge75/TESTING.md`](keyboards/shortcut/bridge75/TESTING.md)。

---

## FN 组合键与指示灯说明

### FN 组合键速查

| 组合键 | 键码 | 功能说明 |
| :--- | :--- | :--- |
| `FN + ~` | `BT_USB` | 切换到有线 USB 模式 |
| `FN + 1` / `2` / `3` | `BT_HOST1` ~ `BT_HOST3` | 短按切换蓝牙通道 1/2/3；长按 3 秒进入蓝牙配对 |
| `FN + 4` | `BT_2_4G` | 短按切换到 2.4G 模式；长按 3 秒进入 2.4G 对码 |
| `FN + Z` | `RM_TOGG` | 开关 RGB 背光 |
| `FN + X` / `C` | `RM_NEXT` / `RM_PREV` | 切换下一个 / 上一个灯效（共 17 种动画） |
| `FN + V` / `B` | `RM_HUEU` / `RM_HUED` | 增加 / 减少色相（Hue） |
| `FN + N` / `M` | `RM_SATU` / `RM_SATD` | 增加 / 减少饱和度（Saturation） |
| `FN + ,` / `.` | `RM_VALU` / `RM_VALD` | 调亮 / 调暗亮度（Value） |
| `FN + \` | `USBSLP` | 切换禁止休眠开关（关闭有线自动熄灯与无线深睡） |
| `FN + Win` | `PDF(MAC_B)` / `PDF(WIN_B)` | 切换 WIN / MAC 基础层 |
| `FN + ESC` | `EE_CLR` | 清空 EEPROM 恢复出厂设置（每次按下仅触发一次） |
| `FN + F1`..`F12` | 媒体 / 亮度控制 | 屏幕亮度、调度中心、启动台、媒体播放与音量调节 |

### 指示灯逻辑

- **大小写锁定（CapsLock）**：开启时 `CapsLock` 键常亮纯白灯。
- **FN 层 HUD**：按住 `FN` 时，当前层已映射键位亮起提示色——WIN 模式（`Layer 1`）为**橘色**，MAC 模式（`Layer 3`）为**蓝色**。
- **电量与充电（按住 `FN` 观察 `ESC` 键）**：
  - **白色**：已插线且正在充电
  - **绿色**：> 90% ｜ **蓝色**：> 50% ｜ **黄色**：> 10% ｜ **红色**：1%–10%
- **五模通道与配对指示灯（有线 `` ` `` 含 RGB 机型 / 蓝牙 `1` `2` `3` / 2.4G `4`）**：
  - **柔和蓝高频快闪**（`128 ms` / ~3.9 Hz）：蓝牙正在配对（`MD_STATE_PAIRING`）
  - **柔和绿高频快闪**（`128 ms` / ~3.9 Hz）：2.4G 正在对码（`MD_STATE_PAIRING`）
  - **白灯慢闪**（`800 ms`）：未连接 / 回连中（无论是否按住 `FN` 均全局持续闪烁提示）
  - **白灯常亮**：切入或连接成功时全局常亮约 `1.5` 秒提示，日常按住 `FN` 时已连接通道常亮白灯指示当前状态

---

## 编译与校验

### 使用 Podman（`ghcr.io/qmk/qmk_cli`）

```bash
# 对全部 3 个变体执行严格 Lint 校验
for kb in shortcut/bridge75/ansi shortcut/bridge75/ansi_norgb shortcut/bridge75/iso; do
  podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
    bash -c "git config --global --add safe.directory '*' && qmk lint -kb $kb -km default --strict"
done

# 全量编译 3 个变体的 default 与 via 固件
for kb in shortcut/bridge75/ansi shortcut/bridge75/ansi_norgb shortcut/bridge75/iso; do
  for km in default via; do
    podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
      bash -c "git config --global --add safe.directory '*' && qmk compile -kb $kb -km $km"
  done
done
```

### 使用本地 QMK CLI 环境

```bash
qmk compile -kb shortcut/bridge75/ansi -km via
```

### GitHub Actions CI

[`.github/workflows/em-build.yml`](.github/workflows/em-build.yml) 会对全部 3 个变体执行严格 Lint，并编译生成 `via` 固件（`shortcut_bridge75_*_via_*.bin`）。支持手动 `workflow_dispatch` 触发，或在推送 `em-*` 标签时自动创建 Pre-release 并附带 3 个固件二进制与 ANSI/ISO VIA JSON 定义文件。

---

## 刷机（WB32 DFU）与 VIA 配置

1. **进入 DFU 模式**：拔掉 USB 线并关闭电源开关（确保完全断电），按住 `ESC`（`[0,0]`）的同时插入 USB 线，设备将枚举为 WB32 DFU（`342d:dfa0`）。
2. **刷入固件**：
   ```bash
   qmk flash -kb shortcut/bridge75/ansi -km via
   # 或直接使用 wb32-dfu-updater_cli：
   wb32-dfu-updater_cli -t -s 0x08000000 -D shortcut_bridge75_ansi_via.bin
   ```
   > 深睡唤醒会通过 `PWR->GPREG0` 跳过 `bootmagic_scan`，因此进 DFU 前务必先彻底断电。
3. **在 VIA 中配置**：
   - 使用 Chromium 内核浏览器打开 [`https://usevia.app`](https://usevia.app)（支持有线 USB 与 2.4G 接收器模式）。
   - 进入 **Settings**，开启 **Show Design tab**。
   - 在 **Design** 页面加载对应型号的 JSON 定义文件：
     - ANSI：[`keyboards/shortcut/bridge75/ansi/keymaps/via/shortcut_bridge75_ansi_via.json`](keyboards/shortcut/bridge75/ansi/keymaps/via/shortcut_bridge75_ansi_via.json)
     - ISO：[`keyboards/shortcut/bridge75/iso/keymaps/via/shortcut_bridge75_iso_via.json`](keyboards/shortcut/bridge75/iso/keymaps/via/shortcut_bridge75_iso_via.json)
4. **Linux `udev` 权限规则**：针对 DFU（`342d:dfa0`）、USB VIA（`fffe:003e`）与 2.4G VIA（`05ac:024f`）的免 sudo 规则参见 [`keyboards/shortcut/bridge75/TESTING.md`](keyboards/shortcut/bridge75/TESTING.md)。

---

## 仓库结构

- [`keyboards/shortcut/bridge75/`](keyboards/shortcut/bridge75/readme.md) — 硬件定义、自定义 WS2812 DMA 驱动（`ws2812_custom.c`）、`default` / `via` 键位、VIA JSON 与[实机测试清单](keyboards/shortcut/bridge75/TESTING.md)
- `keyboards/shortcut/wireless/` — CH582F 串口通信协议、双模 HID 路由、低功耗 STOP 深睡与 USB 挂起处理
- [`.github/workflows/em-build.yml`](.github/workflows/em-build.yml) — Lint、编译与 Release 工作流
- [`AGENTS.md`](AGENTS.md) — 开发约束、硬件怪癖清单与三模回归测试规范

---

## 致谢与协议

- 基于 [QMK Firmware](https://github.com/qmk/qmk_firmware) 构建
- Bridge75 硬件与无线移植源自 Wind（`@yelishang`）、Westberry Technology 与 [`emolitor`](https://github.com/emolitor) 的工作
- 遵循 **GPL-2.0-or-later** 开源协议
