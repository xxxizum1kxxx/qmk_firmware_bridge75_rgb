# Bridge75 固件实机测试清单与回归记录

本文档用于记录 Shortcut Bridge75 固件每次同步上游 QMK 或修改驱动/无线代码后的实机回归测试结果，后续更新可直接复用本清单。

## 当前测试基线

- **测试日期**：2026-12-04
- **分支 / 提交**：`fix/rgb-off-indicators`（基于 `wireless-3.0` `8e0be4b33f`，含关灯态按需 HUD 提示灯驱动 `bridge75_off_indicators_task()`、五通道统一连接状态提示、1.5s 连接确认常亮及柔和蓝/绿配对高频快闪 `BLINK_FAST_MS = 128`）
- **固件目标**：`shortcut/bridge75/ansi:via`（`shortcut_bridge75_ansi_via.bin`，51,506 Bytes）
- **实机硬件**：Shortcut Bridge75 ANSI（WB32FQ95 + CH582F，USB `fffe:003e`，2.4G 接收器 `05ac:024f`，蓝牙 `Bridge75 BT1`）
- **测试范围**：三模全量自动化回归（USB `T01–T16` + 蓝牙 `T17–T19` + 2.4G `T20–T24`，**24 / 24 全部 PASS**）

---

## 附：Bridge75 FN 组合键速查表

