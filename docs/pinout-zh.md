# 仙剑掌机（ESP32-S3 DevKit 版）接线表与烧写说明

固件：`retro-go_1.4x-megapack-15-g6d695-dirty_esp32-s3-devkit.img`（4.06 MB）
内容：bootloader + 分区表 + launcher + pal-go（关闭 BGM，保留音效 + 音频耗时探针）

---

## 1. 烧写

镜像从 0x0 整片写入，必须 16 MB Flash、8 MB PSRAM（N16R8）的 S3 模组。

```bat
esptool --chip esp32s3 -p COM3 -b 460800 write_flash 0x0 retro-go_1.4x-megapack-15-g6d695-dirty_esp32-s3-devkit.img
```

- 端口按设备管理器实际填写
- 若板子没有自动复位电路，命令前按住 BOOT 再执行
- 烧完在 SD 卡根目录建 `roms\sdlpal\`，放入仙剑 98 的 13 个 `.mkf` + `word.dat`，并放一个空的 `pal.pal`

---

## 2. 屏幕 ST7789 320×240（SPI2）

| ST7789 引脚 | ESP32-S3 | 说明 |
|---|---|---|
| VCC | 3V3 | 逻辑与背光供电 |
| GND | GND | |
| SCL / CLK | GPIO48 | SPI 时钟 |
| SDA / MOSI | GPIO12 | SPI 数据 |
| RES / RST | GPIO3 | 复位 |
| DC / RS | GPIO47 | 数据/命令 |
| CS | GPIO14 | 片选 |
| BLK / LED | GPIO39 | 背光，PWM 调光 |

屏幕初始化用 ILI9341 兼容序列，旋转 `ROTATION=3`、`RGB_BGR=1`，颜色不对时调这两个。

---

## 3. 音频 MAX98357A（I2S）

| MAX98357A | ESP32-S3 | 说明 |
|---|---|---|
| VIN | 5V（或 3V3） | 5V 音量更大 |
| GND | GND | |
| BCLK | GPIO41 | 位时钟 |
| LRC / WS | GPIO42 | 左右声道时钟 |
| DIN | GPIO40 | 数据 |
| SD | 接 3V3 | 拉低会静音；如需软控可接 GPIO18（代码里 `RG_GPIO_SND_AMP_ENABLE` 目前注释着） |
| GAIN | 悬空 | 默认 9 dB；接 GND 15 dB、接 VDD 3 dB |

扬声器接 `+ / -`，4Ω 3W 即可。

---

## 4. SD 卡（SPI3）

| microSD 模块 | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CS | GPIO10 |
| MOSI / CMD | GPIO11 |
| CLK / SCK | GPIO13 |
| MISO / DAT0 | GPIO9 |

---

## 5. 按键（全部低电平有效，内部上拉，另一端接 GND）

| 功能 | GPIO | 游戏中作用（仙剑） |
|---|---|---|
| UP | GPIO7 | 上 |
| DOWN | GPIO46 | 下 |
| LEFT | GPIO45 | 左 |
| RIGHT | GPIO6 | 右 |
| A | GPIO15 | 确认 / 对话 / 调查 |
| B | GPIO5 | 取消 / 打开系统菜单（= ESC） |
| START | GPIO17 | 自动战斗 |
| SELECT | GPIO16 | 状态 |
| MENU | GPIO18 | 长按退出到 launcher |
| OPTION | GPIO8 | 当前无作用（映射为 repeat） |

> GPIO45 / GPIO46 是 S3 的 strapping 引脚。上电瞬间不要按住 左 / 下，否则可能进不了正常启动。已在现机上跑通，按这个接法即可。

---

## 6. 电池检测

| 分压 | GPIO | 说明 |
|---|---|---|
| 电池 + → 两个等值电阻分压 → ADC | GPIO4 | ADC1_CH3，代码按 2 倍还原，3500~4200 mV 映射 0~100% |

TP4056 模块：`B+ / B-` 接电池，`OUT+ / OUT-` 接板子 5V 与 GND（或经升压/稳压给 3V3）。

---

## 7. 其它

| 项 | GPIO |
|---|---|
| 状态 LED | GPIO38（高电平点亮） |

---

## 8. 不能占用的引脚

- GPIO26~37：Octal PSRAM 与 Flash 专用
- GPIO19 / GPIO20：USB D- / D+
- GPIO0：BOOT
- GPIO43 / 44：串口 TX / RX

---

## 9. 上电自检顺序

1. 屏幕背光亮、出现 Retro-Go 菜单
2. 串口 115200 能看到 `Storage mounted at /sd`
3. 进 Sword and Fairy，过 SoftStar 标志后应进标题画面
4. 音频每 3 秒打一行 `[AUDIO] avg fill=... submit=...`，`fill` 小于 `budget=46439 us` 就不会断音
