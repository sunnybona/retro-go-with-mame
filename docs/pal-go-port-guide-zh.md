# 把《仙剑奇侠传 98 柔情版》搬上 ESP32-S3：`pal-go` 移植全过程

这篇是 `pal-go` 从零到能玩的完整记录，按时间顺序写：先搭骨架，再通显示、按键、存档，
最后是花掉最多时间的音频——尤其是"开音乐玩一会儿就画面定格"那条，前后修了三轮才收口。

结论先放这儿：

| 项目 | 结果 |
|---|---|
| 引擎 | SDLPAL（`sdlpal/sdlpal` @ `f485553`），改 10 个文件、+192 行 |
| 平台层 | 自己写的 SDL 1.2 垫片（`components/pal/sdl12`，5 个 `.c` + 1 个 `SDL.h`） |
| 二进制 | `pal-go.bin` 1,728,464 B（约 1.65 MiB），分区给 2.5 MB |
| 显示 | 引擎 320x200 8bpp → `RG_PIXEL_PAL565_LE` → 面板 320x240（FIT 缩放） |
| 音频 | 22050 Hz / 16 bit / 双声道，OPL2 软件合成（DBINT 核心），RIX 音乐 + 音效 |
| 存档 | 98 版 5 个槽位，`.rpg` 落在 SD 卡数据目录 |
| 帧率 | 30 fps 配置，S3 8 档超频（约 280 MHz）下流畅 |

---

## 1. 为什么走 SDL 1.2 垫片

SDLPAL 支持 SDL 1.2、SDL2 和 SDL3。这块板子上三条路都不通或都太重：

* **上游 SDL2 太重**：带一套完整的窗口/渲染器/事件子系统，在只有 8 MB PSRAM、
  内部 SRAM 又很紧的 S3 上没有意义。
* **retro-go 自己有一套显示/音频/输入/存储**（`rg_display`、`rg_audio`、`rg_input`、
  `rg_storage`），它已经是这块板子的"操作系统"。
* SDL 1.2 的 API 面小得多：引擎只用到 surface、palette、`SDL_Flip`、音频回调、
  键盘事件和 `SDL_RWops` 文件抽象。这些全部可以在一两百行 C 里接到 retro-go 上。

所以做法是：**把 SDLPAL 编在 SDL 1.2 模式，然后用一个本地垫片顶替 libSDL。**
`components/pal/pal_config.h` 第一行就做了断言——一旦 `SDL_VERSION_ATLEAST(2,0,0)`
成立就直接 `#error`，防止有人误把系统 SDL2 头文件塞进 include 路径。

---

## 2. 准备工作

需要的东西：

1. **游戏数据**（不含在仓库里，也不能随固件分发）：98 柔情版的 18 个数据文件，
   见 §11。用哪个版本很关键——DOS 95 版和 98 版的数据格式不同，本移植对应的是
   98 版（Windows 版资源，`.mkf` + `.rpg`）。
2. **SDLPAL 源码**：`git clone https://github.com/sdlpal/sdlpal`，固定在 `f485553`。
3. **ESP-IDF v5.3.x + Python 3.11**（本机是 `esp-idf-v5.3.5`）。
4. 一块已经能跑 retro-go launcher 的板子（显示、SD、按键先单独验过，再上引擎）。

顺序上有个很重要的经验：**先让 launcher 和 MAME/Duke 这类简单目标跑通**。显示时序、
SD 挂载、按键电平这些问题如果在移植引擎时才暴露，会跟引擎的 bug 缠在一起，很难分。

---

## 3. 目录骨架

`pal-go` 的布局刻意照抄 `duke3d-go` / `openlara`，这样整个目录可以直接丢进 retro-go
仓库根，不用改上游 CMake：

```
pal-go/
├── CMakeLists.txt              # 只写 COMPONENTS 列表，include ../base.cmake
├── sdkconfig                   # 由 IDF 生成，不入库
├── main/
│   ├── CMakeLists.txt
│   └── main.c                  # rg_system_init()，413 字节
└── components/pal/
    ├── CMakeLists.txt          # 源目录、include 路径、-Os、一堆 -Wno-error
    ├── pal_config.h            # 平台宏：分辨率、数据前缀、关掉的功能
    ├── include/pal.h           # 只暴露 pal_main()
    ├── src/pal.c               # 建任务、调用 SDLPAL 的 main()
    ├── port/port.c             # SDLPAL 要求的 UTIL_Platform_* 钩子
    ├── sdl12/                  # SDL 1.2 垫片
    │   ├── SDL.h               # 自己写的精简 SDL 头（14 KB）
    │   ├── core.c              # init/quit/error/计时/互斥
    │   ├── video.c             # surface、调色板、present（15 KB）
    │   ├── audio.c             # 混音任务、锁、看门狗（7 KB）
    │   ├── events.c            # GPIO → keysym，长按菜单（5 KB）
    │   └── rwops.c             # SDL_RWops → stdio
    └── sdlpal/                 # 引擎源码（含 adplug、timidity、sdl_compat）
```

