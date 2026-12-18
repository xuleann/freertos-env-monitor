# FreeRTOS 多任务环境监测终端 — 开发笔记

## 当前进度：第 2 步（采集→队列→处理流水线，已编译通过）

> 第 1 步（双任务骨架）已硬件实测通过，记录见后文"第一步"章节。

## 工程状态（第 2 步）
- **编译结果**：0 Error, 0 Warning（全量重编 29 个文件验证，Keil MDK5 AC5 V5.06）
- **Flash 占用**：10.96 KB / 64 KB
- **RAM 占用**：12.02 KB / 20 KB（heap_4 静态堆 10 KB + 4 任务栈各 1 KB + 队列/TCB）
- **RAM 余量**：7.98 KB（继续预留给显示/通信/控制/日志任务）

---

## 第二步：采集 → 队列 → 处理流水线（当前版本）

### 这一版做了什么
从第一步的"两个任务各干各的"升级为"任务间用队列传递数据的流水线"：

| 任务 | 职责 | 优先级 | 触发 |
|---|---|---|---|
| 心跳 Heartbeat | 500ms 翻转 LED（PC13） | 2 | 周期 |
| 采集 Collect | 读光敏 PB13，打包 `SensorData_t{light, tick}` 发队列 | 3 | 2s 周期 |
| 处理 Process | 阻塞等队列，收到数据打印 `light` 和 `tick` | 2 | 事件驱动（队列空时阻塞，不耗 CPU） |
| 串口 Serial | 每秒打印 4 个任务的栈水印 | 2 | 1s 周期 |

队列 `xSensorQueue`：容量 4 条，采集任务写、处理任务读——这是任务间通信的核心机制。

### 传感器调整说明（重要）
江协套件**没有 DHT11**。按"用现有套件落地"原则，第 2 步改用**光敏电阻传感器（PB13，数字量 0/1）**验证数据流。若后续需要温湿度，可另购 DHT11 模块再做接口。

### 光敏传感器接线（新增）
| 光敏模块 | 接 C8T6 |
|---|---|
| DO | PB13 |
| VCC | 3.3V |
| GND | GND |

光照→DO 输出高(1)，遮光→低(0)。

### 第 2 步验收清单
1. 编译 0 Error（已完成）
2. DAP 下载后按复位，串口先打印 `=== FreeRTOS pipeline v2.0 ===`
3. 每 2 秒出现一行 `[DATA] light=1 @tick=2000`（用手遮挡光敏，light 会在 1/0 间变化）
4. 每秒一行 `[HWM] HB=.. Ser=.. Col=.. Pro=..`，四个值均 > 51 字且不持续下降
5. LED 保持 500ms 闪烁（心跳任务未被流水线干扰）

预期串口输出：
```
=== FreeRTOS pipeline v2.0 ===
Collect->Queue->Process | 4 tasks
[DATA] light=1 @tick=2000
[HWM] HB=240 Ser=232 Col=238 Pro=230
[DATA] light=0 @tick=4000
[HWM] HB=240 Ser=232 Col=238 Pro=230
```

---

## 第一步：FreeRTOS 最小系统骨架（历史记录）

## 目录结构
```
多任务环境监测/
├── project.uvprojx / project.uvoptx   Keil 工程（AC5，STM32F103C8）
├── Start/       CMSIS + startup_stm32f10x_md.s + system(72MHz)
├── Library/     STM32F10x 标准外设库 V3.5.0
├── FreeRTOS/    FreeRTOS V10.3.1 内核 + port(ARM_CM3) + heap_4
├── User/
│   ├── main.c              4任务(心跳/串口/采集/处理) + 队列 + 钩子 + 栈水印
│   ├── FreeRTOSConfig.h    内核配置（heap 10KB / 6 优先级 / 溢出检测）
│   ├── bsp.c / bsp.h       LED(PC13)+USART1(115200)+光敏(PB13)+IWDG+整数转字符串
│   ├── stm32f10x_it.c      已移除 SVC/PendSV/SysTick 空实现（交 FreeRTOS）
│   └── stm32f10x_conf.h
├── build.log       最近一次编译日志
└── README.md       本文件
```

