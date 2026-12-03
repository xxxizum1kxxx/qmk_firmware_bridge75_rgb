# AGENTS.md — Bridge75 QMK 固件仓库开发规范与约束

本文件用于指导 AI 编码助手与开发者维护本仓库（`qmk_firmware_bridge75_rgb`）。所有改动、合并上游与 PR 审查均必须遵循以下约束。

---

## 1. 仓库定位与分支策略

- **目标硬件**：仅维护 **Shortcut Bridge75**（MCU: Westberry WB32FQ95 LQFP64 + 无线芯片: WCH CH582F），包含 3 个变体：
  - `shortcut/bridge75/ansi`
  - `shortcut/bridge75/ansi_norgb`
  - `shortcut/bridge75/iso`
- **唯一主分支**：`wireless-3.0`（同时为 GitHub 默认分支）。
- **私有 Fork 隔离原则（严禁打扰任何上游）**：
  - 本仓库仅供个人维护与实验，**严格禁止**向任何上游仓库（`qmk/qmk_firmware`、`emolitor/qmk_firmware`、`emolitor/qmk_userspace_via`、`qmk/ChibiOS*` 等）执行 `git push`、发起 Pull Request、提交 Issue 或任何外部互动。
  - `upstream` 远程（`https://github.com/qmk/qmk_firmware.git`）**仅限只读 `git fetch`**（且本地应禁用其 push URL：`git remote set-url --push upstream DISABLED`）。
  - 所有推送、CI 构建与 Release 均**仅限**在本仓库 `origin`（`https://github.com/xxxizum1kxxx/qmk_firmware_bridge75_rgb.git`）内完成。
- **同步策略**：
  - 始终使用 **`git merge upstream/master`** 同步上游 QMK 改进，**禁止**对 `wireless-3.0` 执行 `rebase` 或 force-push。
  - **禁止重新引入**已清理的非 Bridge75 自定义键盘目录（如原 fork 中的 `keyboards/neo/*_trimode`、`keyboards/neo/wireless`、`keyboards/qwertykeys/qk65v2classic`）。

---

## 2. 目录边界与核心隔离规则

为了保证后续可以低成本持续同步 QMK 上游，所有自定义改动必须严格限制在以下范围：

- `keyboards/shortcut/bridge75/` — Bridge75 硬件配置、自定义 RGB 驱动、键位（`default` 与内置 `via`）
- `keyboards/shortcut/wireless/` — CH582F 无线通信、电源管理、低功耗休眠、原生 RAW HID 传输
- `.github/workflows/em-build.yml` — Bridge75 固件 CI/Release 工作流
- `readme.md`、`README.zh-CN.md` — 本仓库 GitHub 首页说明文档（后续 `git merge upstream/master` 若与上游 `readme.md` 冲突，以本分支为准保留）
- `AGENTS.md` — 本规范文档

**核心区禁止直接修改**：
- 不得直接修改 QMK 核心目录（`quantum/`、`tmk_core/`、`platforms/`、`drivers/`、`builddefs/`、`lib/`、`.github/copilot-instructions.md` 等）。
- 需要定制核心行为时，优先通过 QMK 官方弱函数/回调与驱动接口实现（如 `bootmagic_scan`、`pre_process_record_kb`、`host_driver_t.send_raw_hid`、`WS2812_DRIVER = custom`）。

---

## 3. 上游冲突与 API 演进审查原则

每次合并 `upstream/master` 或修改代码时，按如下决策树审查冲突：

1. **是否涉及 Bridge75 / WB32FQ95 / CH582F 特定硬件怪癖？**
   - **是** → **以本分支实现为准**，保留硬件绕过逻辑，并验证其与新版 QMK / ChibiOS 接口兼容。
   - **否** → **采纳上游更新并在本分支清理/优化**（例如迁移到上游原生 API、删除历史 Hack、跟进上游子模块与 lint 规则）。
2. **子模块（`lib/chibios`、`lib/chibios-contrib`、`lib/pico-sdk`）**：
   - 默认跟随上游 `qmk/qmk_firmware` 的官方提交指针，不切换私有 ChibiOS fork。
   - 每次更新 `lib/chibios-contrib` 前，必须检查提交历史是否修改了 WB32 驱动（`wb32_dma`、`gpt`、`pal`、`spi`、`serial`），确保不破坏 `ws2812_custom.c` 与深睡逻辑。

---

## 4. 不可破坏的设备硬件怪癖清单（DO NOT BREAK）

在任何重构、清理或上游同步中，**严禁破坏**以下经过实机验证的硬件怪癖处理：