`components/pal/CMakeLists.txt` 里的 include 顺序是有讲究的：`sdl12` 排在 `sdlpal`
前面，保证 `#include "SDL.h"` 命中的是垫片而不是别的头；`sdlpal/sdl_compat` 放在
`sdlpal` 之后，作为引擎内部兼容层的兜底。

编译选项给了一长串 `-Wno-error=...`：SDLPAL 是 1990 年代风格的代码，格式串、
指针符号、隐式声明这类警告成百上千，`-Os` 下都会变成错误。与其改源码，不如在
组件级把这类警告降级——但**没有** `-w` 一把全关，真正的 `-Werror=implicit-function-declaration`
之外的错误仍然会拦住编译。

---

## 4. 第一步：平台配置 `pal_config.h`

这个文件决定引擎"长什么样"，是移植的第一个开关。关键几行：

```c
#define PAL_PREFIX          "/sd/roms/sdlpal/"
#define PAL_SAVE_PREFIX     "/sd/retro-go/saves/sdlpal/"

#define PAL_DEFAULT_WINDOW_WIDTH    320
#define PAL_DEFAULT_WINDOW_HEIGHT   200
#define PAL_VIDEO_INIT_FLAGS        (SDL_SWSURFACE | SDL_FULLSCREEN)
#define PAL_SDL_INIT_FLAGS          (SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_NOPARACHUTE)
#define PAL_FORCE_UPDATE_ON_PALETTE_SET

#define PAL_HAS_OGG 0
#define PAL_HAS_MP3 0
#define PAL_HAS_NATIVEMIDI 0
#define PAL_HAS_MOUSE 0
#define PAL_HAS_TOUCH 0
#define PAL_HAS_CONFIG_PAGE 0
```

几个决定值得说明：

* **分辨率定 320x200**，不是 640x400。仙剑 98 原生就是 320x200，S3 的算力和
  PSRAM 带宽都不适合再按 2 倍渲染再缩。320x200 交给 `rg_display` 做 FIT，
  纵向留 20 像素黑边，字仍然清楚。
* **`PAL_PREFIX` 指向 SD 卡**：引擎按这个前缀拼 `map.mkf`、`m.msg` 之类的路径，
  所以数据必须放在 `/sd/roms/sdlpal/`。
* **关掉 OGG / MP3 / NativeMIDI**：98 版的音乐是 RIX（OPL2），只需要 AdPlug；
  把这三个解码器留下只会白占 flash 和内存。
* **`PAL_FORCE_UPDATE_ON_PALETTE_SET`**：仙剑大量靠换调色板做淡入淡出和场景切换。
  不打开这个宏，`SDL_SetPalette` 之后画面不会重绘，会出现"切场景后颜色不对"。
* **`PAL_HAS_PLATFORM_SPECIFIC_UTILS 1`**：把 `UTIL_Platform_*` 交给 `port/port.c`。

`port/port.c` 只有 1.5 KB，但它决定了引擎的音画参数：

```c
gConfig.fFullScreen = TRUE;
gConfig.dwScreenWidth = PAL_DEFAULT_WINDOW_WIDTH;
gConfig.iSampleRate = 22050;
gConfig.iAudioChannels = 2;
gConfig.dwAudioBufferSize = 512;

gConfig.eOPLCore = OPLCORE_DBINT;
gConfig.eOPLChip = OPLCHIP_OPL2;
gConfig.iOPLSampleRate = 22050;   /* 必须等于输出采样率 */
gConfig.iMusicVolume = 70;
gConfig.iSoundVolume = 100;
gConfig.iResampleQuality = 1;
```

**OPL 采样率必须和输出采样率相等。** OPL2 模拟的开销随采样率线性增长，而且一旦
两者不等，引擎会额外挂一条每声道重采样器；22050 == 22050 时这条路径整个跳过。

---

## 5. 第二步：SDL 1.2 垫片怎么写

垫片要顶住引擎真正调用到的接口。判断"哪些必须实现"的办法很直接：先编一遍，
让链接器把未定义符号全部报出来，再照着补。实际补完是这些：

