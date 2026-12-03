# AGENTS.md — Bridge75 QMK 固件仓库开发规范与约束

本文件用于指导 AI 编码助手与开发者维护本仓库（`qmk_firmware_bridge75_rgb`）。所有改动、合并上游与 PR 审查均必须遵循以下约束。

---

## 1. 仓库定位与分支策略

- **目标硬件**：仅维护 **Shortcut Bridge75**（MCU: Westberry WB32FQ95 LQFP64 + 无线芯片: WCH CH582F），包含 3 个变体：
  - `shortcut/bridge75/ansi`
  - `shortcut/bridge75/ansi_norgb`
  - `shortcut/bridge75/iso`
- **唯一主分支**：`wireless-3.0`（同时为 GitHub 默认分支）。
- **上游同步远程**：`upstream` → `https://github.com/qmk/qmk_firmware.git`（`master` 分支）。
- **同步策略**：
  - 始终使用 **`git merge upstream/master`** 同步上游 QMK 改进，**禁止**对 `wireless-3.0` 执行 `rebase` 或 force-push。
  - **禁止重新引入**已清理的非 Bridge75 自定义键盘目录（如原 fork 中的 `keyboards/neo/*_trimode`、`keyboards/neo/wireless`、`keyboards/qwertykeys/qk65v2classic`）。

---

## 2. 目录边界与核心隔离规则

为了保证后续可以低成本持续同步 QMK 上游，所有自定义改动必须严格限制在以下范围：

- `keyboards/shortcut/bridge75/` — Bridge75 硬件配置、自定义 RGB 驱动、键位（`default` 与内置 `via`）
- `keyboards/shortcut/wireless/` — CH582F 无线通信、电源管理、低功耗休眠、原生 RAW HID 传输
- `.github/workflows/em-build.yml` — Bridge75 固件 CI/Release 工作流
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

### 4.4 USB 挂起与双模传输（`transport.c`、`retarget_suspend.c`、`wireless.c`、`md_raw.c`）
- 必须保留 `-DNO_USB_STARTUP_CHECK`，防止无线模式下开机卡死等待 USB 枚举。
- `transport.c` 通过 `pre_process_record_kb()`（而非已移除的 `process_action_kb`）触发 `usb_remote_host()`，并在 `USB_SUSPEND_WAKEUP_DELAY` 后调用 `update_matrix_state_after_wakeup()` 兼容 QMK `#23389` 唤醒防误触。
- 无线 RAW HID（VIA）通过 QMK 原生 `host_driver_t.send_raw_hid` 实现，**禁止**再使用硬编码行号的 `md_raw.h` 宏劫持。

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

## 6. 本地验证要求（提交前必做）

实机回归测试清单与历史记录保存在 `keyboards/shortcut/bridge75/TESTING.md`，每次重大上游同步或驱动改动后应按该清单复测并更新记录。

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

---

## 7. 待实机验证的 TODO List（严禁未经实机验证删除）

- [ ] **`[TODO][Hardware Verify]` WB32 睡眠前清除 NVIC 挂起中断的位运算疑似笔误**
  - **位置**：
    - `keyboards/shortcut/wireless/lp_sleep.c`（`stop_mode_entry()` 内 `if (NVIC->ISPR[i] & (0x01UL < j))` / `NVIC->ICPR[i] = (0x01UL < j);`）
    - `keyboards/shortcut/wireless/lpwr_wb32.c`（`wb32_stop_mode()` 内同款循环）
  - **说明**：源自 Westberry SDK 原始代码，疑似将左移 `<<` 误写为小于号 `<`，导致实际只在 `j >= 2` 时反复操作 bit 0。
  - **当前处理**：保留原样不改动，待后续具备 Bridge75 实机测试条件时，验证修改为 `(0x01UL << j)` 后深度睡眠功耗与按键/UART 唤醒是否完全正常，确认无误后再修复并关闭本项。