### 4.1 WB32FQ95 自定义 WS2812 驱动（`keyboards/shortcut/bridge75/ws2812_custom.c`）
- **GPIO+DMA 3-Phase 编码**：严禁退回 PWM+DMA（WB32 定时器在 ISR 切换块时会继续输出脏 CCR 波形）或 bitbang（会阻塞无线 UART）。
- **`WB32_DMAC_SRC_HIFS_SW` 软件握手绕过**：`dmaStreamSetMode()` 会将 M2P 源握手留为硬件模式（等待永不触发的 `TIM1_CH1`），缺少此行会立即死锁。
- **WB32 定时器 `SR` 寄存器是 `rw`（非 STM32 的 `rc_w0`）**：清标志必须写 `tim->SR = 0`，严禁写 `SR = ~FLAG`。
- **块大小 `504` 与双缓冲**：必须 ≤ 511（WB32 9-bit `BLOCK_TS` 硬件上限）且为 72 的倍数（LED 边界对齐）。
- **超时保护 `WS2812_TIMEOUT_MS = 5U`**：必须严格小于无线 ACK 超时 `MD_SNED_PKT_TIMEOUT`（10ms），防止 DMA 异常拖垮无线队列。
- **ISR 中禁止提前调用 `dmaStreamClearInterrupt()`**：`dmaServeInterrupt()` 会在回调返回后统一清除状态，提前清除会吞掉并发的 `ERR` 状态。

### 4.2 Bridge75 上电、深睡与无线交互（`keyboards/shortcut/bridge75/bridge75.c`）
- **`early_hardware_init_post()`**：必须尽早拉低 `LED_POWER_EN_PIN` 为 LED 供电，避免启动阶段 WS2812 供电不稳。
- **`USB_POWER_EN_PIN` 上电顺序**：必须先 `gpio_write_pin_*` 设置初始电平，再 `gpio_set_pin_output()`，防止 USB 上拉毛刺。
- **`bootmagic_scan()` 深睡快速唤醒**：利用 `PWR->GPREG0 == 0x5AA5`（软复位保留、断电清零）区分冷启动与深睡唤醒，冷启动按住 ESC 进 `wb32-dfu`，深睡唤醒跳过 bootmagic。
- **`wireless_send_nkro()` 覆写**：保留用于规避无线模式无协议标志导致的粘键/重复按键问题。
- **`MD_BT_NAME = "Bridge75 BT$"`**：CH582F 固件会自动将 `$` 替换为通道号（1/2/3），不得随意改动格式。

### 4.3 WB32 深度睡眠与唤醒（`keyboards/shortcut/wireless/lp_sleep.c`、`lpwr_wb32.c`）
- 保留 `PRE_LP()` / `POST_LP()` 机器码、STOP LP4 寄存器配置（`PWR->CR0` / `PWR->CFGR`）及 `WB32_WAKE_RESET_HACK`（深睡唤醒软复位规避时钟恢复异常）。
- `stop_mode_entry()` / `wb32_stop_mode()` 在 `__WFI()` 前清除 `NVIC->ISPR[i]` / `NVIC->ICPR[i]` 挂起位必须使用位左移 `(0x01UL << j)`（已修复原 Westberry SDK 的 `(0x01UL < j)` 笔误并经实机 5 分钟 STOP LP4 深睡 + EXTI 唤醒验证）。

### 4.4 USB 挂起与双模传输（`transport.c`、`retarget_suspend.c`、`wireless.c`、`md_raw.c`）
- 必须保留 `-DNO_USB_STARTUP_CHECK`，防止无线模式下开机卡死等待 USB 枚举。
- `transport.c` 通过 `pre_process_record_kb()`（而非已移除的 `process_action_kb`）触发 `usb_remote_host()`，并在 `USB_SUSPEND_WAKEUP_DELAY` 后调用 `update_matrix_state_after_wakeup()` 兼容 QMK `#23389` 唤醒防误触。
- 无线 RAW HID（VIA）通过 QMK 原生 `host_driver_t.send_raw_hid` 实现，**禁止**再使用硬编码行号的 `md_raw.h` 宏劫持。
- **CH582F `MD_SND_CMD_RAW`（`0x91`）无 UART ACK 怪癖（`module.c`）**：CH582F 不会对 `MD_SND_CMD_RAW` 返回 `61 0D 0A` ACK，`md_send_pkt()` 必须对 `MD_SND_CMD_RAW` 返回 `false` 以立即出队，且 `smsg_retry` 只能在 `smsg_state_replied`（成功出队）或达到上限时清零，禁止在 `smsg_state_busy` 超时分支清零，否则 2.4G VIA 第一帧就会无限 10ms 重发并卡死无线队列。

---

## 5. QMK 现代编码规范与 VIA 约束