| 模块 | 接口 | 接到哪 |
|---|---|---|
| `core.c` | `SDL_Init/Quit`、`SDL_GetTicks`、`SDL_Delay`、`SDL_SetError/GetError`、`SDL_CreateMutex` 系列、`SDL_GetPerformanceCounter` | `esp_timer`、FreeRTOS、`rg_task_delay` |
| `video.c` | `SDL_SetVideoMode`、`SDL_CreateRGBSurface(From)`、调色板四件套、`SDL_Flip/UpdateRect(s)`、`SDL_BlitSurface`、`SDL_FillRect`、`SDL_SoftStretch`、`SDL_SaveBMP/LoadBMP_RW` | `rg_display_submit`、`rg_surface` |
| `audio.c` | `SDL_OpenAudio`、`SDL_PauseAudio`、`SDL_LockAudio/UnlockAudio`、`SDL_BuildAudioCVT/ConvertAudio` | `rg_audio_submit` |
| `events.c` | `SDL_PumpEvents`、`SDL_PollEvent`、`SDL_GetKeyState`、`SDL_PushEvent` | `rg_input_read_gamepad`、`rg_gui_*menu` |
| `rwops.c` | `SDL_RWFromFile`、`SDL_RWFromConstMem`、`SDL_RWread/seek/tell/size/close` | `stdio`（`/sd` 已由 `rg_storage` 挂载） |

### 5.1 显示：把 8bpp 表面直接交出去

引擎的画面是一块 8 位索引色 surface（320x200，每像素 1 字节）。如果在这里做
"索引→RGB565"的逐像素转换，CPU 会被吃满；正确做法是**把索引图和 256 色调色板
一起交给显示驱动**：

```c
*d = (rg_surface_t){
    .width  = screen->w,
    .height = screen->h,
    .stride = screen->pitch,
    .format = screen->format->BitsPerPixel == 8 ? RG_PIXEL_PAL565_LE : RG_PIXEL_565_LE,
    .palette = g_pal565,          /* 调色板变化时才重算 */
    .data   = screen->pixels,
};
rg_display_submit(d, 0);
```

三个细节：

1. **`g_desc[4]` 轮转**：`rg_display_submit` 是异步的，DMA 还在读上一帧时引擎可能
   已经开始改 `screen->pixels`。四个描述符轮流用，配合显示驱动的双缓冲，能避开
   大部分撕裂；真要严格同步就得加 `rg_display_sync()`，但那会掉帧，权衡后没加。
2. **调色板脏标记 `g_palDirty`**：`SDL_SetPalette` / `SDL_SetPaletteColors` 只在
   真的改了颜色时置位，`present()` 里才重算 256 项 RGB565 表。仙剑换调色板很频繁，
   这一层缓存省下的就是淡入淡出的流畅度。
3. **`SDL_UpdateRect` 忽略矩形参数**：引擎经常只报一个小矩形（比如对话框），但这里
   全屏提交。原因是面板是 SPI 直刷、没有局部刷新加速，算矩形裁剪的开销比省下的
   传输还大。

### 5.2 按键：把"长按出菜单"做成不泄漏

retro-go 的惯例是 MENU / OPTION 长按 500 ms 弹出自己的菜单（存档、金手指、退出）。
难点在于：短按要送给游戏（逃跑 / 重复），长按要拦下来，而且**弹出菜单时不能顺手
把一次按键漏进游戏里**。

做法是"延迟到松手才发键"：

```c
#define SYSTEM_MENU_HOLD_US 500000
```

* 按下 MENU 时只记时间，**不立刻发 `SDLK_q`**。
* 一直按到 500 ms → 标记 `menu_long`，调 `rg_gui_game_menu()`；同时把当前按下的
  所有位记进 `suppressed`。
* 如果没到 500 ms 就松手 → 这时才 `tap_key(SDLK_q)`（按下+抬起各一次）。
* `suppressed &= pad` 让"弹菜单时按住的那几个键"在松手前一直被屏蔽，菜单关掉之后
  也不会突然触发一次游戏动作。

完整映射（`events.c` 里的 `g_mapping`）：

| retro-go | keysym | 仙剑里的作用 |
|---|---|---|
| UP/DOWN/LEFT/RIGHT | `SDLK_UP/DOWN/LEFT/RIGHT` | 走位、菜单选择 |
| A | `SDLK_RETURN` | 确认 / 对话 / 调查 |
| B | `SDLK_ESCAPE` | 取消 / 打开游戏内菜单 |
| START | `SDLK_a` | 自动战斗 |
| SELECT | `SDLK_s` | 状态 |
| MENU | `SDLK_q`（短按） | 逃跑 |
| OPTION | `SDLK_r`（短按） | 重复 |