| 组合键 | 键码 | 实际功能 |
| :--- | :--- | :--- |
| **`FN + Z`** | `RM_TOGG` | 开关 RGB 背光（开/关切换） |
| **`FN + X`** / **`FN + C`** | `RM_NEXT` / `RM_PREV` | 下一个 / 上一个灯效模式（共 17 种动画循环） |
| **`FN + V`** / **`FN + B`** | `RM_HUEU` / `RM_HUED` | 增加 / 减少色相（Hue，纯色/呼吸灯效下最直观） |
| **`FN + N`** / **`FN + M`** | `RM_SATU` / `RM_SATD` | 增加 / 减少饱和度（Saturation，纯白 ↔ 鲜艳） |
| **`FN + ,`** / **`FN + .`** | `RM_VALU` / `RM_VALD` | 调亮 / 调暗背光亮度（Value） |
| **`FN + ~`** | `BT_USB` | 切换到有线 USB 模式（枚举成功 `` ` `` 键白灯常亮 1.5s，未插线则白灯慢闪，按住 `FN` 时显示当前连接/等待状态） |
| **`FN + 1` / `2` / `3`** | `BT_HOST1~3` | 短按切换蓝牙通道 1/2/3（连上白灯常亮 1.5s，回连白灯慢闪）；切到通道后**长按 3 秒**进入配对模式（柔和蓝快闪 ~3.9Hz） |
| **`FN + 4`** | `BT_2_4G` | 短按切换 2.4G 无线模式（连上白灯常亮 1.5s，回连白灯慢闪）；长按 3 秒进入 2.4G 对码（柔和绿快闪 ~3.9Hz） |
| **`FN + \`** | `USBSLP` | 切换禁止休眠开关（开启后插线不自动熄灯，也不进入无线深睡） |
| **`FN + Win`** | `PDF(MAC_B)` / `PDF(WIN_B)` | WIN ↔ MAC 模式切换（按住 FN 时背光提示：WIN=橘色、MAC=蓝色） |
| **`FN + ESC`** | `EE_CLR` | 清空 EEPROM 恢复出厂设置（按住仅触发一次，不会循环重置） |

---

## 一、自动化实机测试清单（三模全覆盖：USB / 蓝牙 BT1 / 2.4G，24 / 24 PASS）

| 编号 | 测试步骤 | 预期结果 | 实际结果 |
| :---: | :--- | :--- | :--- |
| **T01** | 读取 USB 设备身份描述符（`lsusb -v -d fffe:003e`） | VID=`0xFFFE`, PID=`0x003E`, `bcdDevice=0.01`, `Shortcut / Bridge75 ANSI` | **PASS**：`VID=0xFFFE PID=0x003E bcdDevice=0.01 Shortcut / Bridge75 ANSI` |
| **T02** | 检查 USB 配置描述符 `bmAttributes` | 包含 `Remote Wakeup`（`0xa0`），支持休眠唤醒 | **PASS**：`bmAttributes=0xa0 (Bus Powered + Remote Wakeup)` |
| **T03** | 解析 `/dev/hidraw0~2` 报告描述符 | 具备 Boot 键盘、RAW HID（`UP=0xFF60, U=0x61`）和 Shared 复合接口共 3 个接口 | **PASS**：`hidraw0(UP=0x0001,U=0x06,68B)`；`hidraw1(UP=0xFF60,U=0x61,34B)`；`hidraw2(UP=0x0001,U=0x02,184B)` |
| **T04** | 检查 RAW HID 权限与系统 LED 绑定 | `/dev/hidraw1` 无 sudo 可读写；`/sys/class/leds/*capslock*` 已绑定 | **PASS**：`raw=/dev/hidraw1 rw=True`，已绑定 4 个 `capslock` LED 节点 |
| **T05** | 发送 VIA `0x01` 协议版本握手（验证原生 `host_driver_t.send_raw_hid`） | 返回 `0x000D`（VIA v13），低延迟响应 | **PASS**：`protocol=0x000D (v13)`，`rtt=3.32ms` |
| **T06** | 间隔 250ms 两次读取 VIA `id_uptime`（`0x02 0x01`） | 两次毫秒数单调递增约 250ms，主循环无卡死 | **PASS**：`10821ms -> 11073ms`（`delta=252ms`） |
| **T07** | 读取 VIA `id_switch_matrix_state`（`0x02 0x03`） | QMK `#25414` 安全缓解生效，返回全 0 | **PASS**：`payload=all-zero` |
| **T08** | 查询固件版本与键码版本（`0x02 0x04` / `0x02 0x06`） | 正常响应无 `0xFF` 未处理错误 | **PASS**：`firmware_version=0x00000000`, `keycodes_version=0x0000` |
| **T09** | 查询动态键位层数（`0x11`） | 返回 `4` 层（WIN/MAC 各含基础层与 FN 层） | **PASS**：`layer_count=4` |
| **T10** | 逐键回读 Layer 1/3 的全部 20 个关键功能键（新版 `RM_*`、无线、切层、`EE_CLR`、`USBSLP`） | 20 个键码与源码 `via/keymap.c` 100% 一致，0 错配 | **PASS**：`checked 20 keys, mismatches=0`（`RM_TOGG=0x7842` ~ `RM_VALD=0x784A`、`BT_HOST1=0x7E00` ~ `BT_USB=0x7E04`、`USBSLP=0x7E0A`、`EE_CLR=0x7C03`、`PDF=0x52E2/0x52E0` 全匹配） |
| **T11** | SPI Flash Wear-Leveling EEPROM 动态改键闭环（`0x05` 改 L1`[3,1]` → 读回 → 还原） | 写入 `0x0073` 读回匹配，还原 `0x0001` 读回匹配 | **PASS**：`orig=0x0001 -> wrote=0x0073 -> restored=0x0001` |
| **T12** | 通过 VIA Channel 3 读取当前 RGB Matrix 参数 | 返回有效亮度/灯效/速度/颜色 | **PASS**：`brightness=191, effect=4, speed=127, color=(H=0, S=255)` |
| **T13** | 通过 VIA Channel 3 依次修改 RGB 亮度/灯效/速度/颜色并读回校验，最后无损还原 | 每次修改读回与写入一致，最后完整恢复原状态且无掉线 | **PASS**：`val(191->118->189)`, `eff(4->1->0->4)`, `spd(127->100->127)`, `HS((0,255)->(85,200)->(0,255))` |
| **T14** | Macro 宏缓冲区查询与前 16 字节写入/读回/还原闭环（`0x0C`~`0x0F`） | 槽位与容量 > 0，写入读回逐字节匹配并完整还原 | **PASS**：`count=16, buf_size=3335B, write_match=True, restored=True` |
| **T15** | 连续高频发送 100 次 VIA RAW HID 请求（并发压力测试） | 成功率 100/100，平均 RTT < 10ms，验证 `ws2812_custom.c` DMA 不阻塞 USB | **PASS**：`ok=100/100`，RTT `min=1.94ms / avg=2.17ms / max=4.99ms` |
| **T16** | 审计 VIA JSON 与固件 `info.json` / 灯效枚举一致性 | 12 项 `customKeycodes` 与 17 项启用灯效编号 100% 对齐 | **PASS**：12 项 `customKeycodes`（ANSI/ISO 一致）与 17 项灯效编号 100% 对齐 |
| **T17** | 切换 `FN + 1`（BT1）后检查 USB 断开（`usb_power_disconnect()`） | USB 设备 `fffe:003e` 干净断开，无残留报错 | **PASS**：`lsusb` 中 `fffe:003e` 立即消失，`usb_disconnected=True` |
| **T18** | 长按 `FN + 1` 3 秒后通过 `bluetoothctl` 扫描、配对、信任并连接（验证 `MD_BT_NAME = "Bridge75 BT$"` 怪癖） | 搜到名称为 `Bridge75 BT1` 的 BLE 设备，配对绑定连接成功且 `WakeAllowed: yes` | **PASS**：`DC:56:13:C4:09:73 (Bridge75 BT1)`：`Paired/Bonded/Trusted/Connected/WakeAllowed` 全 `True` |
| **T19** | 检查蓝牙 GATT 服务、电池电量上报与 Linux HID 输入设备注册 | 暴露 `HID (0x1812)` 与 `Battery Service (0x180f)`，电量可读且内核注册蓝牙键盘/鼠标输入节点 | **PASS**：`Battery Percentage: 100% (0x64)`；注册 `Bridge75 BT1` 输入节点与 `/dev/hidraw0` |
| **T20** | 切换 `FN + 4`（2.4G）后检查 USB & BT1 断开并定位 2.4G RAW HID 接口 | USB 与 BT1 干净断开；定位 `05ac:024f` 32B VIA RAW HID 节点且具备读写权限 | **PASS**：`usb_disconnected=True, bt1_disconnected=True, dev=/dev/hidraw6, rw=True` |
| **T21** | 2.4G 无线 VIA v13 协议握手（`0x01`，验证原生 `wireless_send_raw_hid` + `MD_SND_CMD_RAW` 无 ACK 修复） | 返回 `cmd=0x01, protocol=0x000D`（VIA v13），无超时 | **PASS**：`cmd=0x01, protocol=0x000D (v13), rtt=13.11ms` |
| **T22** | 2.4G 无线间隔 250ms 读取 Uptime、层数与关键键码（`RM_TOGG`/`BT_2_4G`/`USBSLP`） | Uptime 正常递增（非重发旧包），层数=4，键码 0 错配 | **PASS**：`uptime=257654->257917ms (delta=263ms), layers=4, key_mismatches=0` |
| **T23** | 2.4G 无线 SPI Flash Wear-Leveling EEPROM 动态改键无损闭环（L1`[3,1]`） | 写 `0x0073` 读回一致，还原 `0x0001` 读回一致 | **PASS**：`orig=0x0001 -> wrote=0x0073 -> restored=0x0001` |
| **T24** | 2.4G 无线 50 次 `0x01`/`0x11` 交替指令高频压测 | `50/50` 零丢包零超时，每帧命令字节与载荷匹配，无重发死锁 | **PASS**：`ok=50/50, rtt min=10.92ms avg=12.45ms max=13.04ms` |

---

## 二、手动实机测试清单（物理 / 无线 / 休眠）

| 编号 | 手动操作步骤 | 预期结果 | 实际结果 |
| :---: | :--- | :--- | :--- |
| **M01** | 按 `FN + X` 切到纯色模式（`SOLID_COLOR`），依次按 `FN + V/B`（色相）、`FN + N/M`（饱和度）、`FN + ,/.`（亮度）、`FN + Z`（开关灯）并肉眼观察全盘 82 颗灯珠 | 颜色/饱和度/亮度/开关均与速查表一一对应；全盘灯光均匀流畅，无全白、无闪烁、无个别灯珠错色 | |
| **M02** | 开灯及关灯态（`FN + Z` 及 VIA 设 Effect=`0`）下分别验证指示灯：按 `CapsLock` 看白灯；在有线/2.4G/BT1~3 下切换通道并观察 1.5s 白灯确认与按住 `FN` 时的通道白灯/`ESC` 电量色；按 `FN + Win` 切 MAC 再按住 `FN` 观察，最后切回 WIN；测试未连接通道或拔线后有线全局白色慢闪、长按 `FN + 1~3` 蓝牙配对柔和蓝高频快闪、长按 `FN + 4` 2.4G 对码柔和绿高频快闪；关灯态松手确认全灭、开着 `CapsLock` 静置 60s 确认超时熄灭 | 无论背光开启或关闭，`CapsLock` 开启时亮纯白灯；按住 `FN` 时 WIN 层已映射键亮橘色、MAC 层亮蓝色；`ESC` 键充电时亮白灯，未充电时按电量亮绿/蓝/黄/红；有线/2.4G/BT1~3 切入或连接成功时对应键全局白灯常亮约 1.5s 并随后恢复/熄灭，日常按住 `FN` 时已连接通道亮白色，未连接则无论是否按住 `FN` 均保持白色慢闪（800ms）；蓝牙配对柔和蓝快闪（128ms / ~3.9Hz），2.4G 对码柔和绿快闪（128ms）；关灯态松手立即全灭、静置 60s 自动熄灭 | |
| **M03** | 用 Chrome 打开 `https://usevia.app` → Settings 开 `Show Design tab` → 加载 `ansi/keymaps/via/shortcut_bridge75_ansi_via.json`，检查 `FN` 层自定义键是否准确显示 `USB / BT 1~3 / 2.4G / USBSLP`，随便改一个键后**拔线重插** | VIA 界面所有自定义键名称与 17 种灯效名称均正确对齐；拔插 USB 后改过的键位依然保留（验证跨断电 SPI Flash 持久化） | |
| **M04** | 2.4G 无线 VIA 底层读写与 50 次并发压测已自动化全过（见 T20–T24）；可选在 Chrome `usevia.app` 中于 2.4G 模式下连接确认网页 UI 显示正常 | Chrome VIA 网页端在 2.4G 模式下可识别键盘、显示层与改键 | |
| **M05** | 蓝牙 BT1 已完成自动化配对与电量检测（见 T17–T19）；请实测蓝牙模式下正常打字、切换回 USB/2.4G 再切回 `FN + 1` 回连（可选再测 `FN + 2/3`） | 蓝牙打字无延迟/断连，切换模式后再按 `FN + 1` 能自动快速回连，`1` 键由白灯慢闪变为白灯常亮 1.5s 后恢复正常；长按进入配对呈柔和蓝高频快闪 | |
| **M06** | 在蓝牙或 2.4G 模式下：用 VIA 录一段 **20+ 字符长宏** 连续触发 3 次；同时按下 7 个以上字母键测试无线 NKRO | 长宏完整输出无丢字（验证 `wireless-3.0` 修复）；7+ 键同时按/松开无粘键、无重复连发 | |
| **M07** | 插回 USB 线（确保 `USBSLP` 关闭），不碰键盘静置约 **2.6 分钟**；亮灯后按一次 `FN + \` 再静置 3 分钟（最后可再按一次恢复默认） | 默认静置约 2.6 分钟 RGB 自动熄灭，按任意键立刻亮灯；开启 `USBSLP` 后超过 3 分钟不熄灯 | |
| **M08** | USB 模式下让电脑进入睡眠（Suspend），待睡眠稳定后按键盘任意字母键（如 `A`）唤醒主机 | 主机正常被唤醒，且唤醒时按的那一下 `A` **不会**在锁屏密码框里打出幽灵字符（验证 `pre_process_record_kb` + QMK `#23389`） | |
| **M09** | 拔掉 USB 线，无线模式（确保 `USBSLP` 关闭）静置 **5 分钟以上**进入深睡，再按任意键唤醒 | 5 分钟后灯光全灭进入低功耗深睡；按任意键能快速重启回连恢复输入，不卡死、不误进 DFU | **PASS**：修复 `lp_sleep.c`/`lpwr_wb32.c` `(0x01UL << j)` 后实测——2.4G 电池模式静置 5 分钟于 `uptime=395836ms` 后准时进入 STOP LP4，连续 3 次 15s 探测（>32s）无误唤醒/重启；按任意键 EXTI 秒唤醒并软复位回连（`post_wake_uptime=17506ms`，`T20–T24` 5/5 PASS，`50/50` 压测 `avg=12.59ms`） |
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
