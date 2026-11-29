# Retro-Go Pro · my-handheld 改装记录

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

`rg_input.h` 默认映射到 libretro：B→1、A→2、Y→3、X→4，所以 X/Y 在手就能玩三键以上游戏。缺键的机型（只有 A/B）可以用 `VIRT_MAP` 临时把 `START|A` 映射成 Y 应急。

---

## 4. 音频：USB 声卡 → I2S DAC

target 原本是 `RG_AUDIO_USE_USB 1`（S3 当 USB host 接 UAC1.0 小尾巴）。改成板载 I2S：

**步骤 4.1**：`config.h`

```c
#define RG_AUDIO_USE_INT_DAC   0   // S3 无内置 DAC
#define RG_AUDIO_USE_EXT_DAC   1   // 打开 I2S 外置 DAC
#define RG_AUDIO_USE_USB       0   // 关掉 USB host

#define RG_GPIO_SND_I2S_BCK    41
#define RG_GPIO_SND_I2S_WS     42
#define RG_GPIO_SND_I2S_DATA   40
// 可选：MAX98357A 的 SD 脚接 GPIO 做静音控制
// #define RG_GPIO_SND_AMP_ENABLE ...
```

**步骤 4.2** 接线

```
DAC BCLK/SCK ← GPIO41
DAC LRCK/WS  ← GPIO42
DAC DIN      ← GPIO40
GND 共地，VIN 接 5V（MAX98357A）或 3.3V（小 I2S DAC）
```

**步骤 4.3** 首次开机后进 **设置 → 音频输出**，选 `Speaker (I2S)`。不选的话默认可能是 `Wired (USB)`：`rg_audio.c` 用 `sinks[1 % count]` 作默认 sink，sinks 顺序是 OFF → Wired(USB) → Speaker(I2S)。

> `drivers/audio/i2s.c` 顶部有 `#error`，三个 `RG_GPIO_SND_I2S_*` 宏缺一个就编译不过——这也是必须先把宏写进 `config.h` 的原因。IDF 5.3 的 legacy I2S API 随 `driver` 组件编译，sdkconfig 不用改。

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

---

## 11. 还没解决 / 已知限制

- **三键游戏缺第三键**：`config.h` 里 X/Y 其实已经接上了（GPIO21 / GPIO1），如果某台机器没焊这两个键，就只能靠 `VIRT_MAP` 拼。
- **Neo Geo 首次载入慢**：`mamego_neospr.c` 会把 C ROM 转成 SD 上的 `<game>_gfx<n>.spr`，采样转成 `.pcm`，只在第一次做。kof98 这种是 64MB 精灵 + 16MB 采样 ≈ 82MB 写卡，慢卡十几分钟；期间屏幕是停的，串口只有 `neospr: converting …`。
- **kof98 这类大游戏会卡**：程序区 5MB 必须在 PSRAM，8MB PSRAM 剩下给精灵分页缓存的最多 1～3MB，读卡补页会掉帧。
- **`partition.csv` 是 dummy**：只为让 esp-idf 构建不报错，真正的表由 `rg_tool.py` + `tools/mkfw.py` 生成。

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
```