这套映射跟上游 libretro 版 SDLPAL 一致，不要随意改：仙剑的战斗指令就是靠
Q（逃跑）、R（重复）、A（自动）这几个字母键触发的。

### 5.3 文件：`SDL_RWops` 就是 `FILE*`

引擎读 `.mkf` 用的是 `SDL_RWFromFile`，存档用的也是同一套。垫片里没有任何特殊逻辑，
`rw_priv_t` 里放一个 `FILE*`，`seek/tell/size` 转成 `fseek/ftell`，内存版
（`SDL_RWFromConstMem`）单独走一段指针算术。**唯一要注意的是同时打开的文件数**：
仙剑会同时开十几个 `.mkf`，`rg_storage.c` 的 `max_files` 因此从 4 调到 20，
调小会在挂载阶段直接失败。

### 5.4 音频骨架（问题在 §9）

```c
g_mixbuf = calloc(1, 512 * 2 * sizeof(int16_t));       /* 512 帧立体声 */
xTaskCreatePinnedToCoreWithCaps(audio_task, "pal_audio",
                                32768, NULL, 7, &g_task, 1, MALLOC_CAP_SPIRAM);
```

混音任务跑 **core 1、优先级 7、栈在 PSRAM**；游戏逻辑跑 core 0。分开核是有意的：
OPL2 模拟是纯 CPU 活，跟渲染抢同一个核会直接掉帧。栈给 32 KB 也是被迫的——
OPL2 模拟器加 RIX 解码器的深调用链，8 KB 栈必炸。

---

## 6. 第三步：内存怎么分

S3 有两块内存，用错了就是"能编译、一跑就崩"：

* **内部 SRAM**（约 512 KB，其中一部分被 WiFi/BT 栈和 IDF 占掉）：快，但极少。
* **8 MB 八线 PSRAM**：大，但随机访问慢，也不适合做频繁调用的栈。

移植过程中搬了三次东西，每次都是被真机崩出来的：

### 6.1 `PAL_LARGE` → PSRAM 的 `.bss`

SDLPAL 用 `PAL_LARGE` 修饰那些"可能很大、不能放栈上"的局部缓冲
（`PAL_ShowFBP` 里能到 128 KB）。上游这个宏在非 Windows 平台上是空的，
结果这些缓冲真的落在任务栈上，一进战斗画面就栈溢出。

```c
# ifdef ESP_PLATFORM
#  include <esp_attr.h>
#  define PAL_LARGE EXT_RAM_BSS_ATTR static
# else
#  define PAL_LARGE
# endif
```

改成"静态 + 放外部 RAM 段"，既不上栈，也不占内部 SRAM。

### 6.2 字体表：2.29 MB 搬进 PSRAM

`font.c` 默认把整个 Unicode 基本平面做成 `unicode_font[65536][32]`，光这一张表
就是 **2 MB**；再加 `font_width`（64 KB）和 `font_offset_x/y`（各 64 KB），
合计约 **2.29 MB**。这东西放内部 SRAM 是不可能的，而原来的写法是静态数组，
链接时直接算进 `.bss`，把内部 RAM 挤爆。

改法是**改成指针 + 运行时从 PSRAM 分配**：

```c
#define FONT_CHARS 65536
unsigned char (*unicode_font)[32] = NULL;
unsigned char *font_width = NULL;

unicode_font = rg_alloc(FONT_CHARS * 32, MEM_SLOW);
font_width   = rg_alloc(FONT_CHARS, MEM_SLOW);
font_offset_x = rg_alloc(FONT_CHARS, MEM_SLOW);
font_offset_y = rg_alloc(FONT_CHARS, MEM_SLOW);
```

顺带修了上游一个真 bug：`sizeof(unicode_font)/sizeof(unicode_font[0])` 在指针化
之后就变成 1（或 0），所有字形都会被判越界跳过。所以判断统一换成 `w < FONT_CHARS`。

### 6.3 重采样器的查找表

`resampler.c` 里 `sinc_lut`、`window_lut`、`cubic_lut` 三张表原来是静态数组，
加起来几十 KB，在内部 SRAM 里跟音频缓冲抢位置。改成 `rg_alloc(..., MEM_SLOW)`
在 `resampler_init()` 里一次性铺到 PSRAM——只读表放慢内存没有代价。

### 6.4 两块 32 KB 栈，一个在里一个在外

