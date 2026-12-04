# pal-go 音乐死机 第二轮排查 + mamerom 分区（2026-12-03 22:45）

## 一、mamerom 分区：确认之前没有，已补上

检查结果：`mame-go\components\mame2000\linker.lf` 里**没有** mamerom 内存区，
只有一条把 mame2000 的 .bss 放进 PSRAM 的映射。`main\main.c:502` 才是找分区的地方：

```c
part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "mamerom");
if (!part || mmap 失败) {
    RG_LOGW("mamerom partition unavailable, ROMs stay in PSRAM");
    return NULL;              // 大 ROM 区退回 PSRAM
}
```

之前的镜像里只有 nvs/otadata/phy_init 和 5 个 app，没有 DATA 子类型 0x40 的分区，
所以 `part == NULL`，所有 gfx/采样区都留在 PSRAM。PSRAM 一共 8 MB，
去掉 mame2000 的 .bss（约 550 KB，含 256 KB 的 rgb6_to_pen）和 Neo Geo 精灵页缓存，
再塞几十 MB 的 ROM 区就必然失败 —— 这就是大游戏跑不起来的直接原因。

新分区表（已生成 `pt_mamerom.bin`）：

| label | 类型 | 地址 | 尺寸 |
|---|---|---|---|
| nvs | data/2 | 0x009000 | 16 KB |
| otadata | data/0 | 0x00D000 | 8 KB |
| phy_init | data/1 | 0x00F000 | 4 KB |
| launcher | app/16 | 0x010000 | 1.5 MB |
| duke3d-go | app/17 | 0x190000 | 0.94 MB |
| openlara | app/18 | 0x280000 | 1.12 MB |
| pal-go | app/19 | 0x3A0000 | 2.5 MB |
| mame-go | app/20 | 0x620000 | 2 MB |
| **mamerom** | **data/64** | **0x820000** | **6 MB**（新增） |

选 6 MB 而不是 4 MB，是因为 Neo Geo 的 gfx 区（mslug 的 tiles 解码后约 5 MB 级）
4 MB 会切一半；6 MB 让 0x820000–0xE20000 都归它，整机镜像 14.125 MB，
仍在 16 MB flash 内。原有 5 个 app 的偏移一个没变，所以**只写分区表就生效**。

运行时行为：第一次进某个游戏时会把该游戏的 gfx/音频区从 zip 解出来写进 mamerom，
写完就 memcmp 确认；下次进同一个游戏内容一致就不再擦写（`main.c:512`）。
擦写 6 MB 的一次性代价是几秒，换来的是 ROM 区不占 PSRAM。

## 二、音乐死机：这版做了什么

上一版只把"切歌读卡"挪出回调，实测没有止住，说明还有别的通道。这版补两处硬防护：

### 1. SDL_LockAudio 现在是真锁（sdl12/audio.c）

原来是 `void SDL_LockAudio(void) {}`，等于没有锁。而 `AUDIO_PlayMusic()` 会
`AUDIO_Lock()` 之后改播放器结构体（`iNextMusic`、`FadeType`、`iRemainingFadeSamples`、
`rix->rewind()`），混音回调同时也在读写这些字段 —— 这就是典型的数据竞争，
状态被撕成半新半旧时会出现除零、长度算错、指针错位。

现在改为递归互斥量：
- 混音任务每次填缓冲前取锁、填完放锁
- 游戏线程 `AUDIO_Lock()` 会真的等当前这次填充结束
- 递归属性保证回调内部再调 `AUDIO_Lock()` 不会自锁

代价：切歌瞬间游戏线程要等一次缓冲（约 20 ms），换来的是不可能再读到半截状态。

### 2. 混音任务绝不允许碰 SD 卡（rix.cpp）

新增 `in_audio_task()`（判断当前任务名是否 `pal_audio`）。`rewindReInit()`
走 SD 兜底分支前先检查，若在混音任务里就直接返回，保持上一首的指针不动，
宁可短暂无声也不做 IO。这样"回调里 re-enter FATFS"这条路被物理封死。

### 3. 每 5 秒打一行诊断（sdl12/audio.c）

```
[AUDIO] cb=1234 int=95/60 psram=3900/3800 stack=12000
```

- `cb`：已完成回调次数，停住说明回调卡死
- `int` / `psram`：内部 RAM 与 PSRAM 的空闲/最大连续块
- `stack`：混音任务栈水位（字节），越靠近 0 越危险（32 KB 栈在 PSRAM）

### 4. 看门狗：卡死不再冻屏（sdl12/audio.c）

用户反馈"死机时停在游戏画面上"——这版 sdkconfig 是 `PANIC_PRINT_REBOOT`，
真 panic 会自己重启，所以**冻屏 = 有线程永久阻塞，不是异常**。
混音回调一卡住，后面每次 `SDL_LockAudio()` 都会把游戏线程挂死，画面就定住了。

新增 `pal_awdt` 任务（core 0，优先级 1，栈 3 KB）每 500 ms 检查一次：
回调进入时刻距现在超过 3 秒，打一行

```
E [AUDIO] mixer callback stuck 3120 ms (cb=517), restarting
```

然后 `esp_restart()`。**从"永久冻屏"变成"有日志的重启"**，日志里那行就是证据。


## 烧写

```
flash_pt_mamerom.bat
  0x8000    pt_mamerom.bin        新分区表（多了 6 MB mamerom）
  0x3a0000  pal-go\build\pal-go.bin   本版音乐修复（1,728,256 B）
```

mame-go 不用重烧（bin 没动）。NVS 不动。

## 抓崩溃现场

`watch_crash.bat`：开 900 秒串口记录到 `pal_run3.log`，边玩边抓。
死机时串口会打 `Guru Meditation Error: Core X panic'ed (...)` 加一段
`Backtrace: 0x...`，把那段发我，就能定位到具体函数，不用再猜。

## 还需要你确认的

1. 死机是**画面卡死**（还亮着）还是**黑屏重启**？两者根因不同：
   卡死更像死锁/无限循环，重启就是 panic 或看门狗。
2. 音乐是**中途自己没了**还是**一直有**直到死？无声之后再死，说明预载失败退化。
3. 死机时机：战斗、切场景、进菜单、还是纯走地图也会？
4. 卡上是什么牌子/速度的 SD？慢卡上 `mus.mkf`（8 MB）随机读会明显更久。
