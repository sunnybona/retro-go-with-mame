# Retro-Go Pro · my-handheld 改装记录

> 原项目说明（pcgamer404 的 retro-go-pro 介绍、安装、图片）保留在 [`README_upstream.md`](README_upstream.md)。

本分支 `my-handheld` 是在 [pcgamer404/retro-go-pro](https://github.com/pcgamer404/retro-go-pro)（上游为 [ducalex/retro-go](https://github.com/ducalex/retro-go)）基础上，把我这台 ESP32-S3 掌机从"能开机"改到"能玩 CPS1/Neo Geo/双截龙2"的全部改动。

按顺序做完下面 9 项即可复现。每一步都给出**改哪个文件、改什么、为什么**。

---

## 0. 硬件与目标

| 项目 | 值 |
|---|---|
| SoC | ESP32-S3，8MB Octal PSRAM，flash 16MB（`CONFIG_ESPTOOLPY_FLASHSIZE="16MB"`） |
| 屏 | 320×240 ST7789（SPI2，80MHz） |
| 存储 | TF 卡（SPI3） |
| 音频 | 外置 I2S DAC / MAX98357A（不再用 USB 声卡） |
| 按键 | 12 键直连（含 X/Y） |
| target 名 | `my-handheld`（`components/retro-go/targets/my-handheld/`） |

固件镜像里装的 app：`launcher` + `mame-go`（其余模拟器按需加）。

---

## 1. 屏幕：新增 ST7789 驱动

上游 `rg_display.c` 把 `RG_SCREEN_DRIVER == 0` 和 `== 1` 都当成 ILI9341 处理（同一个 `ili9341.h`），ST7789 的初始化序列放不进 target 里，颜色/伽马一直不对。做法是给 ST7789 单独一个驱动文件。

**步骤 1.1**：复制一份驱动

```
components/retro-go/drivers/display/ili9341.h  →  components/retro-go/drivers/display/st7789.h
```

**步骤 1.2**：改 `st7789.h` 的 `lcd_init()`

`spi_init()`、DC/RST 引脚、背光 PWM、`lcd_set_window()`、`lcd_send_buffer()` 全部保留，只把初始化序列换成 ST7789 的（写死在这份文件里，不再走 `RG_SCREEN_INIT()`）：

```c
ILI9341_CMD(0x01);       // Reset
ILI9341_CMD(0x3A, 0x55); // COLMOD: RGB565
ILI9341_CMD(0x21);       // Invert ON（0x20 关闭；颜色反了改这一行）
ILI9341_CMD(0x36, 0x08); // MADCTL: 0x08 = BGR；旋转改 0x20/0x40/0x80 组合
ILI9341_CMD(0xC0, 0x1B); // Power control
ILI9341_CMD(0xC1, 0x12);
ILI9341_CMD(0xC5, 0x32, 0x3C);   // VCM
ILI9341_CMD(0xC7, 0x91);
ILI9341_CMD(0xB1, 0x00, 0x10);   // Frame rate
ILI9341_CMD(0xB6, 0x0A, 0xA2);   // Display function
ILI9341_CMD(0xE0, 0xD0, 0x00, 0x05, 0x0E, 0x15, 0x0D, 0x37, 0x43, 0x47, 0x09, 0x15, 0x12, 0x16, 0x19);
ILI9341_CMD(0xE1, 0xD0, 0x00, 0x05, 0x0D, 0x0C, 0x06, 0x2D, 0x44, 0x40, 0x0E, 0x1C, 0x18, 0x16, 0x19);
ILI9341_CMD(0x11);       // Exit sleep
rg_usleep(10 * 1000);
ILI9341_CMD(0x29);       // Display on
```

**步骤 1.3**：`components/retro-go/rg_display.c` 拆分支（原来是 0/1 共用 ILI9341）

```c
#if RG_SCREEN_DRIVER == 0            /* ILI9341 */
#include "drivers/display/ili9341.h"
#elif RG_SCREEN_DRIVER == 1          /* ST7789 */
#include "drivers/display/st7789.h"
#elif RG_SCREEN_DRIVER == 2          /* ESP_LCD */
```

**步骤 1.4**：`targets/my-handheld/config.h`

```c
#define RG_SCREEN_DRIVER   1                    // 0 = ILI9341 / 1 = ST7789
#define RG_SCREEN_SPEED    SPI_MASTER_FREQ_80M  // 40M → 80M，窗口刷屏时间几乎减半
```

> 注意：`config.h` 里那段 `RG_SCREEN_INIT()` 宏对 ST7789 分支**不再生效**（序列已写进 `st7789.h`）。留着不影响编译，想干净可以删。

---

## 2. GPIO 重映射（屏 + TF 卡）

原来的引脚是开发板默认的：LCD 用 GPIO13/12，SD 也挂在 SPI2 的 13/12/18 上，屏和卡抢总线。这台机器重新走线后：

**屏（SPI2）**

| 信号 | GPIO |
|---|---|
| MOSI | 12 |
| CLK | 48 |
| CS | 14 |
| DC | 47 |
| RST | 3 |
| 背光 BL | 39（LEDC PWM） |
| MISO | 不接（`GPIO_NUM_NC`） |

**TF 卡（改到 SPI3）**

| 信号 | GPIO |
|---|---|
| MISO | 9 |
| MOSI | 11 |
| CLK | 13 |
| CS | 10 |

**步骤 2.1**：`config.h` 里把旧的一整套 `#if 0` 掉（留作备份），写入新值，并改总线：

```c
#define RG_STORAGE_SDSPI_HOST  SPI3_HOST      // 原来 SPI2_HOST
#define RG_SCREEN_HOST         SPI2_HOST
#define RG_GPIO_LCD_MISO       GPIO_NUM_NC
...
```

> 踩坑提示：GPIO45 / GPIO46 是 strapping 脚（VDD_SPI 电压选择 / 下载模式），我这两个刚好是方向键。开机时别一直按着，否则可能进不了正常启动。

---

## 3. 按键：12 键直连 + 虚拟键

`config.h` 的 `RG_GAMEPAD_GPIO_MAP`：

| 键 | GPIO | 键 | GPIO |
|---|---|---|---|
| UP | 7 | A | 15 |
| DOWN | 46 | B | 5 |
| LEFT | 45 | Y | 21 |
| RIGHT | 6 | X | 1 |
| START | 17 | MENU | 18 |
| SELECT | 16 | OPTION | 8 |

```c
#define RG_GAMEPAD_VIRT_MAP {\
    {RG_KEY_MENU,   .src = RG_KEY_START | RG_KEY_SELECT},\
    {RG_KEY_OPTION, .src = RG_KEY_START | RG_KEY_B},\
}
```

`rg_input.h` 默认映射到 libretro：B→1、A→2、Y→3、X→4，所以 X/Y 在手就能玩三键以上游戏。

### 3.1 只有两个动作键时：按游戏分档的按键方案

这台机上 Y/X（GPIO21/1）其实没焊键，实际可用的动作键只有 A、B，再借 START 和 SELECT。三键/六键街机各有各的打法，所以 `input_state_cb()` 里按**驱动名**分了三套方案，全部写在 **mame-go 自己**的代码里，不改 config.h —— 原因见下面「为什么不能放在 config.h」。

先给核心补一个查询接口，`mame2000/src/libretro/libretro.c` 里 `game_index` 定义之后：

```c
int game_index = -1;

/* 当前载入游戏的驱动短名（eg "sf2"、"ddragon2"），未载入时返回 "" */
const char *mamego_current_game(void)
{
    if (game_index < 0 || !drivers || !drivers[game_index])
        return "";
    return drivers[game_index]->name;
}
```

然后 `mame-go/main/main.c` 的 `input_state_cb()`：方向键统一照旧，**SELECT 同时发投币和 1P START**（因为 START 被征用成动作键了，开局得靠 SELECT 投币+开始），之后按游戏分档：

```c
    if (joystick & RG_KEY_SELECT)
    {
        bits |= 1 << RETRO_DEVICE_ID_JOYPAD_SELECT;   /* coin */
        bits |= 1 << RETRO_DEVICE_ID_JOYPAD_START;    /* 1P start */
    }

    if (is_ddragon2)          /* "ddragon2"/"ddragon2j"/"ddragon2u" */
    {
        if (joystick & RG_KEY_B)     bits |= 1 << RETRO_DEVICE_ID_JOYPAD_B; /* 左拳 */
        if (joystick & RG_KEY_A)     bits |= 1 << RETRO_DEVICE_ID_JOYPAD_Y; /* 右拳 */
        if (joystick & RG_KEY_START) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_A; /* 跳 */
    }
    else if (is_sf2)          /* 驱动名前缀 "sf2" */
    {
        if (joystick & RG_KEY_SELECT)   /* 按住 SELECT = 拳档 */
        {
            if (joystick & RG_KEY_B)     bits |= 1 << RETRO_DEVICE_ID_JOYPAD_B; /* LP */
            if (joystick & RG_KEY_A)     bits |= 1 << RETRO_DEVICE_ID_JOYPAD_A; /* MP */
            if (joystick & RG_KEY_START) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_Y; /* HP */
        }
        else                            /* 默认 = 腿档 */
        {
            if (joystick & RG_KEY_B)     bits |= 1 << RETRO_DEVICE_ID_JOYPAD_X; /* LK */
            if (joystick & RG_KEY_A)     bits |= 1 << RETRO_DEVICE_ID_JOYPAD_L; /* MK */
            if (joystick & RG_KEY_START) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_R; /* HK */
        }
    }
    else                      /* 其它游戏：原样映射，START 兼任 Button3 */
    {
        for (...map...) bits |= ...;
        if (bits & (1 << RETRO_DEVICE_ID_JOYPAD_START))
            bits |= 1 << RETRO_DEVICE_ID_JOYPAD_Y;
    }
```

三套键位：

**ddragon2**（`drivers/ddragon2.c`：port2 0x10=Button1、port2 0x20=Button2、port4 0x02=Button3）

| 物理键 | retro | MAME | 动作 |
|---|---|---|---|
| B | B | Button1 | 左拳 |
| A | Y | Button3 | 右拳 |
| START | A | Button2 | 跳 |

**sf2**（`drivers/cps1.c`：Button1/2/3=轻/中/重拳，Button4/5/6=轻/中/重踢）

| 物理键 | 默认（不按 SELECT） | MAME | 按住 SELECT | MAME |
|---|---|---|---|---|
| B | B | LP 轻拳 | X | LK 轻踢 |
| A | L | MK 中踢 | A | MP 中拳 |
| START | R | HK 重踢 | Y | HP 重拳 |

**其它游戏**：B/A/Y/X/L/R 原样透传，START 同时兼 Button3（多数三键街机的第三键）。

几个必须知道的点：

- ddragon2 的第三键是 **`IPT_BUTTON3`**（port4 0x02），对应 retro **Y**；`IPT_BUTTON4` 它根本不用，别把 X 当右拳
- START 被征用后，**投币和开局都靠 SELECT**：`RG_KEY_SELECT` → `RETRO_DEVICE_ID_JOYPAD_SELECT`（coin）+ `RETRO_DEVICE_ID_JOYPAD_START`（1P start）。MAME 的投币只在按下边沿计一次，所以按一下 = 投一枚币 + 短按 START，不会无限投币
- 判定用的是驱动名而不是文件名：`game_index` 由 `mamego_pick_driver()` 选出来，改名 zip 也不会错档
- sf2 的 DIP 里有 Free Play，但 mame2000 只暴露 frameskip / sample rate 等 core option，没有 DIP 入口，投币还是得靠 SELECT

**为什么不能放在 config.h**：`rg_input.c` 的虚拟键判定是 `if (state == keymap_virt[i].src) state = keymap_virt[i].key;` —— 完全相等、且是覆盖赋值。若用「同一 GPIO 登记两条」把 START 也登记成 Y，按下 START 后 state 就变成 `START|Y`，`START|SELECT`（MENU）和 `START|B`（OPTION）两个组合永远匹配不上，游戏内菜单直接打不开。同理也别用 `VIRT_MAP` 做组合键：一按方向键组合就不成立。

另外 `OPTION`(GPIO8)、`MENU`(GPIO18) 都不能借：按下就立刻弹模拟器菜单（`main.c` 里 `if (joystick & RG_KEY_MENU) rg_gui_game_menu(); else if (joystick & RG_KEY_OPTION) rg_gui_options_menu();`）。

---

## 4. 音频：`usb.c` 退场，改用 I2S DAC

### 4.0 改之前是什么状态

- `config.h`：`RG_AUDIO_USE_INT_DAC 0` / `RG_AUDIO_USE_EXT_DAC 0` / `RG_AUDIO_USE_USB 1`
- 也就是 ESP32-S3 的 OTG 口当 **USB host**，外接一支 UAC1.0 的 USB 小尾巴出声（`drivers/audio/usb.c` 里装了 IDF 的 `usb_host` 栈，还在 core 1 起了一个常驻 daemon 任务泵事件）
- `rg_audio.c` 的 sink 表编译成 `OFF (Dummy)` → `Wired (USB DAC)` 两项，默认选 `sinks[1 % count]`，正好就是 USB

### 4.1 为什么要换

- 省掉一个外置声卡，I2S 由硬件 DMA 直接喂，延迟/抖动都比 USB 小
- `RG_AUDIO_USE_USB 0` 之后 `usb.c` 整体编成空实现：少一大坨 `usb_host` 代码，也少一个常驻任务，heap 和 core1 的 CPU 时间都松一点
- I2S 走 `I2S_NUM_0`，16bit、DMA 4×180，采样率由 `i2s_set_sample_rates()` 现场设，mame-go 的 32000Hz 直接支持

### 4.2 步骤一：`config.h` 三开关 + 引脚

```c
#define RG_AUDIO_USE_INT_DAC   0   // S3 没有内置 DAC，必须 0，否则 i2s.c 直接 #error
#define RG_AUDIO_USE_EXT_DAC   1   // 打开 I2S 外置 DAC
#define RG_AUDIO_USE_USB       0   // 关掉 USB host

#define RG_GPIO_SND_I2S_BCK    41
#define RG_GPIO_SND_I2S_WS     42
#define RG_GPIO_SND_I2S_DATA   40
// 可选：MAX98357A 的 SD（shutdown）脚接 GPIO 做静音控制
// #define RG_GPIO_SND_AMP_ENABLE         <GPIO>
// #define RG_GPIO_SND_AMP_ENABLE_INVERT  // SD 低电平使能的模块加这一行
```

### 4.3 步骤二：为什么这三个宏必须先写

`drivers/audio/i2s.c` 第 6–7 行是硬检查：

```c
#if RG_AUDIO_USE_EXT_DAC && (!defined(RG_GPIO_SND_I2S_BCK) || !defined(RG_GPIO_SND_I2S_WS) || !defined(RG_GPIO_SND_I2S_DATA))
#error "RG_AUDIO_USE_EXT_DAC requires RG_GPIO_SND_I2S_BCK, RG_GPIO_SND_I2S_WS and RG_GPIO_SND_I2S_DATA to be configured in the target config"
```

所以顺序必须是：**先加引脚宏，再把 EXT_DAC 改 1**。反过来就是编译失败，不是运行失败。

### 4.4 步骤三：接线

```
DAC BCLK / SCK  ← GPIO41
DAC LRCK / WS   ← GPIO42
DAC DIN         ← GPIO40
GND             ← GND（必须共地，否则只有噪声）
VIN             ← 5V（MAX98357A）或 3.3V（PCM5102 这类小 I2S DAC）
```

MAX98357A 的 GAIN 脚：悬空 9dB、接 GND 15dB、接 VDD 3dB、经 100k 到 VDD 6dB；SD 脚悬空即常开。

### 4.5 步骤四：开机选 sink

首次开机进 **设置 → Audio out（音频输出）**，选 `Speaker (I2S)`。

细节：`rg_audio.c` 的 sink 表是 `OFF` → `Wired (USB DAC)`（仅 USB=1 时存在）→ `Speaker (I2S)`（仅 EXT_DAC=1 时存在），默认取 `sinks[1 % count]`。USB 关掉后 index 1 就落到 `Speaker (I2S)`，所以**多数情况下不用手动选也直接出声**；两个都开着时才会默认走 USB，需要手动切。

### 4.6 步骤五：验证

串口（115200）能看到：

```
Audio ready. sink='Speaker (I2S)', samplerate=32000, volume=...
```

失败则是 `Failed to initialize audio. sink='Speaker (I2S)'`，此时检查 41/42/40 有没有被别的东西占掉。

### 4.7 引脚冲突自查

- 40/41/42 不能与按键、LCD、SD、PSRAM 冲突。老机型上 GPIO40 是 B 键，`config.h` 里注释就写了别照抄 `DATA=40`；这台机器的按键已经挪到 15/5/21/1，40 空着才能用
- I2S 占的是 `I2S_NUM_0`，屏和卡的 SPI 是 SPI2/SPI3，互不影响
- IDF 5.3 里 legacy I2S API 仍在 `driver` 组件内，**sdkconfig 不用改**

### 4.8 想两个都留怎么办

`RG_AUDIO_USE_USB 1` + `RG_AUDIO_USE_EXT_DAC 1` 同时开也行：sink 表变三项，默认走 USB，插着尾巴就用 USB、拔了去 Audio out 切 I2S。代价是 `usb_host` 那套代码和一个 core1 任务常驻，flash 和 RAM 都要多花，我这边为了省空间和那点 CPU 直接关掉了。

---

## 5. Flash 里的 FAT 挂载改成线程安全版本

`components/retro-go/rg_storage.c`：

```c
// 旧
// esp_err_t err = esp_vfs_fat_spiflash_mount(RG_STORAGE_ROOT, RG_STORAGE_FLASH_PARTITION, &mount_config, &wl_handle);
// 新
esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(RG_STORAGE_ROOT, RG_STORAGE_FLASH_PARTITION, &mount_config, &wl_handle);
```

卸载同理改成 `esp_vfs_fat_spiflash_unmount_rw_wl`。

原因：`esp_vfs_fat_spiflash_mount` 在 IDF 5.x 已不推荐，且不带锁；mame-go 的第二核（视频/精灵核）会同时访问 FAT，用 `_rw_wl` 才不会踩 wear-levelling。当前 `RG_STORAGE_FLASH_PARTITION` 仍是注释状态（用 SD 卡），这段改动是给以后开 `vfs` 分区留的。

---

## 6. `rg_tool.py`：分区扩容 + mamerom 分区

mame-go 的 app 分区原来 1,900,544 字节，加上 ddragon2 后 bin 已经顶到 1,900,144，只剩 400 字节余量。同时 dino / sf2 这类 CPS1 大游戏需要把 ROM 数据放进 flash 而不是 PSRAM。

**步骤 6.1** 扩容 app 分区（`PROJECT_APPS`）

```python
'mame-go':        [0, 16, 2097152],   # 原 1900544 → 0x200000(2MB)
```

**步骤 6.2** 新增 `mamerom` data 分区，共 5 处改动

1. 函数签名加参数：

```python
def build_image(apps, output_file, img_type="odroid", fatsize=0, target="unknown", version="unknown", mamerom=None):
```

2. 在 `if fatsize:` **之前**插入（必须在 fatsize 前，否则 vfs 会排在 mamerom 前面）：

```python
    if mamerom and int(mamerom, 0):
        args += ["1", str(0x40), str(int(mamerom, 0)), "mamerom", "none"]
```

3. argparse 增加：

```python
parser.add_argument(
    "--mamerom", default="0", help="Add a 'mamerom' data partition of the given size in bytes (e.g. 4194304 or 0x400000)."
)
```

4. `build-fw` 调用点末尾补 `args.mamerom`；5. `build-img / release / install` 调用点末尾补 `args.mamerom`。

**为什么必须是 `type=1 subtype=0x40 label=mamerom`**：`mame-go/main/main.c` 用

```c
esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "mamerom")
```

找它。找不到会打印 `mamerom partition unavailable, ROMs stay in PSRAM` 并整体退回 PSRAM。分区属性必须 `app 64KB / data 4KB` 对齐，尺寸写十进制或 `0x...`（`int(x,0)` 解析），**写 `4M` 会 ValueError**。

**改完之后的布局（launcher + mame-go 整镜像，16MB flash）**

| 分区 | 起始 | 大小 |
|---|---|---|
| 分区表 | 0x8000 | 0x1000 |
| launcher | 0x10000 | 0x130000 |
| mame-go | 0x140000 | 0x200000 |
| mamerom | 0x340000 | 4MB → 0x800000 / 8MB → 0x800000～0xB40000 |

> 4MB（`0x400000`）够 dino（gfx 区 4MB，采样 2MB 走 PSRAM）；sf2 的 gfx 区 6MB，必须 8MB（`0x800000`）。实际偏移以 `gen_esp32part.py` 解析出来的表为准，因为 app 尺寸一改就会顺移。

**注意**：只要分区表变了，就不能用 `flash mame-go` 单刷（`flash_app()` 按名字找设备上**已存在**的分区），必须打整镜像。

---

## 7. mame-go：移植 Double Dragon II（ddragon2）

上游 mame2000 里没有 M6809/HD6309 CPU，也没有 ddragon2 驱动。

**步骤 7.1** 取上游源码（MAME 0.37b5 时代，commit `181b42e5…`）

```
src/drivers/ddragon.c        → 裁剪后存为 src/drivers/ddragon2.c
src/vidhrdw/ddragon.c        → src/vidhrdw/ddragon.c
src/cpu/m6809/m6809.c        → src/cpu/m6809/
src/cpu/m6809/m6809.h
src/cpu/m6809/6809ops.h
```

**步骤 7.2** 裁剪驱动：只保留 ddragon2 需要的 machine/vidhrdw/输入/ROM 表，并把两个 ROM 名按现代 MAME 修订改掉（这份 zip 的实际条目就是这个名字）：

| 文件 | CRC32 |
|---|---|
| `26a8-0e.19`（字符） | 4e80cd36 |
| `26ac-0e.63`（主程序 bank） | 57acad2c |

其余 16 个条目与 0.37b5 一致（`26a9-04.bin` / `26aa-03.bin` / `26ab-0.bin` / `26ad-0.bin` / `26ae-0.bin` / `26j0-0.bin` … `26j7-0.bin` / `26af-0.bin` / `26a10-0.bin` / `prom.16`）。共 18 个文件。

**步骤 7.3** `mame-go/components/mame2000/CMakeLists.txt`

```cmake
    src/cpu/m6809/m6809.c
    src/drivers/ddragon2.c
...
-DHAS_M6809=1 -DHAS_HD6309=1      # 追加到 rg_setup_compile_options 那串 -D
```

m6809 核心编出来偏大，给这两个文件单独降体积：

```cmake
set_source_files_properties(src/cpu/m6809/m6809.c PROPERTIES COMPILE_FLAGS "-Os")
set_source_files_properties(src/drivers/ddragon2.c PROPERTIES COMPILE_FLAGS "-Os")
```

**步骤 7.4** 重新生成驱动表

```bash
python components/mame2000/gen_drivers.py      # 重写 mamego_driver.c，现在是 615 个 driver
```

**步骤 7.5** 编译，`build/mame-go.bin` ≈ 1,900,144 字节（2MB 分区下余量充足）。

驱动规格：HD6309 @3.579545MHz 主 CPU + Z80 精灵 CPU + Z80 音频 CPU，YM2151 + OKIM6295，384×224。

---

## 8. launcher：加 Neo Geo 入口

`launcher/main/applications.c` 原来只注册了 `Arcade (MAME)` → `/roms/arcade/`，Neo Geo 的 ROM 放 `/roms/neogeo/` 根本不会被扫描：

```c
application("Arcade (MAME)", "arcade", "zip", "mame-go", 0);
application("Neo Geo", "neogeo", "zip", "mame-go", 0);   // 新增
```

加了这一行，路径里带 `/neogeo/` 才会触发 `main.c` 里的自动缩放（FIT）逻辑。改完 launcher 要重编并打整镜像。

---

## 9. 编译与烧录

**编译（mame-go 单独）**

```bat
d:\Espressif\idf_cmd_init.bat <你的 idf 环境名>
cd /d E:\MyPlayground\retro-go-pro\mame-go
idf.py app
```

**编译 + 打包 + 刷整镜像（含 8MB mamerom）**

```bat
cd /d E:\MyPlayground\retro-go-pro
python rg_tool.py install launcher mame-go --target my-handheld --mamerom 0x800000 --port COM22
```

等价的手动整镜像刷写：

```bat
python "%IDF_PATH%\components\esptool_py\esptool\esptool.py" --chip esp32s3 --port COM22 --baud 1152000 ^
       write_flash --flash_size detect 0x0 "<生成的 .img>"
```

`flash-mamego-8m.bat` 就是这个命令的封装（端口可用 `%1` 覆盖），必须在 IDF CMD 窗口里跑。

**验证分区表是否生效**

```bat
python "%IDF_PATH%\components\partition_table\gen_esp32part.py" ^
       --flash 16MB partitions_dump.bin
```

应能看到 `mamerom, data, 0x40, 0x340000, 0x400000`（8MB 时 size `0x800000`）。

---

## 10. ROM 版本要求

mame-go 用的是 **MAME 0.37b5**（mame2000-libretro 子集）的 ROM 集。核对办法不是看文件名，而是按 CRC32：`fileio.c` 会先把 zip 条目算 CRC 再用 8 位 hex 去匹配驱动表里的 `ROM_LOAD`，所以文件名不同也能载入，但**数据必须对**。

已知这几个的账：

| 游戏 | 文件数 | 需求 | 结果 |
|---|---|---|---|
| dino | 16 | gfx ≈4MB + 采样 ≈2MB | 4MB mamerom 刚好，采样走 PSRAM |
| sf2 | 23（zip 里另有 2 个垃圾条目可删） | gfx 6MB | 必须 8MB mamerom |
| ddragon2 | 18 | 全部 <1MB | 2MB app 分区直接跑，走 PSRAM |

### 10.1 性能基线（实机日志，sf2，8MB mamerom + 278MHz）

```
cps1: PSRAM 4205 KB free (largest 4096) for 6144 KB of tiles: flash
cps1: 6144 KB of tiles streamed to flash
mem after regions to flash: internal 89 KB, PSRAM 5171 KB
Overclock level 8 applied: 278Mhz
```

- 6MB 图块整块落 `mamerom`，PSRAM 剩 ~2.3MB，存储层不再是瓶颈
- 音频板（Z80 + YM2151 + OKI）跑在 core 2
- 稳定帧率 **36～43fps**，`BUSY:100%`，单帧拆分约 **S≈25ms / R≈12ms**
- 结论：R 段大头是 320×240×2B=153KB 的 SPI 刷屏（80MHz 理论下限 ~15ms，改不了）；S 段是 68000 跑 10MHz CPS1 的真实成本。这台机的 sf2 天花板就是 40fps 左右，改善只能靠固定 frameskip 2～3、关 Filter、Scaling 用 Cropped；要 60fps 得换平台。

---

## 11. 还没解决 / 已知限制

- **三键/六键全靠借键**：这台机的实体动作键只有 A、B，`config.h` 里的 X/Y（GPIO1/GPIO21）没焊。所以按游戏分档：ddragon2 用 START 当跳、sf2 用 SELECT 切拳/腿（详见 3.1），投币+开局统一走 SELECT。想 6 键独占就把这两个空闲 GPIO 改成 `RG_KEY_L` / `RG_KEY_R` 焊上实体键。
- **Neo Geo 首次载入慢**：`mamego_neospr.c` 会把 C ROM 转成 SD 上的 `<game>_gfx<n>.spr`，采样转成 `.pcm`，只在第一次做。kof98 这种是 64MB 精灵 + 16MB 采样 ≈ 82MB 写卡，慢卡十几分钟；期间屏幕是停的，串口只有 `neospr: converting …`。
- **kof98 这类大游戏会卡**：程序区 5MB 必须在 PSRAM，8MB PSRAM 剩下给精灵分页缓存的最多 1～3MB，读卡补页会掉帧。
- **`partition.csv` 是 dummy**：只为让 esp-idf 构建不报错，真正的表由 `rg_tool.py` + `tools/mkfw.py` 生成。
- **超频档位已扩到 -8～+40**（`rg_system.c` 的 S3 分支，`OC_MAX_LEVEL 40`，`OC_DIV7_MULTIPLIER` 仍是 1）。实测每档约 +5MHz：+8≈279MHz、+16≈320MHz、+24≈360MHz。>320MHz 属于超规格，典型表现是 PSRAM 读错、花屏、直接 panic，试验时一档一档加，看到异常就退回。超频后串口日志可能乱码（S3 分支没改 UART 波特率），判断问题请回到 0 档。
- **mame-go 开机自动锁 +8 档（≈280MHz）**：`main.c` 的 `app_main()` 在 `rg_system_init()` 之后调 `rg_system_set_overclock(8)`，省得每次进 Options 手调；进游戏后仍可在 Options → Overclock 临时改，重启回到 8。实测 280 是这颗 BBPLL 的上限（再往上 PLL 锁不住，MHz 不再增长）。**实机验证：+8 档、去掉 frameskip 干预后长时间运行稳定，速度有可感提升。** **超频不再改动 frameskip**：`rg_system.c` 里原来那句 `app.frameskip = 1` 已删掉，保留游戏自己的自动跳帧设置。

---

## 改动文件清单

```
components/retro-go/drivers/display/st7789.h            新增（ST7789 驱动）
components/retro-go/rg_display.c                        驱动选择分支
components/retro-go/rg_storage.c                        rw_wl 挂载
components/retro-go/targets/my-handheld/config.h        屏/引脚/按键/音频全部配置
launcher/main/applications.c                            Neo Geo 入口
rg_tool.py                                              2MB mame-go + --mamerom
tools/add_mamerom.py                                    给已有设备补 mamerom 分区（备用）
flash-mamego-8m.bat                                     8MB mamerom 刷机脚本
mame-go/components/mame2000/CMakeLists.txt              m6809 + ddragon2 + -Os
mame-go/components/mame2000/mamego_driver.c             重生成的驱动表
mame-go/components/mame2000/src/cpu/m6809/*             新增（M6809/HD6309 核）
mame-go/components/mame2000/src/drivers/ddragon2.c      新增（裁剪驱动）
mame-go/components/mame2000/src/vidhrdw/ddragon.c       新增（ddragon 视频）
mame-go/components/mame2000/src/libretro/libretro.c      mamego_current_game() 查询接口
mame-go/main/main.c                                     input_state_cb() 按游戏分档按键
```