| 任务 | 核 | 优先级 | 栈 | 位置 | 原因 |
|---|---|---|---|---|---|
| `sdlpal`（引擎） | 0 | 5 | 32 KB | 内部 RAM | 调用极密，PSRAM 栈会明显变慢 |
| `pal_audio`（混音） | 1 | 7 | 32 KB | PSRAM | OPL2 + RIX 深调用，内部 RAM 放不下 |
| `pal_awdt`（看门狗） | 0 | 1 | 3 KB | 内部 RAM | 必须永远能跑起来 |

---

## 7. 第四步：入口与启动顺序

`main/main.c` 一共三十来行：

```c
void app_main(void)
{
    rg_app_t *app = rg_system_init(&(const rg_config_t){
        .sampleRate = 22050,
        .frameRate  = 30,
        .storageRequired = true,
        .romRequired = false,          /* 仙剑不需要从 launcher 选 ROM */
        .mallocAlwaysInternal = 1,
    });
    pal_main();
    RG_PANIC("Never reached");
}
```

`romRequired = false` 是个实用细节：仙剑没有"卡带"概念，数据是固定目录，
所以 launcher 里点进去就直接启动，不用先选文件。代价是 launcher 的 ROM 选择器
对这个 app 不生效——存档要靠游戏内菜单。

`components/pal/src/pal.c` 负责把引擎搬进独立任务：

```c
static void pal_task(void *arg)
{
    char *argv[] = {"sdlpal", NULL};
    int rc = main(1, argv);        /* SDLPAL 自己的 main() */
    rg_system_exit();
    vTaskDelete(NULL);
}

xTaskCreatePinnedToCore(pal_task, "sdlpal", 32768, NULL, 5, NULL, 0);
```

为什么要再套一层任务？因为 IDF 的 `app_main` 任务栈只有 3.5 KB 左右，引擎的
初始化链（读 `.mkf`、建字体、起音频、载入存档）随便就超过这个量。

---

## 8. 第五步：音频参数的取舍

这一段没有玄学，全是"在这块板子上哪个参数最省"：

| 参数 | 值 | 理由 |
|---|---|---|
| `iSampleRate` | 22050 | MAX98357 + I2S 完全够，44.1k 只会让 OPL 开销翻倍 |
| `dwAudioBufferSize` | 512（垫片里），引擎下限 1024 | 太小会断续且伤堆，`audio.c` 里加了 `<1024 → 1024` 的兜底 |
| `eOPLCore` | `OPLCORE_DBINT` | 整数运算的双核 OPL，比浮点版快一截 |
| `iOPLSampleRate` | 22050 | 与输出相等，省掉重采样器 |
| `iResampleQuality` | 1 | 最低档，实测听不出差别，CPU 省很多 |
| `iMusicVolume` / `iSoundVolume` | 70 / 100 | 音乐低一点，音效（刀剑、脚步）更清楚 |
| 混音任务优先级 | 7（高于引擎的 5） | 音频必须准时，宁愿游戏掉一帧也不能爆音 |

`palcfg.c` 里还有一行刻意的改动：`gConfig.iLogLevel = LOGLEVEL_MAX`。SDLPAL 的
`UTIL_LogOutput` 在低级别下会往串口打大量文本，115200 的串口打一行就是几毫秒，
在 30 fps 的循环里是实打实的卡顿。日志只能在开发阶段开。

---

## 9. 第六步：音乐死机，三轮排查

这是整个移植里最花时间的部分，也是最有参考价值的部分。现象很怪，值得完整记下来。

### 9.1 第一幕：AVI 黑屏

一进游戏（按开始新游戏）就黑屏。原因是开场动画 `3.avi`：S3 上 AVI 解码 + 缩放
撑不住，而且解码失败后画面停在黑帧上，看起来就是"死机"。

处理：`palcfg.c` 里把配置项硬性覆盖掉——

```c
gConfig.fEnableAviPlay = FALSE;   /* AVI decode too heavy for S3, always off */
```

注意是**覆盖配置文件**而不是改默认值：`pal.cfg` 是 SD 卡上的，用户随时可能改回来。

### 9.2 第二幕：一开音乐就死

关掉 AVI 之后，"无音乐版"跑得很稳，速度也不错。于是开始加音乐，结果：

* 开音乐 → 玩一段时间（几分钟）画面定格；
* 断电重开 → 再玩，**死得更快**；
* 只开音效（关 BGM）→ 一直正常。

"断电重启后死得更快"这个细节很关键：说明不是一次性初始化错误，而是**运行中
累积的状态坏了**。当时的第一假设是 RIX 解码器在 `calloc` 拿不到内存时没判空，
或者子曲边界越界写坏了堆。