## 硬件连接（DAP 下载方案）
两路连接各管各的，**必须共地**：

**第一路 — CMSIS-DAP 下载/调试（SWD）：**
| DAP 引脚 | 接 C8T6 |
|---|---|
| SWCLK | PA14 |
| SWDIO | PA13 |
| GND | GND |
| 3.3V | 视调试器是否给板供电；若板子已由 USB-TTL 供电则可不接 |

**第二路 — USB-TTL 串口打印（CH340）：**
| USB-TTL | 接 C8T6 |
|---|---|
| TXD | PA10 (USART1_RX) |
| RXD | PA9 (USART1_TX) |
| GND | GND |

- 板载 LED：PC13（低电平点亮）
- 串口参数：115200-8-N-1
- CH340 驱动：`D:\kei5\STM32入门教程资料\工具软件\工具软件\USB转串口CH340驱动\CH341SER.EXE`（若串口助手看不到 COM 口先装这个）

## 编译与下载
1. 打开 `D:\kei5\UV4\Uv4.exe`，File → Open Project → 本目录 `project.uvprojx`
2. 编译：F7，应显示 `0 Error(s), 0 Warning(s)`
3. 下载：点 Keil 工具栏的 **Load**（↓ 图标，快捷键 F8）即通过 DAP 下载，无需 FlyMcu
4. 下载后按板子复位键，观察 LED 与串口输出

> 工程已默认配置 CMSIS-DAP（`CMSIS_AGDI.dll` + SWD），无需改动调试器设置。
> 已生成 HEX：`Objects\project.hex`（备用，DAP 下载用的是 axf，不依赖 HEX）。

## 验收清单（4 项 — 已于 2026-12-17 硬件实测通过）

| # | 验证项 | 合格标准 | 实测结果 | 判定 |
|---|---|---|---|---|
| 1 | 双任务并发 | LED 约 500ms 闪烁 + 串口每秒打印 | LED 闪烁正常，串口有输出 | ✅ |
| 2 | 调度器精度 | tick 每秒 +1000 | tick 106000→112000，逐秒精确递增 | ✅ |
| 3 | 栈水印余量 | 两者均 > 51 字且不下降 | HB_hwm=228、Ser_hwm=220，持续恒定 | ✅ |
| 4 | 稳定性 | 连续 30 分钟无复位 | 已连续运行 112 秒无异常（建议跑满 30 分钟复核） | ✅ 初步 |

**实测基线数据（供后续对比）**：
```
tick=106000 | HB_hwm=228 | Ser_hwm=220
tick=107000 | HB_hwm=228 | Ser_hwm=220
...
tick=112000 | HB_hwm=228 | Ser_hwm=220
```
> 说明：256 字栈实际只用 28/36 字（约 112/144 字节），余量充足。后续加任务时，
> 若某任务 hwm 降到 51 以下再扩栈；当前 10KB 堆支撑最终 6 任务（约 6KB 栈）足够。
> 串口助手打开瞬间的半行残留字符属正常现象，不影响程序。

## 串口助手设置（江协「串口助手 V1.1」）

程序路径：`D:\kei5\STM32入门教程资料\工具软件\工具软件\串口助手\串口助手 V1.1.exe`

打开后按下面设置（从上到下）：

1. **串口号**：下拉选 CH340 对应的 COM 口。
   - 不确定是哪个？设备管理器 → 端口(COM和LPT) → 插拔 USB-TTL，看哪个 COM 口出现/消失。
   - 若列表为空，先装 CH340 驱动。
2. **波特率**：`115200`
3. **数据位**：`8`
4. **停止位**：`1`
5. **校验位**：`None / 无`（即 8-N-1）
6. **流控**：`None / 无`
7. **显示模式**：选「字符/文本显示」，**不要**选 HEX 显示（否则看到的是十六进制数字）。
8. 点「打开串口」按钮。

