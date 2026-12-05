# Retro-Go on a 44-pin ESP32-S3 handheld

A pocket handheld built around a **44-pin ESP32-S3 N16R8 core board**, a 2.4"
320x240 ST7789 panel, an I2S DAC amp, a micro SD slot and a 15-key pad. This
branch of [retro-go](https://github.com/DynaMight1124/retro-go) turns that pile
of parts into a working retro handheld and adds two things the upstream
`esp32-s3-devkit` target does not have:

* **Sword and Fairy / 仙剑奇侠传 98 柔情版** through an SDLPAL port (`pal-go`)
* **Arcade and Neo Geo** through MAME 0.37b5 / mame2000 (`mame-go`), with the
  ROM regions cached in a dedicated 6 MB flash partition

中文说明见 [README_zh.md](README_zh.md)。上游原本的说明保留在
[README_upstream.md](README_upstream.md)。

Verified on real hardware: Sword and Fairy boots, plays with music and effects,
saves to SD; MAME boots, the long-press menu works, and mid-size arcade ROMs
run at a playable speed (~280 MHz overclock).

---

## 1. What is in the image

| Tab | App | Partition | Size | ROM folder |
|---|---|---|---|---|
| Duke Nukem 3D | `duke3d-go` | app/17 | 0.94 MB | `/sd/roms/duke3d` |
| Tomb Raider | `openlara` | app/18 | 1.12 MB | `/sd/roms/openlara` |
| Sword and Fairy | `pal-go` | app/19 | 2.5 MB | `/sd/roms/sdlpal` |
| Arcade (MAME) | `mame-go` | app/20 | 2 MB | `/sd/roms/arcade` |
| Neo Geo | `mame-go` | app/20 | shared | `/sd/roms/neogeo` |
| ROM cache | — | data/0x40 `mamerom` | 6 MB | written by `mame-go` |

Launcher, bootloader and NVS live below 1.5 MB. The full image is 14.125 MB of
a 16 MB chip.

`pal-go` and `mame-go` ship code only: no game data, no ROMs and no copyrighted
assets are embedded in this repository or in the firmware.

---

## 2. Hardware

### 2.1 Parts

| Part | Note |
|---|---|
| ESP32-S3 core board, 44-pin, **N16R8** | 16 MB flash + 8 MB octal PSRAM |
| 2.4" ST7789 240x320 SPI module | 3.3 V, no touch needed |
| MAX98357A I2S amp | 4 Ω 3 W speaker |
| micro SD socket on SPI | its own bus (SPI3) |
| 6x6x5 tactile switches x15 | active low, internal pull-up |
| TP4056 Type-C charge/protect module | 1S Li-ion, 1 A |
| Li-ion cell | 3.7 V, 1000-2000 mAh |

### 2.2 Display - ST7789 on SPI2

| Panel | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL / CLK | GPIO48 |
| SDA / MOSI | GPIO12 |
| RES / RST | GPIO3 |
| DC / RS | GPIO47 |
| CS | GPIO14 |
| BLK / LED | GPIO39 (PWM dimming) |

Driver: `components/retro-go/drivers/display/st7789.h`, selected by
`RG_SCREEN_DRIVER 1`; bus at 80 MHz. If the colours look inverted flip
`RG_SCREEN_RGB_BGR`, if the picture is sideways change `RG_SCREEN_ROTATION`.

### 2.3 Audio - MAX98357A on I2S

| Amp | ESP32-S3 |
|---|---|
| VIN | 5 V (louder) or 3V3 |
| GND | GND |
| BCLK | GPIO41 |
| LRC / WS | GPIO42 |
| DIN | GPIO40 |
| SD | tie to 3V3 (low = mute) |
| GAIN | floating 9 dB, GND 15 dB, VDD 3 dB |

`RG_AUDIO_USE_EXT_DAC 1` routes retro-go's audio to this external I2S DAC
instead of the internal one.

### 2.4 SD card on SPI3

| Socket | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CS | GPIO10 |
| MOSI / CMD | GPIO11 |
| CLK / SCK | GPIO13 |
| MISO / DAT0 | GPIO9 |

`RG_STORAGE_SDSPI_HOLD_CS` keeps CS high outside transactions, which the S3
needs or the card drops off the bus between transfers.

### 2.5 Keys - active low, internal pull-up, other side to GND

| Function | GPIO | Sword and Fairy | MAME |
|---|---|---|---|
| UP | 7 | up | up |
| DOWN | 46 | down | down |
| LEFT | 45 | left | left |
| RIGHT | 6 | right | right |
| A | 15 | confirm / talk | button 1 |
| B | 5 | cancel / game menu | button 2 |
| START | 17 | auto battle | start |
| SELECT | 16 | status | select (coin) |
| MENU | 18 | tap = flee (Q), hold 500 ms = retro-go menu | tap = button 4, hold = retro-go menu |
| OPTION | 8 | tap = repeat (R), hold 500 ms = retro-go menu | tap = button 5 |

GPIO45 and GPIO46 are strapping pins: do not hold LEFT/DOWN at power-up.

`mame-go` also carries per-game rows for Double Dragon II and Street Fighter II
(six-button fighters need low punch/kick on B and a kick row on SELECT), and
START doubles as button 3 as on the original cabinet wiring.

### 2.6 Battery sense

| Sense | ESP32-S3 |
|---|---|
| battery + via two equal resistors | GPIO4 (ADC1_CH3, 2x divider) |

3500-4200 mV maps to 0-100 %. TP4056 `OUT+ / OUT-` feed the board 5 V and GND.

### 2.7 Keep away from

GPIO26-37 (octal PSRAM / flash), GPIO19/20 (USB), GPIO0 (BOOT), GPIO43/44
(UART). GPIO38 drives the status LED.

---

## 3. Flash layout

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

`mamerom` is not a filesystem. `mame-go` maps it with `esp_partition_mmap`,
writes each game's gfx/sample region once, then compares on later boots, so the
second start of the same game costs nothing. Without it everything lands in
PSRAM and CPS2 / Neo Geo sized ROM sets fail on memory.

6 MB rather than 4 MB because a Neo Geo tile set decodes to roughly 5 MB; 4 MB
would split one game across flash and PSRAM.

---

## 4. Build

Requirements: **ESP-IDF v5.3.x**, Python 3.11. The helper scripts are Windows
`.bat`; the same commands work anywhere once IDF is exported.

```bat
git clone https://github.com/sunnybona/retro-go-with-mame.git retro-go
cd retro-go
git checkout s3-handheld

rem edit the two paths at the top of scripts\env.bat if your IDF is elsewhere
scripts\build_app.bat launcher
scripts\build_app.bat pal-go
scripts\build_app.bat mame-go
scripts\build_image.bat
```

`build_image.bat` builds all five apps and packs `retro-go_s3-handheld.img`
including the `mamerom` partition; `tools/mkfw.py` learned the
`(1, 0x40, size, mamerom)` tuple for that.

A single app can also be built through upstream's tool directly:

```bat
python rg_tool.py build pal-go --target esp32-s3-devkit
```

### 4.1 sdkconfig

`sdkconfig` is git-ignored (upstream convention), so confirm these before
building `pal-go`:

| Option | Value | Why |
|---|---|---|
| `CONFIG_SPIRAM_USE_MALLOC` | y | the SDL shim allocates from PSRAM |
| `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` | 32768 | keep small blocks internal |
| `CONFIG_FREERTOS_HZ` | 100 | retro-go timing |
| `CONFIG_ESP_TASK_WDT` | not set | the mixer blocks on I2S by design |
| `CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT` | y | a panic must reboot, not hang |

`pal-go`'s audio task gets a **32 KB stack in PSRAM**; the OPL2 emulator plus
the RIX decoder does not fit in 8 KB.

---

## 5. Flash and first boot

The core board has no auto-reset circuit: **hold BOOT, start the command,
release BOOT when `Connecting...` appears.**

```bat
rem full image including the partition table - this ERASES the NVS settings
scripts\flash.bat COM3

rem routine update of a single app, keeps NVS
scripts\flash.bat COM3 pal-go

rem add the mamerom partition to an existing install
scripts\flash.bat COM3 table
```

The third form writes `partition_table.bin` (or `pt_mamerom.bin`, same bytes)
at 0x8000. It is safe because every existing app keeps its offset; only a new
data partition is appended.

Healthy boot looks like this:

```
boot:  8 mamerom          Unknown data     01 40 00820000 00600000
[info] rg_storage_init: Storage mounted at /sd.
[info] gui_add_tab: Tab 'sdlpal' added at index 2
[info] gui_add_tab: Tab 'arcade' added at index 3
[info] gui_add_tab: Tab 'neogeo' added at index 4
```

while playing, every 5 s:

```
[AUDIO] cb=1234 int=95/60 psram=3900/3800 stack=12000
```

`cb` is the mixer callback counter: it must keep increasing. If it freezes the
watchdog prints `[AUDIO] mixer callback stuck … ms` and restarts.

---

## 6. SD card layout

```
/sd/
├── retro-go/
│   ├── config/           global.json, launcher.json
│   └── saves/            per-app saves
├── roms/
│   ├── sdlpal/           the 18 data files of the 98 release (~30 MB)
│   │   abc.mkf ball.mkf data.mkf f.mkf fbp.mkf fire.mkf gop.mkf
│   │   map.mkf mgo.mkf mus.mkf pat.mkf rgm.mkf rng.mkf sss.mkf
│   │   sounds.mkf word.dat m.msg  + an empty pal.pal as the entry
│   ├── arcade/           MAME 0.37b5 romset zips (ddragon2.zip, sf2.zip …)
│   ├── neogeo/           neogeo.zip (BIOS) + game zips
│   ├── duke3d/           duke3d.grp
│   └── openlara/         Tomb Raider .tr1 files
└── romart/               optional cover art (arcade/ddragon2.png …)
```

Sword and Fairy saves to `/sd/roms/sdlpal/N.rpg` (5 slots); MAME high scores to
`/sd/retro-go/saves/arcade/mame2000/hi/`.

### 6.1 Max-level test saves (`tools/pal_save`)

For testing engine features (scene transitions, battles, audio, saving) without grinding:

| File | Purpose |
|---|---|
| `1.rpg` | **Not committed** — one `gen` run produces it locally: scene 1, Li Xiaoyao + Zhao Ling'er both Lv99, all stats 999, spells filled from the level-up table |
| `pal_make_max_save.py` | `gen` builds a fresh maxed save from game data; `patch` maxes the characters in your existing save, leaving story and inventory untouched |
| `verify_save.py` | Re-reads the save the way `PAL_LoadGame` does and prints party / stats / spells / script tables with a verdict |
| `生成满级存档.bat` | Double-click to regenerate `1.rpg` and verify it |
| `拉满现有存档.bat` | Drop a `.rpg` on it to max the characters only |
| `校验存档.bat` | Drop a `.rpg` on it for the report only |

The file follows `SAVEDGAME_WIN`: a 5,664 B common block plus `rgObject[600]×14` and
`rgEventObject[5500]×32`, 190,064 B total. The baseline comes from `Sss.mkf#0/#1/#2`
(event / scene / object tables) and `Data.mkf#3` (default player roles), with every other
field set as `PAL_LoadDefaultGame()` does — so loading it equals "new game + max level".

**Prefer `patch` over overwriting slot 1**: scene 1 is the opening, and loading it runs the
scene OnEnter script, which can occasionally rewrite the party. With `patch` you keep the
exact spot you were playing from.

The `0.rpg` shipped with the ALI213 repack (176,432 B) is an older structure and does not
match the current 190,064 B — **do not use it as a template**. Full notes in
`tools/pal_save/满级存档说明.md`.

---

## 7. How the two ports work

### 7.1 `pal-go` - SDLPAL on a 320x240 panel

The engine runs at its native 320x200 in 8-bit indexed colour (see
`PAL_DEFAULT_WINDOW_WIDTH/HEIGHT` in `pal_config.h`). `sdl12/video.c` hands that
8bpp surface and its 256-entry palette straight to `rg_display_submit()` as
`RG_PIXEL_PAL565_LE`; retro-go's display driver does the scaling, and the shim
never converts a pixel itself.

The scaling mode lives in the in-game Options (long-press OPTION): `Fit` keeps the
320x200 aspect with 20-pixel bars top and bottom, `Full` stretches to the whole
320x240 panel - which is also the correct pixel aspect, since 320x200 was meant to
be shown on a 4:3 monitor with non-square pixels.

Note that `SDL_SetVideoMode` must **not** call `rg_display_set_geometry(width, height)`:
that resizes the *screen*, and shrinking it to 320x200 leaves retro-go with no rows
201-240 to stretch into, making `Full` behave exactly like `Fit` (picture pinned to the
top, 40 dead rows at the bottom). The screen stays 320x240 (set by `rg_display_init()`);
the source size comes from the surface submitted each frame.

The full step-by-step port - skeleton, memory moves, long-press keys, and the
three rounds of music-freeze debugging - is written up in
**[docs/pal-go-port-guide-zh.md](docs/pal-go-port-guide-zh.md)** (Chinese).

Audio is the part that took several revisions:

* The mixer is its own task (`pal_audio`, core 1, priority 7) feeding
  `rg_audio`; game logic runs on core 0.
* `SDL_LockAudio` / `SDL_UnlockAudio` used to be empty. They are now a
  **recursive mutex**, because `AUDIO_PlayMusic` rewrote the player struct
  (`iNextMusic`, fade counters, the RIX `FILE*`) while the callback read it.
* `adplug/rix.cpp` **never touches the SD card from the mixer**. The game
  thread preloads the requested subsong into a two-slot RAM cache before
  publishing the switch, and `in_audio_task()` hard-blocks the SD fallback.
  Reading `mus.mkf` inside the callback raced the game thread's own reads and
  wedged FATFS; the game task then blocked in the VFS lock and the panel kept
  the last frame - the "frozen picture" symptom.
* `pal_awdt` watches the mixer: a callback longer than 3 s would freeze the
  picture forever, so it logs `[AUDIO] mixer callback stuck ... ms` and
  restarts. A hang becomes a diagnosable reboot instead of a dead handheld.
* AVI playback is forced off (`fEnableAviPlay = FALSE`); the S3 cannot decode
  it in real time and the fade-in produced a black screen.

### 7.2 `mame-go` - MAME 0.37b5

Ported from the retro-go-pro fork. The M6809/HD6309 cores, CPS1, Neo Geo and
the sound cores are upstream mame2000 code. Changes here:

* `linker.lf` puts mame2000's large static tables in `extram_bss` (PSRAM);
  `rgb6_to_pen` alone is 256 KB.
* Game ROM regions go through `mamego_flash_store()` into `mamerom` (§3).
* Overclock level 8 (~280 MHz) at boot, verified stable on this board.
* MENU / OPTION are short-tap buttons 4 and 5, hold either 500 ms for the
  retro-go menu; A/B/START/SELECT keep the upstream mapping.

---

## 8. Known limits

* CPS2 and Neo Geo fighters run, but the heaviest titles still drop frames.
  Going past overclock level 8 wants a heatsink.
* Neo Geo's first boot converts sprite data into
  `/sd/retro-go/mame/mame2000/neospr/` and takes a while afterwards.
* SDLPAL keeps ~18 files open, hence `max_files = 20` in `rg_storage.c`;
  lowering it makes the mount fail.
* No RTC: the clock is seeded from the SD card at boot.
* The sixth arcade button (MAME `R`, heavy kick in SF2) has no physical key yet.

---

## 9. Credits and licence

* [retro-go](https://github.com/DynaMight1124/retro-go), megapack branch -
  launcher, display/audio/storage drivers
* [SDLPAL](https://github.com/sdlpal/sdlpal) - the Sword and Fairy engine
* [AdPlug](https://github.com/adplug/adplug) - RIX / OPL2 music
* [retro-go-pro](https://github.com/pjcau/retro-go-pro) - the mame-go fork used
  here, and MAME 0.37b5 (mame2000-libretro)

Licences follow upstream: retro-go GPLv2, SDLPAL GPLv3, MAME 0.37b5 under its
own BSD-style licence. No ROM data or game assets are distributed here.
