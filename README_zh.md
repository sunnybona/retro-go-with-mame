# 44 脚 ESP32-S3 掌机上的 Retro-Go

机身是一块 **44 脚 ESP32-S3 N16R8 核心板**，配 2.4 寸 320x240 ST7789 屏、I2S
功放、micro SD 卡座和 15 个按键。这个分支在
[retro-go](https://github.com/DynaMight1124/retro-go) 的基础上把这堆零件变成一台
能玩的掌机，并且补上了上游 `esp32-s3-devkit` 目标上没有的两样东西：

* **仙剑奇侠传 98 柔情版**，走 SDLPAL 移植（`pal-go`）
* **街机 / Neo Geo**，走 MAME 0.37b5 / mame2000（`mame-go`），ROM 区缓存到一块
  独立的 6 MB flash 分区

英文说明见 [README.md](README.md)，上游原版说明保留在
[README_upstream.md](README_upstream.md)。

真机已验收：仙剑能启动、带音乐和音效运行、能存档到 SD；MAME 能启动、长按菜单生效、
中等体量的街机 ROM 在 ~280 MHz 超频下速度可玩。

---

## 1. 镜像里有什么

| 标签 | 应用 | 分区 | 大小 | ROM 目录 |
|---|---|---|---|---|
| Duke Nukem 3D | `duke3d-go` | app/17 | 0.94 MB | `/sd/roms/duke3d` |
| Tomb Raider | `openlara` | app/18 | 1.12 MB | `/sd/roms/openlara` |
| Sword and Fairy | `pal-go` | app/19 | 2.5 MB | `/sd/roms/sdlpal` |
| Arcade (MAME) | `mame-go` | app/20 | 2 MB | `/sd/roms/arcade` |
| Neo Geo | `mame-go` | app/20 | 共用 | `/sd/roms/neogeo` |
| ROM 缓存 | — | data/0x40 `mamerom` | 6 MB | `mame-go` 写入 |

launcher、bootloader 和 NVS 都在 1.5 MB 以内，整机镜像 14.125 MB，占 16 MB flash
的一部分。

`pal-go` 和 `mame-go` 只放代码：仓库和固件里都没有游戏数据、ROM 或受版权保护的素材。

---

## 2. 硬件

### 2.1 物料

| 器件 | 说明 |
|---|---|
| ESP32-S3 核心板 44 脚 **N16R8** | 16 MB flash + 8 MB 八线 PSRAM |
| 2.4 寸 ST7789 240x320 SPI 模块 | 3.3 V，不需要触摸 |
| MAX98357A I2S 功放 | 4 Ω 3 W 喇叭 |
| micro SD 卡座（SPI） | 独占 SPI3 总线 |
| 6x6x5 轻触开关 ×15 | 低电平有效，内部上拉 |
| TP4056 Type-C 充电保护模块 | 1S 锂电，1 A |
| 锂电芯 | 3.7 V，1000–2000 mAh |

### 2.2 屏幕 ST7789（SPI2）

| 屏幕 | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL / CLK | GPIO48 |
| SDA / MOSI | GPIO12 |
| RES / RST | GPIO3 |
| DC / RS | GPIO47 |
| CS | GPIO14 |
| BLK / LED | GPIO39（PWM 调光） |

驱动在 `components/retro-go/drivers/display/st7789.h`，由 `RG_SCREEN_DRIVER 1`
选中，总线 80 MHz。颜色反了改 `RG_SCREEN_RGB_BGR`，画面方向不对改
`RG_SCREEN_ROTATION`。

### 2.3 音频 MAX98357A（I2S）

| 功放 | ESP32-S3 |
|---|---|
| VIN | 5 V（音量大）或 3V3 |
| GND | GND |
| BCLK | GPIO41 |
| LRC / WS | GPIO42 |
| DIN | GPIO40 |
| SD | 接 3V3（拉低静音） |
| GAIN | 悬空 9 dB，接 GND 15 dB，接 VDD 3 dB |

`RG_AUDIO_USE_EXT_DAC 1` 把 retro-go 的音频改走这颗外置 I2S DAC，而不是内置 DAC。

### 2.4 SD 卡（SPI3）

| 卡座 | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CS | GPIO10 |
| MOSI / CMD | GPIO11 |
| CLK / SCK | GPIO13 |
| MISO / DAT0 | GPIO9 |

`RG_STORAGE_SDSPI_HOLD_CS` 让 CS 在非传输期间保持高电平，S3 上不这么配，两次传输
之间卡会掉线。

### 2.5 按键（低电平有效，内部上拉，另一端接 GND）

| 功能 | GPIO | 仙剑 | MAME |
|---|---|---|---|
| UP | 7 | 上 | 上 |
| DOWN | 46 | 下 | 下 |
| LEFT | 45 | 左 | 左 |
| RIGHT | 6 | 右 | 右 |
| A | 15 | 确认 / 对话 | 键 1 |
| B | 5 | 取消 / 打开游戏菜单 | 键 2 |
| START | 17 | 自动战斗 | start |
| SELECT | 16 | 状态 | select（投币） |
| MENU | 18 | 短按 = 逃跑(Q)，长按 500 ms = retro-go 菜单 | 短按 = 键 4，长按 = 菜单 |
| OPTION | 8 | 短按 = 重复(R)，长按 500 ms = retro-go 菜单 | 短按 = 键 5 |

GPIO45 / GPIO46 是 strapping 脚：上电瞬间不要按住 左 / 下。

`mame-go` 还带 Double Dragon II 和 Street Fighter II 的专属键位（六键格斗需要 B
轻拳轻脚、SELECT 切踢腿行），START 同时等于键 3，跟原街机接线一致。

### 2.6 电池检测

| 检测 | ESP32-S3 |
|---|---|
| 电池 + 经两个等值电阻分压 | GPIO4（ADC1_CH3，2 倍还原） |

3500–4200 mV 映射 0–100%。TP4056 的 `OUT+ / OUT-` 接板子的 5 V 与 GND。

### 2.7 不能占用的脚

GPIO26–37（八线 PSRAM / flash）、GPIO19/20（USB）、GPIO0（BOOT）、GPIO43/44（串口）。
GPIO38 是状态灯。

---

## 3. 分区表

```
#  Name       Type  Sub  Offset     Size
0  nvs        data  2    0x009000   16 KB
1  otadata    data  0    0x00D000    8 KB
2  phy_init   data  1    0x00F000    4 KB
3  launcher   app   16   0x010000   1.5 MB
4  duke3d-go  app   17   0x190000   0.94 MB
5  openlara   app   18   0x280000   1.12 MB
6  pal-go     app   19   0x3A0000   2.5 MB
7  mame-go    app   20   0x620000   2 MB
8  mamerom    data  0x40 0x820000   6 MB
```

`mamerom` 不是文件系统。`mame-go` 用 `esp_partition_mmap` 映射它，把每个游戏的
gfx / 采样区写一次，之后开同一个游戏做内容比较、没有再擦写。没这块分区时全部退到
PSRAM，CPS2 / Neo Geo 量级的 ROM 就会内存不足。

选 6 MB 而不是 4 MB：Neo Geo 的 tile 集解码后约 5 MB，4 MB 会把同一个游戏劈成
一半 flash 一半 PSRAM。

---

## 4. 编译

需要 **ESP-IDF v5.3.x** 和 Python 3.11。脚本是 Windows 的 `.bat`，Linux/macOS 上
自己 export IDF 之后用同样的命令也可以。

```bat
git clone https://github.com/sunnybona/retro-go-with-mame.git retro-go
cd retro-go
git checkout s3-handheld

rem IDF 不在默认路径时，改 scripts\env.bat 顶上两行
scripts\build_app.bat launcher
scripts\build_app.bat pal-go
scripts\build_app.bat mame-go
scripts\build_image.bat
```

`build_image.bat` 编全部五个 app 并打出含 `mamerom` 分区的
`retro-go_s3-handheld.img`；`tools/mkfw.py` 为此支持了
`(1, 0x40, size, mamerom)` 这个元组。

单独编一个 app 也可以直接用上游的工具：

```bat
python rg_tool.py build pal-go --target esp32-s3-devkit
```

### 4.1 sdkconfig

`sdkconfig` 按上游惯例是 git 忽略的，编 `pal-go` 前请确认：

| 选项 | 值 | 原因 |
|---|---|---|
| `CONFIG_SPIRAM_USE_MALLOC` | y | SDL 垫片要从 PSRAM 分配 |
| `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` | 32768 | 小块保留在内部 RAM |
| `CONFIG_FREERTOS_HZ` | 100 | retro-go 的时序 |
| `CONFIG_ESP_TASK_WDT` | 不启用 | 混音任务会按设计阻塞在 I2S |
| `CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT` | y | panic 必须重启而不是卡住 |

`pal-go` 的音频任务给了 **PSRAM 上的 32 KB 栈**，OPL2 模拟器加 RIX 解码器 8 KB
装不下。

---

## 5. 烧写与首次开机

核心板没有自动复位电路：**按住 BOOT、执行命令、看到 `Connecting...` 再松手。**

```bat
rem 整机镜像（含分区表），会清掉 NVS 设置
scripts\flash.bat COM3

rem 日常只更新一个 app，保留 NVS
scripts\flash.bat COM3 pal-go

rem 给现网补上 mamerom 分区
scripts\flash.bat COM3 table
```

第三种写的是 `partition_table.bin`（或发布里的 `pt_mamerom.bin`，同一份字节），
写到 0x8000。它安全，是因为现有每个 app 的偏移都没变，只是在末尾追加了一个数据分区。

正常启动的串口长这样：

```
boot:  8 mamerom          Unknown data     01 40 00820000 00600000
[info] rg_storage_init: Storage mounted at /sd.
[info] gui_add_tab: Tab 'sdlpal' added at index 2
[info] gui_add_tab: Tab 'arcade' added at index 3
[info] gui_add_tab: Tab 'neogeo' added at index 4
```

进游戏后每 5 秒一行：

```
[AUDIO] cb=1234 int=95/60 psram=3900/3800 stack=12000
```

`cb` 是混音回调计数，必须一直涨。停住的话看门狗会打
`[AUDIO] mixer callback stuck … ms` 然后重启。

---

## 6. SD 卡目录

```
/sd/
├── retro-go/
│   ├── config/           global.json、launcher.json
│   └── saves/            各 app 存档
├── roms/
│   ├── sdlpal/           98 版那 18 个数据文件（约 30 MB）
│   │   abc.mkf ball.mkf data.mkf f.mkf fbp.mkf fire.mkf gop.mkf
│   │   map.mkf mgo.mkf mus.mkf pat.mkf rgm.mkf rng.mkf sss.mkf
│   │   sounds.mkf word.dat m.msg  外加一个空的 pal.pal 作为入口
│   ├── arcade/           MAME 0.37b5 的 zip（ddragon2.zip、sf2.zip …）
│   ├── neogeo/           neogeo.zip（BIOS）+ 游戏 zip
│   ├── duke3d/           duke3d.grp
│   └── openlara/         古墓丽影的 .tr1
└── romart/               可选封面（arcade/ddragon2.png …）
```

仙剑存档在 `/sd/roms/sdlpal/N.rpg`（5 个槽），MAME 高分存档在
`/sd/retro-go/saves/arcade/mame2000/hi/`。

### 6.1 测试用满级存档（`tools/pal_save`）

调引擎功能（场景切换、战斗、音效、存档）时不想一路打怪升级，用这套工具：

| 文件 | 作用 |
|---|---|
| `1.rpg` | **不入库**，本地跑一次 `gen` 就出来：场景 1，李逍遥 + 赵灵儿双 99 级，全属性 999，仙术按升级表填满 |
| `pal_make_max_save.py` | `gen` 从游戏数据造全新满级档；`patch` 把现有存档的角色拉满，剧情物品不动 |
| `verify_save.py` | 按 `PAL_LoadGame` 的读法回读存档，打印队伍 / 属性 / 仙术 / 脚本表并做判定 |
| `生成满级存档.bat` | 双击 = 重新生成 `1.rpg` 并自动校验 |
| `拉满现有存档.bat` | 把 `.rpg` 拖上去 = 只拉满角色，保留你玩到的进度 |
| `校验存档.bat` | 拖个存档上去 = 只看报告 |

存档按 `SAVEDGAME_WIN` 写：5,664 B 公共段 + `rgObject[600]×14` + `rgEventObject[5500]×32`，
共 190,064 B。生成基线取 `Sss.mkf#0/#1/#2`（事件 / 场景 / 对象表）和 `Data.mkf#3`（默认角色表），
其余字段照 `PAL_LoadDefaultGame()` —— 所以读档效果等于"新游戏 + 满级"。

**推荐用 `patch` 而不是直接覆盖**：场景 1 是开场，读档会跑一次场景 OnEnter 脚本，
极少数情况下会把队伍改回去；走 `patch` 的话位置就是你实际玩到的地方，绝对稳。

绿色版自带的 `0.rpg`（176,432 B）是旧结构产物，长度和当前 190,064 B 对不上，**不能当模板**。
完整说明见 `tools/pal_save/满级存档说明.md`。

---

## 7. 两个移植是怎么做的

### 7.1 `pal-go` —— 320x240 屏上的 SDLPAL

仙剑 98 在 320x200、8 位索引色下工作（见 `pal_config.h` 的
`PAL_DEFAULT_WINDOW_WIDTH/HEIGHT`）。`sdl12/video.c` 把这块 8bpp 表面连同 256 色
查找表一起交给 `rg_display_submit()`，格式 `RG_PIXEL_PAL565_LE`，缩放由 retro-go
的显示驱动完成，垫片里不做逐像素转换。

缩放模式在游戏内长按 OPTION 的 Options 里改：`Fit` 保持 320x200 的比例、上下各留
20 像素黑边；`Full` 拉伸到整块 320x240，同时也是 VGA 时代的正确像素比例（320x200
本来是配 4:3 显示器的长方形像素）。

注意 `SDL_SetVideoMode` **不能**调用 `rg_display_set_geometry(width, height)` —— 那是
修改「屏幕」尺寸，把它压成 320x200 之后 retro-go 就没有第 201~240 行可拉伸，`Full`
会和 `Fit` 表现完全一样（画面贴在顶部、底部 40 行黑）。屏幕尺寸始终由
`rg_display_init()` 设成 320x240，源尺寸由每帧提交的表面决定。

从零搭到这个状态的完整过程——包括骨架、内存搬迁、按键长按，以及三轮音乐死机
排查——写在 **[docs/pal-go-port-guide-zh.md](docs/pal-go-port-guide-zh.md)**。

音频是花时间最多的部分：

* 混音器是独立任务（`pal_audio`，core 1，优先级 7）往 `rg_audio` 喂数据，游戏逻辑
  跑在 core 0。
* `SDL_LockAudio` / `SDL_UnlockAudio` 原来是**空函数**，现在是**递归互斥锁**：
  `AUDIO_PlayMusic` 会在混音回调读播放器结构（`iNextMusic`、淡入淡出计数、
  RIX 的 `FILE*`）的同时改写它。
* `adplug/rix.cpp` **混音器绝不碰 SD 卡**。游戏线程先把要播的子曲预载进两槽 RAM
  缓存再发布切换请求，`in_audio_task()` 把 SD 兜底分支硬性挡掉。在回调里读
  `mus.mkf` 会和游戏线程自己的读卡撞在 FATFS 里，游戏任务随后卡死在 VFS 锁上，
  LCD 停在最后一帧——就是"画面定格"那个现象。
* `pal_awdt` 看门狗盯着混音器：单次回调超过 3 秒本来会导致永久冻屏，现在打一行
  `[AUDIO] mixer callback stuck ... ms` 然后重启。卡死从"机器变砖"变成"有日志的重启"。
* AVI 播放强制关闭（`fEnableAviPlay = FALSE`），S3 解不动，而且淡入会留下黑屏。

### 7.2 `mame-go` —— MAME 0.37b5

移植自 retro-go-pro 那个 fork。M6809/HD6309 核心、CPS1、Neo Geo 和声音核心都是
上游 mame2000 的代码，这里的改动是：

* `linker.lf` 把 mame2000 的大静态表放进 `extram_bss`（PSRAM），光
  `rgb6_to_pen` 一张表就 256 KB。
* 游戏 ROM 区经 `mamego_flash_store()` 落进 `mamerom`（见 §3）。
* 开机直接超频到 8 档（~280 MHz），这块板子实测稳定。
* MENU / OPTION 短按是键 4 和键 5，任意一个按住 500 ms 出 retro-go 菜单；
  A/B/START/SELECT 保持上游映射。

---

## 8. 已知限制

* CPS2 和 Neo Geo 的格斗能跑，但最重的几个（Garou、KOF 2003 一级）还是会掉帧，
  再往 8 档以上超频需要加散热片。
* Neo Geo 首次启动要把精灵数据转换到 `/sd/retro-go/mame/mame2000/neospr/`，
  会慢一阵，之后复用。
* SDLPAL 同时开约 18 个文件，所以 `rg_storage.c` 的 `max_files` 是 20，
  调小会导致挂载失败。
* 没有 RTC，开机时间用 SD 卡的时间戳当种子。
* 街机第 6 个键（MAME 的 `R`，SF2 重踢）目前还没有物理键。

---

## 9. 致谢与许可

* [retro-go](https://github.com/DynaMight1124/retro-go) megapack 分支 —— launcher、
  显示 / 音频 / 存储驱动
* [SDLPAL](https://github.com/sdlpal/sdlpal) —— 仙剑引擎
* [AdPlug](https://github.com/adplug/adplug) —— RIX / OPL2 音乐
* [retro-go-pro](https://github.com/pjcau/retro-go-pro) —— 这里的 mame-go 来源，
  以及 MAME 0.37b5（mame2000-libretro）

许可沿用上游：retro-go 是 GPLv2，SDLPAL 是 GPLv3，MAME 0.37b5 用它自己的 BSD 风格
许可。本仓库不附带任何 ROM 数据或游戏素材。
