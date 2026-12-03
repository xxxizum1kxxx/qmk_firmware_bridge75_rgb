# Bridge75 固件实机测试清单与回归记录

本文档用于记录 Shortcut Bridge75 固件每次同步上游 QMK 或修改驱动/无线代码后的实机回归测试结果，后续更新可直接复用本清单。

## 当前测试基线

- **测试日期**：2026-12-03
- **分支 / 提交**：`wireless-3.0`（上游 QMK `master` `261e936c14` + ChibiOS 21.11.5 + VIA v13）
- **固件目标**：`shortcut/bridge75/ansi:via`（`shortcut_bridge75_ansi_via.bin`，49,328 Bytes）
- **实机硬件**：Shortcut Bridge75 ANSI（WB32FQ95 + CH582F，USB `fffe:003e`，2.4G 接收器 `05ac:024f`）

---

## 附：Bridge75 FN 组合键速查表

| 组合键 | 键码 | 实际功能 |
| :--- | :--- | :--- |
| **`FN + Z`** | `RM_TOGG` | 开关 RGB 背光（开/关切换） |
| **`FN + X`** / **`FN + C`** | `RM_NEXT` / `RM_PREV` | 下一个 / 上一个灯效模式（共 17 种动画循环） |
| **`FN + V`** / **`FN + B`** | `RM_HUEU` / `RM_HUED` | 增加 / 减少色相（Hue，纯色/呼吸灯效下最直观） |
| **`FN + N`** / **`FN + M`** | `RM_SATU` / `RM_SATD` | 增加 / 减少饱和度（Saturation，纯白 ↔ 鲜艳） |
| **`FN + ,`** / **`FN + .`** | `RM_VALU` / `RM_VALD` | 调亮 / 调暗背光亮度（Value） |
| **`FN + ~`** | `BT_USB` | 切换到有线 USB 模式 |
| **`FN + 1` / `2` / `3`** | `BT_HOST1~3` | 短按切换蓝牙通道 1/2/3；切到通道后**长按 3 秒**进入配对模式（白灯快闪） |
| **`FN + 4`** | `BT_2_4G` | 短按切换 2.4G 无线模式；长按 3 秒进入 2.4G 对码 |
| **`FN + \`** | `USBSLP` | 切换禁止休眠开关（开启后插线不自动熄灯，也不进入无线深睡） |
| **`FN + Win`** | `PDF(MAC_B)` / `PDF(WIN_B)` | WIN ↔ MAC 模式切换（按住 FN 时背光提示：WIN=橘色、MAC=蓝色） |
| **`FN + ESC`** | `EE_CLR` | 清空 EEPROM 恢复出厂设置（按住仅触发一次，不会循环重置） |

---

## 一、自动化实机测试清单（USB / HID / VIA v13）

| 编号 | 测试步骤 | 预期结果 | 实际结果 |
| :---: | :--- | :--- | :--- |
| **T01** | 读取 USB 设备身份描述符（`lsusb -v -d fffe:003e`） | VID=`0xFFFE`, PID=`0x003E`, `bcdDevice=0.01`, `Shortcut / Bridge75 ANSI` | **PASS**：`VID=0xFFFE PID=0x003E bcdDevice=0.01 Shortcut / Bridge75 ANSI` |
| **T02** | 检查 USB 配置描述符 `bmAttributes` | 包含 `Remote Wakeup`（`0xa0`），支持休眠唤醒 | **PASS**：`bmAttributes=0xa0 (Bus Powered + Remote Wakeup)` |
| **T03** | 解析 `/dev/hidraw0~2` 报告描述符 | 具备 Boot 键盘、RAW HID（`UP=0xFF60, U=0x61`）和 Shared 复合接口共 3 个接口 | **PASS**：`hidraw0(UP=0x0001,U=0x06,68B)`；`hidraw1(UP=0xFF60,U=0x61,34B)`；`hidraw2(UP=0x0001,U=0x02,184B)` |
| **T04** | 检查 RAW HID 权限与系统 LED 绑定 | `/dev/hidraw1` 无 sudo 可读写；`/sys/class/leds/*capslock*` 已绑定 | **PASS**：`raw=/dev/hidraw1 rw=True`，已绑定 10 个 LED 节点（含 `capslock`） |
| **T05** | 发送 VIA `0x01` 协议版本握手（验证原生 `host_driver_t.send_raw_hid`） | 返回 `0x000D`（VIA v13），低延迟响应 | **PASS**：`protocol=0x000D (v13)`，`rtt=1.83ms` |
| **T06** | 间隔 250ms 两次读取 VIA `id_uptime`（`0x02 0x01`） | 两次毫秒数单调递增约 250ms，主循环无卡死 | **PASS**：`1252654ms -> 1252906ms`（`delta=252ms`） |
| **T07** | 读取 VIA `id_switch_matrix_state`（`0x02 0x03`） | QMK `#25414` 安全缓解生效，返回全 0 | **PASS**：`payload=all-zero` |
| **T08** | 查询固件版本与键码版本（`0x02 0x04` / `0x02 0x06`） | 正常响应无 `0xFF` 未处理错误 | **PASS**：`firmware_version=0x00000000`, `keycodes_version=0x0000` |
| **T09** | 查询动态键位层数（`0x11`） | 返回 `4` 层（WIN/MAC 各含基础层与 FN 层） | **PASS**：`layer_count=4` |
| **T10** | 逐键回读 Layer 1/3 的全部 20 个关键功能键（新版 `RM_*`、无线、切层、`EE_CLR`、`USBSLP`） | 20 个键码与源码 `via/keymap.c` 100% 一致，0 错配 | **PASS**：`checked 20 keys, mismatches=0`（`RM_TOGG=0x7842` ~ `RM_VALD=0x784A`、`BT_HOST1=0x7E00` ~ `BT_USB=0x7E04`、`USBSLP=0x7E0A` 全匹配） |
| **T11** | SPI Flash Wear-Leveling EEPROM 动态改键闭环（`0x05` 改 L1`[3,1]` → 读回 → 还原） | 写入 `0x0073` 读回匹配，还原 `0x0001` 读回匹配 | **PASS**：`orig=0x0001 -> wrote=0x0073 -> restored=0x0001` |
| **T12** | 通过 VIA Channel 3 读取当前 RGB Matrix 参数 | 返回有效亮度/灯效/速度/颜色 | **PASS**：`brightness=255, effect=0(闲置超时自动熄灯态), speed=127, color=(H=85, S=200)` |
| **T13** | 通过 VIA Channel 3 依次修改 RGB 亮度/灯效/速度/颜色并读回校验，最后无损还原 | 每次修改读回与写入一致，最后完整恢复原状态且无掉线 | **PASS**：`val(255->119->255)`, `eff(0->1->0)`, `spd(127->100->127)`, `HS((85,200)->(170,220)->(85,200))` |
| **T14** | Macro 宏缓冲区查询与前 16 字节写入/读回/还原闭环（`0x0C`~`0x0F`） | 槽位与容量 > 0，写入读回逐字节匹配并完整还原 | **PASS**：`count=16, buf_size=3335B, write_match=True, restored=True` |
| **T15** | 连续高频发送 100 次 VIA RAW HID 请求（并发压力测试） | 成功率 100/100，平均 RTT < 10ms，验证 `ws2812_custom.c` DMA 不阻塞 USB | **PASS**：`ok=100/100`，RTT `min=1.85ms / avg=1.98ms / max=2.07ms` |
| **T16** | 审计 VIA JSON 与固件 `info.json` / 灯效枚举一致性 | 12 项 `customKeycodes` 与 17 项启用灯效编号 100% 对齐 | **PASS**：`e7416dadb9` 修复后复测 12 项 `customKeycodes` 与 17 项灯效编号 100% 对齐 |
| **T17** | 切换 `FN + 1`（BT1）后检查 USB 断开（`usb_power_disconnect()`） | USB 设备 `fffe:003e` 干净断开，无残留报错 | **PASS**：`lsusb` 中 `fffe:003e` 立即消失，无残留异常 |
| **T18** | 长按 `FN + 1` 3 秒后通过 `bluetoothctl` 扫描、配对、信任并连接（验证 `MD_BT_NAME = "Bridge75 BT$"` 怪癖） | 搜到名称为 `Bridge75 BT1` 的 BLE 设备，配对绑定连接成功且 `WakeAllowed: yes` | **PASS**：扫描并配对连接 `DC:56:10:C4:09:73 (Bridge75 BT1)`：`Paired/Bonded/Trusted/Connected/WakeAllowed` 全 `yes` |
| **T19** | 检查蓝牙 GATT 服务、电池电量上报与 Linux HID 输入设备注册 | 暴露 `HID (0x1812)` 与 `Battery Service (0x180f)`，电量可读且内核注册蓝牙键盘/鼠标输入节点 | **PASS**：`Battery Percentage: 94% (0x5e)`；注册 `Bridge75 BT1 Keyboard (input51)` / `Mouse (input52)` / `System Multi Axis (input53)` 与 `/dev/hidraw0` |
| **T20** | 检查 2.4G 接收器（`05ac:024f`）HID 接口与权限 | 识别出 `Usage Page 0xFF60 / Usage 0x61 / 32B` 无线 VIA RAW HID 节点且具备 `uaccess` 读写权限 | **PASS**：已识别 `/dev/hidraw6`（`UP=0xFF60, U=0x61, 32B, crw-rw----+`），待切 `FN + 4` 后可直接跑 2.4G 无线 VIA 读写压测 |

---

## 二、手动实机测试清单（物理 / 无线 / 休眠）

| 编号 | 手动操作步骤 | 预期结果 | 实际结果 |
| :---: | :--- | :--- | :--- |
| **M01** | 按 `FN + X` 切到纯色模式（`SOLID_COLOR`），依次按 `FN + V/B`（色相）、`FN + N/M`（饱和度）、`FN + ,/.`（亮度）、`FN + Z`（开关灯）并肉眼观察全盘 82 颗灯珠 | 颜色/饱和度/亮度/开关均与速查表一一对应；全盘灯光均匀流畅，无全白、无闪烁、无个别灯珠错色 | |
| **M02** | 按 `CapsLock` 看白灯；按住 `FN` 看功能层提示灯及 `ESC` 键灯色；按 `FN + Win` 切 MAC 再按住 `FN` 观察，最后切回 WIN | `CapsLock` 开启时亮纯白灯；按住 `FN` 时 WIN 层已映射键亮橘色、MAC 层亮蓝色；`ESC` 键充电时亮白灯，未充电时按电量亮绿/蓝/黄/红 | |
| **M03** | 用 Chrome 打开 `https://usevia.app` → Settings 开 `Show Design tab` → 加载 `ansi/keymaps/via/shortcut_bridge75_ansi_via.json`，检查 `FN` 层自定义键是否准确显示 `USB / BT 1~3 / 2.4G / USBSLP`，随便改一个键后**拔线重插** | VIA 界面所有自定义键名称与 17 种灯效名称均正确对齐；拔插 USB 后改过的键位依然保留（验证跨断电 SPI Flash 持久化） | |
| **M04** | 切到 **2.4G 模式（`FN + 4`）**，通知运行 2.4G 无线 VIA 脚本（`/dev/hidraw6`）或在 VIA 中测试改键（验证原生 `wireless_send_raw_hid`） | 2.4G 无线模式下 VIA 能正常连接、读取键位并修改生效，无卡死/超时 | |
| **M05** | 蓝牙 BT1 已完成自动化配对与电量检测（见 T17–T19）；请实测蓝牙模式下正常打字、切换回 USB/2.4G 再切回 `FN + 1` 回连（可选再测 `FN + 2/3`） | 蓝牙打字无延迟/断连，切换模式后再按 `FN + 1` 能自动快速回连，1 键白灯由慢闪变常亮 | |
| **M06** | 在蓝牙或 2.4G 模式下：用 VIA 录一段 **20+ 字符长宏** 连续触发 3 次；同时按下 7 个以上字母键测试无线 NKRO | 长宏完整输出无丢字（验证 `wireless-3.0` 修复）；7+ 键同时按/松开无粘键、无重复连发 | |
| **M07** | 插回 USB 线（确保 `USBSLP` 关闭），不碰键盘静置约 **2.6 分钟**；亮灯后按一次 `FN + \` 再静置 3 分钟（最后可再按一次恢复默认） | 默认静置约 2.6 分钟 RGB 自动熄灭，按任意键立刻亮灯；开启 `USBSLP` 后超过 3 分钟不熄灯 | |
| **M08** | USB 模式下让电脑进入睡眠（Suspend），待睡眠稳定后按键盘任意字母键（如 `A`）唤醒主机 | 主机正常被唤醒，且唤醒时按的那一下 `A` **不会**在锁屏密码框里打出幽灵字符（验证 `pre_process_record_kb` + QMK `#23389`） | |
| **M09** | 拔掉 USB 线，无线模式（确保 `USBSLP` 关闭）静置 **5 分钟以上**进入深睡，再按任意键唤醒 | 5 分钟后灯光全灭进入低功耗深睡；按任意键能快速重启回连恢复输入，不卡死、不误进 DFU（同时观察 `lp_sleep.c` 保留 TODO 是否影响深睡/唤醒） | |
| **M10** | 拔线并关电源开关 2 秒（完全断电）→ 按住 `ESC` 插入 USB 线 → 确认能进 DFU（`342d:dfa0`）后拔插恢复正常 | 能可靠再次进入 `342d:dfa0` WB32 DFU 模式（确认冷启动 `bootmagic_scan` 救砖通道正常） | |

---

## 三、Linux udev 权限规则参考（DFU + USB VIA + 2.4G VIA）

```bash
printf '%s\n' \
  'SUBSYSTEMS=="usb", ATTRS{idVendor}=="342d", ATTRS{idProduct}=="dfa0", TAG+="uaccess"' \
  'SUBSYSTEMS=="usb", ATTRS{idVendor}=="fffe", ATTRS{idProduct}=="003e", TAG+="uaccess"' \
  'KERNEL=="hidraw*", ATTRS{idVendor}=="fffe", ATTRS{idProduct}=="003e", TAG+="uaccess"' \
  'SUBSYSTEMS=="usb", ATTRS{idVendor}=="05ac", ATTRS{idProduct}=="024f", TAG+="uaccess"' \
  'KERNEL=="hidraw*", ATTRS{idVendor}=="05ac", ATTRS{idProduct}=="024f", TAG+="uaccess"' \
  | sudo tee /etc/udev/rules.d/50-bridge75.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
```