- **GPIO API**：统一使用 `gpio_set_pin_*` / `gpio_write_pin_*` / `gpio_read_pin`，禁止使用已移除的旧宏（`setPin*`、`writePin*`、`readPin`）。
- **RGB Matrix 键码**：统一使用 `RM_*`（`RM_TOGG`、`RM_NEXT`、`RM_PREV`、`RM_HUEU`、`RM_HUED`、`RM_SATU`、`RM_SATD`、`RM_VALU`、`RM_VALD` 等），禁止使用已移除的 `RGB_*`。
- **内置 VIA 支持**：
  - `via` keymap 直接内置在 `keyboards/shortcut/bridge75/{ansi,ansi_norgb,iso}/keymaps/via/` 中，不依赖外部 `qmk_userspace_via` 仓库。
  - VIA 定义文件一并保存在 `keyboards/shortcut/bridge75/{ansi,iso}/keymaps/via/shortcut_bridge75_*_via.json`。
  - 修改 `default/keymap.c` 的基础层或功能键时，应同步评估并更新对应的 `via/keymap.c`。
- **JSON 与 Lint 规范**：
  - 子目录 `keyboard.json` 不得重复声明父目录 `info.json` 或 QMK 默认值（否则会触发 `#26025` lint error）。
  - 所有改动必须通过 `qmk lint -kb <variant> -km default --strict` 校验（注：QMK 上游 `INVALID_KM_NAMES` 限制了 `via` 名称仅用于拦截上游 PR，因此 lint 针对 `default`，编译则同时覆盖 `default` 与 `via`）。

---

## 6. 本地验证要求与三模交互式实机测试流程

### 6.1 编译与 Lint（提交前必做）

本机无全局 `qmk` / `arm-none-eabi-gcc` 时，使用 `podman` + 官方镜像 `ghcr.io/qmk/qmk_cli` 验证：

```bash
# 1. Strict Lint（覆盖 3 个变体的键盘配置与 default keymap）
for kb in shortcut/bridge75/ansi shortcut/bridge75/ansi_norgb shortcut/bridge75/iso; do
  podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
    bash -c "git config --global --add safe.directory '*' && qmk lint -kb $kb -km default --strict"
done

# 2. 全量编译（覆盖 3 个变体的 default 与 via）
for kb in shortcut/bridge75/ansi shortcut/bridge75/ansi_norgb shortcut/bridge75/iso; do
  for km in default via; do
    podman run --rm -v "$(pwd):/qmk_firmware:Z" -w /qmk_firmware ghcr.io/qmk/qmk_cli \
      bash -c "git config --global --add safe.directory '*' && qmk compile -kb $kb -km $km"
  done
done
```

### 6.2 交互式三模实机回归测试流程（USB / 蓝牙 BT1 / 2.4G）

实机回归测试清单与历史记录保存在 `keyboards/shortcut/bridge75/TESTING.md`。当用户通知「开始测试」时，AI 必须严格在**单次连续对话回合（不中断回合）**内按以下状态机交互流程执行——**先探测并测完当前状态 → 输出简要结果并调用交互提问工具（`ask_question`）提示用户切换下一个状态 → 用户确认后在同一回合内继续测下一个状态 → 直至测完全部 3 种状态再结束回合**，严禁靠结束文本回复来等用户手动再发下一条消息：

1. **阶段 0 — 自动探测当前状态**
   - 通过 `lsusb`、`/sys/class/hidraw/*`、`bluetoothctl info` 自动判断键盘当前处于哪种模式（**USB** `fffe:003e` / **蓝牙 BT1** `Bridge75 BT1` / **2.4G** `05ac:024f` / **DFU** `342d:dfa0`）。
   - 若处于 DFU 模式，先完成刷机与自动重启再开始测；否则直接从**当前已连接的模式**开始第一轮测试，避免多余切换。