第一轮修复（后来被真机否定）：

* 给 `CrixPlayer` 加双槽预载缓存，子曲提前读进 RAM；
* 所有 `calloc` 加判空，失败就 `music_on = 0; play_end = 1;` 退出播放；
* `rix_proc()` 的循环条件改成先判 `I < length - 1` 再读 `rix_buf[I]`。

编译、烧写、测试——**还是死，而且更快**。第一轮假设错了。

### 9.3 第三幕：关键观察——画面定格，不是重启

用户补了一句："死机时停留在死机时的游戏画面。"

这一句把方向彻底改了。那个构建里 `CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT=y`，
如果是 panic（非法访问、断言、栈溢出），芯片会自动重启，屏幕上会出现复位后的
launcher，而不是停在游戏画面。**停在最后一帧 = 挂死（hang），不是崩溃。**

挂死在这个系统里只有几个可能的阻塞点：SPI 总线、显示驱动、SD 卡（FATFS 卷锁）、
音频 I2S。而"只有开音乐才死"把范围缩到最后一个。

推理链是这样的：

1. 音乐走 RIX → AdPlug → `CrixPlayer::rewindReInit()`。上游实现里，这个函数
   **每次换子曲都要 `fseek` + `fread` 从 `mus.mkf` 读数据**。
2. 这个函数是在**混音回调**里被调用的，也就是跑在 `pal_audio` 任务里。
3. 与此同时，游戏任务（core 0）也在读 SD 卡（地图、对话、战斗数据）。
4. `rg_storage` 的 FATFS 有一个卷级互斥。音频任务在回调里等这个锁，而游戏
   任务在等别的东西（或者反过来）→ 死锁。游戏任务被永久阻塞，画面自然定格。

再往下查，发现一个更基础的错误：垫片里 `SDL_LockAudio` / `SDL_UnlockAudio`
**原来是空函数**。SDLPAL 的 `AUDIO_PlayMusic` 会在混音回调读播放器结构
（`iNextMusic`、淡入淡出计数、RIX 的 `FILE*`）的同时改写它——没有锁，读到的
就是半写状态，`FILE*` 甚至可能已经被 `fclose` 掉。

第二轮修复，三件事一起做：

**(1) 锁变成真的，而且必须是递归锁**

```c
g_lock = xSemaphoreCreateRecursiveMutex();

void SDL_LockAudio(void)   { xSemaphoreTakeRecursive(g_lock, portMAX_DELAY); }
void SDL_UnlockAudio(void) { xSemaphoreGiveRecursive(g_lock); }
```

引擎会在回调内部再调一次 `AUDIO_Lock()`（嵌套），普通互斥量在这里会自锁死，
所以只能递归。同时把回调本身也包在锁里：

```c
if (xSemaphoreTakeRecursive(g_lock, portMAX_DELAY) == pdTRUE) {
    g_cb_enter = SDL_GetTicks();
    g_spec.callback(g_spec.userdata, (Uint8 *)g_mixbuf, ...);
    g_cb_enter = 0;
    g_cb_count++;
    xSemaphoreGiveRecursive(g_lock);
}
```

**(2) 混音回调里绝对不碰 SD 卡**

`adplug/rix.cpp` 里加了硬规则：

```c
static bool in_audio_task(void)
{
    char *name = pcTaskGetName(NULL);
    return name && strncmp(name, "pal_audio", 9) == 0;
}
```

`rewindReInit()` 的 SD 兜底分支开头直接 `if (in_audio_task()) return;`——
宁可这一段没声音（听感上是一小段静音），也不冒险重入 FATFS。

那音乐从哪来？游戏线程（core 0）提前把下一段子曲读进 RAM：`RIX_Play()` 里
调 `pRixPlayer->rix->preload(iNumRIX)`，`preload()` 用两个槽轮流装填，
只读槽位号通过 `volatile` + `__sync_synchronize()` 发布，混音任务永远只读
**当前没在写的那个槽**。这样切换子曲是纯内存操作，`fread` 发生在游戏线程里。

**(3) 数据校验**

预载时校验子曲头：`index <= 0 || index2 <= index || length < 0x20 ||
length > 512 KB` 一律拒掉；`rewindReInit()` 里如果 `rix_buf == NULL ||
length < 0x20` 就直接停播，不再往下解析。上游那个 `memset(rix_buf, 0,
sizeof(rix_buf))` 也是个经典错误——`sizeof` 一个指针只有 4 字节，
原本想清零整块缓冲。改成 `calloc(1, length + 1)`。

第三轮（保险）：**把"定格"变成"可观测的重启"**