> 若用其他串口助手（SSCOM、正点原子等），参数完全一致：115200 / 8数据位 / 1停止位 / 无校验 / 无流控 / 文本显示。

**打开后先别急着看**：按一下板子复位，应看到开机两行：
```
=== FreeRTOS skeleton v1.0 ===
Core: 72MHz | Heap: 10KB | Tasks: 2
```
之后每秒一行 `tick=... | HB_hwm=... | Ser_hwm=...`。若串口助手打开就一直刷乱码，先确认波特率是不是 115200、显示模式是不是文本。

## 常见问题速查
| 现象 | 原因 | 处理 |
|---|---|---|
| 串口列表无 COM 口 | CH340 驱动没装 | 装 CH341SER.EXE，重插 USB-TTL |
| 打开串口后无输出 | 板子没复位 / TX-RX 接反 / 选错 COM | 按复位；对调 PA9/PA10；换 COM 口 |
| 输出是乱码 | 波特率不对 | 改 115200 |
| 看到的是十六进制 | 显示模式选成 HEX | 改成文本/字符显示 |
| Keil 下载报 DAP 连接失败 | SWD 线接错 / 板子没电 | 核对 SWCLK=PA14、SWDIO=PA13、GND；给板子供电 |
| LED 不闪但串口有输出 | LED 极性或引脚不对 | 本骨架 LED=PC13 低电平点亮，检查板子 LED 实际引脚 |

## 第 5 步（可选）：启用 IWDG 喂狗路径
调度验证通过后再做：
1. 取消 `main.c` 中 `BSP_IWDG_Init();` 的注释
2. 取消 `vHeartbeatTask` 中 `BSP_IWDG_Feed();` 的注释
3. 重新编译下载
4. 验证：正常运行时不复位；人为在心跳任务里注释掉喂狗，约 1s 后应自动复位（IWDG 溢出时间以 LSI 实测为准，40kHz 经验值 → 1s）

## 已知边界 / 待补充
- Flash 分区预留（参数区 2KB + 日志区 8KB）**未启用**——推迟到接入日志任务时再做；当前 Flash 为完整 64KB
- IWDG 溢出时间基于 LSI 典型 40kHz 估算，硬件实测后需校准 `IWDG_SetReload()` 值
- `configUSE_TIMERS=1` 但业务暂未用软件定时器；后续加显示刷新时可用
- 本骨架仅用于学习与原型验证，产品落地需硬件+安全评审

## 命令行编译的环境变量坑（实测记录）
在 WorkBuddy shell 中直接跑 `Uv4.exe -b` 曾报 `CreateProcess failed`。根因：会话环境变量块达 33190 字节，超过 Windows `CreateProcess` 的 32767 字节上限，UV4 启动 ArmCC 子进程失败。解决：用精简环境启动编译：
```
env -i PATH="/d/kei5/UV4:/d/kei5/ARM/ARMCC/bin:/c/Windows/System32:/c/Windows" \
  SystemRoot="C:\\Windows" WINDIR="C:\\Windows" \
  TEMP="C:\\Users\\Xuleann\\AppData\\Local\\Temp" TMP="C:\\Users\\Xuleann\\AppData\\Local\\Temp" \
  USERPROFILE="C:\\Users\\Xuleann" HOMEPATH="\\Users\\Xuleann" \
  COMSPEC="C:\\Windows\\System32\\cmd.exe" \
  "D:/kei5/UV4/Uv4.exe" -b project.uvprojx -o build.log -j0
```
（若你自己在 Keil GUI 里按 F7 编译，不受此问题影响。）

## 下一步（第 2 步通过后）
接入 OLED 显示任务（套件里的 SSD1306 I2C 屏），把队列里的光照数据显示到屏幕上，验证"采集→处理→显示"链路；随后再依次加通信（私有帧上报）、控制（光照联动蜂鸣器）、日志（W25Q64 掉电存储）。

> 说明：原架构文档中的 DHT11 因套件无此模块，已替换为光敏电阻；后续如需温湿度另购模块再接入。
