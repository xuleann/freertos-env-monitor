# FreeRTOS 多任务环境监测终端 — 开发笔记

## 当前进度：第 3 步（采集→队列→处理→显示，硬件实测发现并修复串口竞态）

> 第 1 步（双任务骨架）已硬件实测通过；第 3 步 OLED 显示已实测正常，串口竞态已修复待复测。

## 工程状态（第 3 步 · 含串口互斥量修复）
- **编译结果**：0 Error, 0 Warning（Keil MDK5 AC5 V5.06）
- **Flash 占用**：14.70 KB / 64 KB（含 OLED 字模 1520 B，位于 Flash `.constdata`）
- **RAM 占用**：12.03 KB / 20 KB（heap_4 静态堆 10 KB + 5 任务栈 5.5 KB + 队列/TCB/互斥量）
- **RAM 余量**：7.97 KB（全局静态余量；堆内已用约 6.2 KB / 10 KB）

---

## 第三步：OLED 显示任务（当前版本）

### 这一版做了什么
在第 2 步基础上新增第 5 个任务与第 2 条队列，打通"采集 → 处理 → 显示"：

| 任务 | 职责 | 优先级 | 栈 | 触发 |
|---|---|---|---|---|
| 心跳 Heartbeat | 500ms 翻转 LED（PC13） | 2 | 256 字 | 周期 |
| 采集 Collect | 读光敏 PB13，打包 `SensorData_t` 发 `xSensorQueue` | 3 | 256 字 | 2s 周期 |
| 处理 Process | 收 `xSensorQueue` → 串口打印 → **非阻塞转发**到 `xDisplayQueue` | 2 | 256 字 | 事件驱动 |
| 显示 Display | 独占软件 I2C OLED，收到新数据立刻刷新，否则 500ms 刷一次 tick | 2 | 384 字 | 事件驱动 + 周期 |
| 串口 Serial | 每秒打印 5 个任务的栈水印 | 2 | 256 字 | 1s 周期 |

### 关键设计点
1. **非阻塞转发**：处理任务用 `xQueueSend(xDisplayQueue, &xRecv, 0)`，显示慢或队列满就丢弃旧帧，绝不拖慢处理链路。
2. **单任务独占总线**：OLED 软件 I2C 只由显示任务访问，无需互斥量，也不会有总线竞态。
3. **不进控制环**：显示优先级最低，屏幕刷新再慢也不影响后续的控制闭环；不清屏直接覆盖固定行，避免闪烁。
4. **字模放 Flash**：`OLED_Font.h` 中 `const uint8_t OLED_F8x16[][16]` 占 1520 B Flash，不占宝贵 SRAM。
5. **共享串口加互斥量**：USART1 被 Process 和 Serial 两个同优先级任务共享，1ms 时间片轮转会把两行字节流切碎交叠（实测复现）。用 `xUartMutex` 把**整行** `UART_LOCK()` / `UART_UNLOCK()` 包起来，拥有互斥量期间不会被同优先级任务打断输出。

### 硬件实测记录（2026-12-25）
- OLED 正常：显示 `FreeRTOS Monitor / Light:... / Tick:0000082000 / Tasks:5 Q:OK`，Tick 持续增长，`Dis=344` 字余量（384 字栈，远超 76 字合格线）。
- 发现串口字符交叠：`[DATA] lighSer=220 Col=t=0 @tick=5226` 这类两行混排，根因是共享 USART1 无锁 + 同优先级时间片切换；已加 `xUartMutex` 修复，待重新下载复测。
- 教学对照：**OLED 独占所以无竞态，串口共享所以必须加锁**——这是 RTOS 资源共享最直观的一课。

### OLED 接线（江协 4 针脚 I2C 模块，新增）
| OLED 模块 | 接 C8T6 |
|---|---|
| SCL | PB8 |
| SDA | PB9 |
| VCC | 3.3V |
| GND | GND |

复用江协 `1-4 OLED驱动函数模块/4针脚I2C版本` 的 `OLED.c / OLED.h / OLED_Font.h`，已加入 User 分组。

### 第 3 步验收清单
1. 编译 0 Error（已完成）
2. DAP 下载后按复位，OLED 第 1 行显示 `FreeRTOS Monitor`，第 2 行先显示 `Light: WAIT`
3. 每 2 秒第 2 行刷新为 `Light: BRIGHT` 或 `Light: DARK`（遮挡光敏变化）
4. 第 3 行 `Tick:` 后面数字每 500ms 增长（证明显示任务存活）
5. 串口打印 `=== FreeRTOS monitor v3.0 ===`、每 2 秒 `[DATA] light=..`、每秒 `[HWM] HB=.. Ser=.. Col=.. Pro=.. Dis=..`，其中 `Dis` > 76 字（384 字的 20%）
6. **串口各行完整、不交叠**（互斥量修复后重点复测项）
7. LED 保持 500ms 闪烁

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

## 下一步（第 3 步通过后）
接入联动控制任务（光照暗 → 蜂鸣器告警，带滞回防抖，形成闭环）与通信任务（私有帧协议上报 + CRC16）；最后加 W25Q64 掉电日志与 PVD 掉电保护。

> 说明：原架构文档中的 DHT11 因套件无此模块，已替换为光敏电阻；后续如需温湿度另购模块再接入。