即使上面的推理都对，也不能保证现场不再出现别的阻塞。所以加了一个看门狗任务：

```c
static void audio_watchdog(void *arg)          /* core 0, prio 1, 栈 3 KB */
{
    while (1) {
        rg_task_delay(500);
        uint32_t entered = g_cb_enter;         /* 进入回调时置时间戳 */
        if (entered != 0 && (uint32_t)(SDL_GetTicks() - entered) > 3000) {
            RG_LOGE("[AUDIO] mixer callback stuck %u ms (cb=%u), restarting", ...);
            rg_task_delay(100);
            esp_restart();
        }
    }
}
```

单次回调超过 3 秒（正常是 20 毫秒级）就认为混音器卡住：打一行日志再重启。
好处是**卡死从"机器变砖、什么都不打印"变成"有明确原因的重启"**，下次再出问题
串口里会直接告诉你卡在哪。

另外每 5 秒打一行体检日志，判断音频是否"活着"最快的方法就是看 `cb` 有没有涨：

```
[AUDIO] cb=1234  int=95/60  psram=3900/3800  stack=12000
```

（`int` / `psram` 是"剩余/最大连续块"，单位 KB。内部 RAM 跌到 60 以下就要警惕。）

### 9.4 这三轮下来的经验

1. **混音回调里不能有任何阻塞操作**，尤其是文件 I/O。所有数据准备放到游戏线程，
   回调只做纯计算。
2. **锁要么真做，要么别写**。空实现的 `SDL_LockAudio` 比没有还糟——引擎以为
   自己安全了。
3. **先分清"崩"和"挂"**。panic 会自动重启，画面停在原地就是挂死，排查方向完全
   不同。这一条省了很多时间。
4. **给不可预测的阻塞留个看门狗**。定位不了根因的时候，至少让它可观测、可恢复。

---

## 10. 第七步：注册进 launcher

一个 app 要出现在 retro-go 的界面上，要改三处：

**(1) `rg_tool.py` 的 `APP_PARTITIONS`** —— 加分区和大小：

```python
'pal-go':  [0, 16, 2621440],   # 2.5 MB
```

`launcher` 也从 1 MB 提到 1.5 MB（多出来的 tab 和封面图要占地方）。

**(2) `launcher/main/applications.c`** —— 一行注册：

```c
application("Sword and Fairy", "sdlpal", "pal", "pal-go", 0);
```

四个参数是"显示名 / ROM 目录名 / 扩展名 / 程序名"。扩展名写 `pal` 只是个形式，
因为 `pal-go` 的 `romRequired` 是 `false`，launcher 不会真的去挑文件。

**(3) 主题素材** —— 放三张 PNG 到 `themes/default/`：

```
background_sdlpal.png   # 列表背景（8266 B）
banner_sdlpal.png       # 顶部横幅（980 B）
logo_sdlpal.png         # 小图标（1074 B）
```

然后跑一次生成脚本，把图片内嵌进 C 数组：

```bat
python tools\gen_images.py
```

它会重写 `launcher/main/images.c`（这一步会把所有主题图重新序列化，diff 会很大，
属正常）。图片必须是调色板 PNG 或能被转换成 `binfile_t` 的格式，尺寸也别乱给，
launcher 按固定槽位取。

---

## 11. 第八步：SD 卡数据怎么摆

```
/sd/roms/sdlpal/
├── abc.mkf      ball.mkf    data.mkf    f.mkf      fbp.mkf
├── fire.mkf     gop.mkf     map.mkf     mgo.mkf    mus.mkf
├── pat.mkf      rgm.mkf     rng.mkf     sss.mkf    sounds.mkf
├── word.dat     m.msg
└── pal.pal                    # 空的入口文件
```

* 一共 18 个数据文件，约 30 MB，**不随仓库分发**，需要自备正版数据。
* `pal.pal` 是个空文件：launcher 的目录扫描需要至少一个匹配扩展名的文件才能
  把这一项识别成"可启动"，引擎自己并不读它。
* 存档：98 版的 `.rpg`（5 个槽）实测落在数据目录下，也就是
  `/sd/roms/sdlpal/`；`PAL_SAVE_PREFIX` 另指向 `/sd/retro-go/saves/sdlpal/`。
  两个路径都在 `pal_config.h` 里，按需统一。
  **换卡或删数据前先把这个文件拷出来**，5 个槽都在里面。

---

## 12. 第九步：编译、烧写、验收

```bat
rem 只编 pal-go
python rg_tool.py build pal-go --target esp32-s3-devkit

rem 或走封装脚本
scripts\build_app.bat pal-go
```