2. **三模自动化必测用例（每项写测试必须「先备份 → 写入 → 读回校验 → 还原 → 再读回」无损闭环）**
   - **状态 A — USB 有线模式（`FN + ~`）**：
     - `T01–T04`：USB 身份描述符（`fffe:003e`）、`Remote Wakeup (0xa0)`、3 个 HID 接口含 RAW HID（`UP=0xFF60, U=0x61`）、`uaccess` 读写权限与 LED 节点绑定。
     - `T05–T10`：VIA v13 握手（`0x000D`）、Uptime 两次间隔 250ms 递增、`#25414` 矩阵窃听返回全 0、版本查询、4 层动态键位、FN 层 20 个关键键码（`RM_*` / 无线 / 切层 / `USBSLP` / `EE_CLR`）全量回读核对。
     - `T11–T15`：SPI Flash Wear-Leveling EEPROM 动态改键闭环；RGB Matrix Channel 3 协议读写与无损还原（注意先启用灯效再改 HSV，还原时先恢复 HSV 再关灯效）；Macro 缓冲区读写闭环；100 次高频 RAW HID + RGB DMA 并发压测（0 丢包、平均 RTT < 10ms）。
     - `T16`：审计 `ansi` & `iso` VIA JSON 与 `info.json`（12 项 `customKeycodes` 与 17 项 RGB 灯效编号）100% 一致。
   - **状态 B — 蓝牙无线模式（`FN + 1` / BT1）**：
     - `T17`：确认 USB（`fffe:003e`）已干净断开（`usb_power_disconnect()`）。
     - `T18`：若尚未配对 `Bridge75 BT1`，在当前回合内通过 `ask_question` 提示用户**长按 `FN + 1` 满 3 秒至白灯快闪**并确认，再由 AI 通过 `bluetoothctl` 自动扫描、配对、信任并连接（验证 `MD_BT_NAME = "Bridge75 BT$"`）；若已配对则直接校验 `Paired / Bonded / Trusted / Connected / WakeAllowed` 均为 `yes`。
     - `T19`：读取 BLE `Battery Service (0x180f)` 电量百分比，确认 `HID (0x1812)` 注册 `Bridge75 BT1 Keyboard / Mouse / System Multi Axis` 及对应 `hidraw`。
   - **状态 C — 2.4G 无线模式（`FN + 4`）**：
     - `T20`：确认 USB（`fffe:003e`）与蓝牙 BT1 已断开；定位 2.4G 接收器（`05ac:024f`）的 32B VIA RAW HID 节点（`UP=0xFF60, U=0x61, 0x95 0x20`）及 `uaccess` 权限。
     - `T21`：2.4G 无线 VIA v13 握手（`0x01` → `0x000D`）。
     - `T22`：2.4G 无线 Uptime 间隔 250ms 两次读取递增（验证非重发旧包）、4 层键位及关键键码（`RM_TOGG` / `BT_2_4G` / `USBSLP`）回读核对。
     - `T23`：2.4G 无线 SPI Flash EEPROM 动态改键无损闭环。
     - `T24`：2.4G 无线 50 次高频 VIA 并发压测（0 丢包、0 超时、校验响应命令字节匹配，确认无 `MD_SND_CMD_RAW` 重发死锁）。
3. **单回合推进、异常处理与收尾**
   - **用 `ask_question` 逐态推进（不中断回合）**：每测完一个状态，立即向用户输出本状态简要结果，并**直接调用 `ask_question` 工具**提示用户切换到下一个未测状态（提供如「已按 `FN + 4` 切到 2.4G，继续测试」/「暂停并结束本轮测试」选项）；用户点选后在同一回合内立刻继续探测并测试下一状态，直至 USB / 蓝牙 BT1 / 2.4G 全部测完。
   - **失败即停**：任一状态出现 `FAIL` 立即中止推进、分析定位根因并汇报，待修复并重刷后再重新执行三模测试。
   - **文档落盘**：全部 3 种状态在单回合内通过后，统一更新 `keyboards/shortcut/bridge75/TESTING.md` 的测试基线与实测结果表，然后结束回合并提示用户对照表二完成剩余物理手动项（M01–M10）。

---

## 7. 待实机验证的 TODO List（严禁未经实机验证删除）

- [x] **`[Verified 2026-12-03]` WB32 睡眠前清除 NVIC 挂起中断的位运算笔误**
  - **位置**：
    - `keyboards/shortcut/wireless/lp_sleep.c`（`stop_mode_entry()` 内 `if (NVIC->ISPR[i] & (0x01UL << j))` / `NVIC->ICPR[i] = (0x01UL << j);`）
    - `keyboards/shortcut/wireless/lpwr_wb32.c`（`wb32_stop_mode()` 内同款循环）
  - **说明**：原 Westberry SDK 将左移 `<<` 误写为小于号 `<`，导致实际只在 `j >= 2` 时反复操作 bit 0（`WWDG`/`UART3`），从未清除 `EXTI9_5`、`EXTI15_10`、`TIM2`/`TIM3`/`UART1` 等挂起中断位。
  - **实机验证结果**：已修复为 `(0x01UL << j)` 并刷入 Bridge75 ANSI 实机验证——2.4G 电池模式下 5 分钟超时准时进入 STOP LP4（睡前 `uptime=395836ms`，连续 3 次 15s 间隔探测均保持深睡、无误唤醒/重启，且 `LPWR_UART_WAKEUP_DISABLE` 下 UART 收包不误唤醒），按任意键 EXTI 秒唤醒并软复位回连（唤醒后 `uptime=17506ms`，2.4G VIA 50/50 压测全过）。