烧写走单 app，不动分区表和 NVS：

```bat
scripts\flash.bat COM3 pal-go
```

验收清单（按顺序看，任何一条不过就先解决它）：

1. 串口有 `SDLPAL platform init: 320x200 @22050Hz`。
2. 有 `SDL_SetVideoMode 320x200@8`，之后进标题画面，**不黑屏**（AVI 已关）。
3. 五秒一行 `[AUDIO] cb=...`，`cb` **一直在涨**；不涨就是混音器没跑。
4. 进新游戏，走到有背景音乐的场景（比如客栈、夜晚的野外），音乐和音效都在。
5. 连续玩 15 分钟以上不断电，画面不 freeze；期间 `cb` 持续增长，内部 RAM 不持续下降。
6. 存档 → 退出 → 重进，能读到存档。
7. 长按 MENU 500 ms 出 retro-go 菜单（存档、重启、退出都能用），短按则角色逃跑。

---

## 13. 踩坑总表

| 现象 | 根因 | 处理 |
|---|---|---|
| 进游戏黑屏 | 开场 AVI 解码失败停在黑帧 | `fEnableAviPlay = FALSE`（覆盖配置） |
| 切场景后颜色不对 | 换调色板没触发重绘 | 开 `PAL_FORCE_UPDATE_ON_PALETTE_SET` |
| 一进战斗就崩 | `PAL_LARGE` 缓冲落在任务栈上 | 改成 `EXT_RAM_BSS_ATTR static` |
| 链接后内部 RAM 爆 | 字体表 2.29 MB 静态占 `.bss` | 指针化 + `rg_alloc(MEM_SLOW)` |
| 字形全部不显示 | 指针化后 `sizeof(ptr)` 判断失效 | 统一改成 `w < FONT_CHARS` |
| SD 挂载失败 | 引擎同时开 18 个文件，`max_files=4` | `rg_storage.c` 提到 20 |
| 开音乐几分钟后画面定格 | 混音回调里 `fread` 抢 FATFS 卷锁，且音频锁是空实现 | 递归锁 + 预载 + `in_audio_task()` 禁止读卡 |
| 断电重启后死得更快 | 运行中状态累积损坏（堆/文件句柄） | 数据校验 + 停播兜底 + 看门狗 |
| 音乐卡顿、爆音 | 混音任务优先级低于引擎 | 混音 prio 7 > 引擎 prio 5，分核 |
| 声音断续 | `dwAudioBufferSize` 太小 | 引擎侧兜底 `<1024 → 1024` |
| 串口刷屏导致掉帧 | SDLPAL 日志级别太低 | `iLogLevel = LOGLEVEL_MAX`（发布版） |

---

## 14. 还能再往下做的

* **字体裁剪**：现在 Unicode 基本平面整张 2 MB 常驻 PSRAM。仙剑只用到几千个汉字，
  改成按 `.mkf` 实际用到的码位做稀疏表，能省 1.8 MB 左右——对后续要塞更多模拟器
  的分区布局有意义。
* **RIX 缓存常驻**：`preload` 的双槽现在是"用到才装"，把整首曲子的所有子曲
  一次性装进 PSRAM（一首通常几百 KB），可以消掉切曲时那一下空档。
* **AVI**：想恢复开场动画只能上硬解或降分辨率预转，S3 软解没有性价比。
* **存档缩略图**：launcher 的存档菜单可以读 `.rpg` 里的场景号画一张小图，
  纯锦上添花。

---

## 15. 许可与数据来源

* SDLPAL 是 GPLv3，本移植修改的 10 个文件同样在 GPLv3 下。
* AdPlug（RIX / OPL2）按其原许可。
* **本仓库和固件里没有任何游戏数据**。`.mkf`、`.rpg`、`.pal` 都需要用户自备
  合法副本，放在自己 SD 卡上；仓库里只有代码、文档和脚本。

修改过的 10 个文件（相对上游 `f485553`）：

```
common.h        PAL_LARGE → EXT_RAM_BSS_ATTR
font.c          字体表指针化 + PSRAM 分配 + 越界判断修正
resampler.c     三张 LUT 移到 PSRAM
audio.c         音乐开关注释 + 缓冲下限兜底
palcfg.c        AVI 强制关闭、日志静音、重采样质量固定
rixplay.cpp     换曲前调用 preload()
adplug/rix.cpp  双槽预载、in_audio_task() 禁读卡、数据校验
adplug/rix.h    预载槽位成员
game.c / uigame.c  注释与空行（跟踪代码用）
```
