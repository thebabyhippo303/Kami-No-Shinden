<div align="center">

# Kami-No-Shinden

**Unified GPL-3.0-only native GameCube recompilation host (`kami-gc`) for Linux x86-64, Windows 11 x64, and Android arm64**

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)
[![Standard: C++17 / C11](https://img.shields.io/badge/standard-C%2B%2B17%20%2F%20C11-00599C.svg)](#building)
[![Platforms](https://img.shields.io/badge/platform-Linux%20x86--64%20%7C%20Windows%2011%20x64%20%7C%20Android%20arm64-2f81f7.svg)](#building)
[![Renderer: Eye of Providence](https://img.shields.io/badge/renderer-Eye%20of%20Providence-0e8a16.svg)](https://github.com/thebabyhippo303/eye-of-providence)
[![Lifter: Nimbus Lifter](https://img.shields.io/badge/lifter-Nimbus%20Lifter-d29922.svg)](https://github.com/thebabyhippo303/Nimbus-Lifter)
[![LAN: KMGL Lockstep](https://img.shields.io/badge/LAN-KMGL%20UDP%20lockstep-8957e5.svg)](#architecture)
[![Direct GX](https://img.shields.io/badge/Direct%20GX-0%20FIFO%20bytes-brightgreen.svg)](#architecture)

<br>

*One shared native host — zero duplicated `host/` trees, zero interpreter fallback, every runtime win lifts every port together.*

</div>

---

## Ports Powered by Kami-No-Shinden

| Shadow the Hedgehog (`GUPE8P`) | Harvest Moon: A Wonderful Life (`GYWEE9`) | Beyblade VForce (`GBTE70`) |
| :---: | :---: | :---: |
| <a href="https://github.com/thebabyhippo303/Shadow-The-Hedgehog-Gamecube-recomp"><img src="https://raw.githubusercontent.com/thebabyhippo303/Shadow-The-Hedgehog-Gamecube-recomp/main/docs/screenshots/westopolis.jpg" alt="Shadow the Hedgehog running on kami-gc" width="275"></a> | <a href="https://github.com/thebabyhippo303/Harvest-Moon-AWL-GC-RECOMP"><img src="https://raw.githubusercontent.com/thebabyhippo303/Harvest-Moon-AWL-GC-RECOMP/main/docs/screenshots/farm-morning.png" alt="Harvest Moon: A Wonderful Life running natively" width="275"></a> | <a href="https://github.com/thebabyhippo303/Beyblade-GC-Ember1.1-Template"><img src="https://raw.githubusercontent.com/thebabyhippo303/Beyblade-GC-Ember1.1-Template/main/docs/screenshots/battle.png" alt="Beyblade VForce running natively" width="275"></a> |
| **`main.dol` (34,454 funcs)** · Pinned to `dc3b262` (`9a24c25`; RP5 B2 `+50–75%`, `360/360` LAN hashes) | **`main.dol` + 3 REL placements** · Pinned to `dc3b262` (`4606c17`; RP5 B2: `48% CPU` / `209%` max) | **`main.dol` + `menu.rel` + `battle.rel`** · Pinned to `dc3b262` (`ba09b65`; **`1,320/1,320` `KMGL` LAN hashes**, `22.6 min`) |

<p align="center">
  <img src="https://raw.githubusercontent.com/thebabyhippo303/Shadow-The-Hedgehog-Gamecube-recomp/main/docs/screenshots/windows-sonic.png" alt="Shadow the Hedgehog Windows 11 x64 kami-gc.exe live screenshot" width="520"><br>
  <em>Shadow the Hedgehog running on Windows 11 x64 via <code>kami-gc.exe</code> (<code>66b5faa</code>) + Eye of Providence <code>0.1.7</code> at <code>60.9 FPS</code> (<code>1280×960</code>, <code>0</code> FIFO bytes).</em>
</p>

---

## Architecture

```text
  ┌─────────────────────┐    ┌─────────────────────────┐    ┌──────────────────────────────┐
  │  Game Port Repo     │    │  Kami-No-Shinden        │    │  Eye of Providence (Vulkan)  │
  │  - lift/<ID>/*.json │───▶│  - kami-gc / .exe / .so │───▶│  - libsagas_live_graphics    │
  │  - scripts/kami.py  │    │  - Direct GX bridge     │    │  - Typed NimbusGxCmd stream  │
  │  - launcher + docs  │    │  - VI/PE/CP/SI/EXI/DI   │    │  - Performance overlay (F3)  │
  └─────────────────────┘    │  - AX/MusyX DSP + ARAM  │    └──────────────────────────────┘
                             │  - KMGL UDP LAN lockstep│
                             │  - kami_disc FST parser │
                             └─────────────────────────┘
```

### Key Features

- **Lifted PowerPC core runner:** Executes statically recompiled GameCube `main.dol` and multi-REL (`--rel-image`) native cores produced by [Nimbus Lifter](https://github.com/thebabyhippo303/Nimbus-Lifter) with zero emulation and zero interpreter fallback.
- **Direct GX typed stream:** Submits typed `NimbusGxCmd` records directly to [Eye of Providence](https://github.com/thebabyhippo303/eye-of-providence) (`libsagas_live_graphics.so`/`.dll`) with zero GX FIFO parsing (`0` FIFO bytes).
- **Low-overhead timing, idle skipping & multi-REL fastmem:** Amortizes wall-clock polling across guest slices (`-48.5%` SDLThread cycles on Beyblade Snapdragon 865 A/B), finds the SDK's `SelectThread` idle loop in the game's own code (`--idle auto`, the default) and latches it across non-interrupt VI half-lines, supports opt-in verified `--retrace-wait PC` (`6731f6b`, off by default), preserves preloaded TMEM bytes across cold `F5`/`F7` save-state restores (`gx_preload.h`, `8694df3`), and binds per-image VMEM slots + active Direct GX buffers (`66909d0`). Ports default to checked memory (`FASTMEM=0`) on Android (ART `libsigchain` `SIGSEGV` overhead) and Windows x64 (`KUSER_SHARED_DATA` at `0x7ffe0000`).
- **Full GameCube hardware services:** VI (exact half-line display interrupts), PE, CP, SI (1–4 pads + local 2P), EXI (Memory Card Slot A/B + reproducible DejaVu-based IPL font generator), DI/DVD disc image + bounded FST parser (`kami_disc`), DSP audio, and ARAM. The host does the work of the common sound programs itself (AX and MusyX in `gc_ax`, two versions of JAudio). Any other program that a game uploads to the DSP runs as it is, instruction by instruction (`gc_dsp.h`).
- **The console's clock is the player's own:** saves carry today's date and time. A recording keeps the time it was made at and replays with it, recordings from before that still replay as they did, and in LAN play both consoles start at the host's time.
- **Cross-platform `KMGL` LAN lockstep:** Deterministic 2-player UDP input lockstep (`KMGL`, auto-scoped by 6-char GameCube disc ID + core/options fingerprint) with memory-card transfer and periodic 24 MiB guest-RAM hash checks across Linux, Windows, and Android. **Both players must use the same disc and matching core build.** A mismatch stops the connection before memory-card transfer.
- **Android arm64 single-image loader:** Caches `dlopen` handles across multi-REL aliases (saving 100–200 MiB RAM vs. duplicate `memfd` mappings) and exports `kami_host_main` / `kami_android_renderer_loaded` via `android/CMakeLists.txt`.

---

## Building

### Linux x86-64

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

### Windows x64 (LLVM-MinGW cross-compile)

```bash
cmake -S . -B build-win \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-clang++ \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build-win -j"$(nproc)"
```

### Android arm64 (NDK)

Configure `android/CMakeLists.txt` with the Android NDK toolchain and set:

```cmake
-DKAMI_JNI_SURFACE_FN=Java_org_nimbusrecomp_<port>_GameActivity_nativeSurfaceReady
-DKAMI_LOG_TAG=<port>
```

---

## Using From a Game Port

Ports keep zero duplicated `host/` or `third_party/` code. Instead, each port ships a portable `scripts/kami.py` pinning an exact `KAMI_COMMIT` (and downloading/verifying it into `../work/Kami-No-Shinden/`):

```bash
# Print the verified source root (supports KAMI_HOST_DIR override for local dev)
python3 -IB scripts/kami.py --work "$WORK"

# Also bundle verified GPL-3.0 source inside a downloadable Windows archive
python3 -IB scripts/kami.py --work "$WORK" --stage "$APP/Kami-No-Shinden"
```

### Runtime Environment Variables (`KAMI_*`)

- **Replay & scripts:** `KAMI_PAD_RECORD`, `KAMI_PAD_REPLAY`, `KAMI_PAD_SCRIPT`
- **Tracing & dumps:** `KAMI_DUMP_RAM`, `KAMI_WATCH_PC`, `KAMI_TRACE_{PAD,MC,ARAM,AI,IRQ,PIMASK,VI,FIN,IPL,FONT,VEC,SLICE,PERF}`, `KAMI_THREADS`, `KAMI_AUDIO_DUMP`, `KAMI_FRAME_LOG`
- **Performance & sync toggles:** `KAMI_DET_SYNC`, `KAMI_EFB_PEEK`, `KAMI_PLACE`, `KAMI_HUGETEXT`, `KAMI_HUGERAM`

**Thread placement.** On Linux PCs with performance and efficiency cores, the
CPU thread has one performance core to itself, the GX thread runs on the other
performance cores and the renderer's other threads on the efficiency cores. On
Android devices with big and small cores, the CPU thread has the fastest core,
the renderer's threads share the other big cores and everything else stays on
the small ones; when the GX thread becomes the limit, it swaps places with the
CPU thread (`KAMI_PLACE=fixed`: never). `KAMI_PLACE=off` leaves every thread to
the system.

### Matching a core across platforms

Each port builder calls `scripts/kami_core_id.py` on a separate copy of each
translation tree after the paired-single pass. It embeds a build ID in
`module.c`. The ID covers staged source and headers, ordered units, compiler
flags from the lift plan, optimization level, paired-single mode and memory
mode. File paths relative to the tree are stable across machines. Line
endings and the placement of cold functions in a separate section do not
change the ID.

Before the host sends a memory card, KMGL compares the build IDs, loaded
function ranges and hashes, module versions and scene placements. Native
addresses and executable file formats can differ. This compatibility
check does not authenticate players. Verified prebuilt 2.4 core binaries (whose exact SHA-256 and module shape match
the cross-platform family table in `src/core_identity.h`) resolve to their
canonical family ID automatically across Linux (`v3`/`base`), Windows, and
Android, while still refusing to pair against DIY rebuilds or modified files.
Any other unstamped core works offline and stops loudly before LAN card
transfer until both players build with the same recipe.

**In-game speed, pause, and CPU clock (`SagasControls`).** Offline sessions
follow Eye of Providence's live `Performance` controls (`Game speed` `0%..400%`
and fast-forward, `Pause while this menu is open`, and `CPU clock` scaling),
re-anchoring the wall-clock origin on every change so switching speeds never
creates catch-up bursts. Active `KMGL` LAN sessions lock pacing to `100%`,
keep guest CPU timing at `100%`, and ignore pause requests so lockstep peers
stay synchronized.

**Optional retrace waits.** A port can pass `--retrace-wait PC` to identify a
loop that waits for the difference between a VI counter and a saved count
to reach a period read from memory. The host verifies the call, getter,
loads, unsigned comparison and back edge before accepting the address.
The first iteration runs in the lifted core. While another iteration would
leave the registers unchanged, the host advances only to the next scheduled
event. It checks the instructions, registers, memory and interrupts again
after every event. The option is off by default and contributes to the LAN
options fingerprint when enabled.

**Idle skipping.** While every guest thread waits, the SDK's `SelectThread` spins
on an empty run queue. The host finds that loop in the game's code (it must be
there exactly once, between calls to `OSEnableInterrupts` and
`OSDisableInterrupts`) and moves guest time to the next scheduled event.
`--idle ADDR:SDA` names the loop, `--idle off` runs it as written. A session
recording notes whether the skip was on; one made without it replays without it.
In LAN play both sides must skip the same loop, so both need this version.

**Guest RAM write tracking (Linux).** The host tells Eye of Providence which
4 KiB pages of guest RAM the game writes (`userfaultfd`, `src/ram_track.h`), so
vertex arrays, display lists and textures the game leaves alone stay on the GPU
instead of being copied or hashed again. `KAMI_RAM_TRACK=0` turns it off. It is
off by default on Android and not available on Windows; the renderer then copies
per draw, with the same picture.

**Cheats and HD movies.** Action Replay codes from the menu's Cheats page
(`user/cheats/<GAMEID>.ini`) are applied once per field; they are off in LAN play
and during session recording and replay. `--movie-pack DIR` shows an Eye of
Providence movie pack in place of the game's own Bink movies, frame for frame.

**Preloaded textures in save states.** A game may upload a texture and
reuse its source buffer long before the next save. After the first such
upload, a new state includes the current 1 MiB of texture memory (format
version 2). The host restores it before binding texture images. Games that
have made no preloads continue to write version 1. The loader still reads
version 1, but those files lack the original upload bytes. For a legacy
state with damaged text, start from an in-game save and make a fresh state.

**The screen after a load.** A state is taken in the middle of a picture. The
last whole picture stays on the screen until the game has drawn a new one from
start to end (`src/picture_hold.h`).

**Graphics reports in save states.** A game can wait until the graphics chip has
reached a mark (`GXSetDrawSync`) or finished drawing. The report comes a moment
after the command. A state made in between keeps it (format version 3), and it is
raised when it is due. All other states are still written as version 1 or 2.

**Matched C in save states.** A core can run matched C in the place of lifted
functions. A save waits until none of them is in the middle of a call (format
version 4).

**Virtual memory in save states.** Games built with the SDK's VM library keep
objects in a 32 MiB window at `0x7E000000`. A state of such a game holds the
pages in use (format version 5). An older state of it is refused with the
reason: the objects are missing in it, and the game would freeze. Make a new
state from an in-game save.

Run `build/kami-gc --help` for the full CLI flag reference (`--core`, `--rel-image`, `--idle`, `--disc`, `--eop`, `--eop-dir`, `--save-dir`, `--lan-host`, `--lan-join`, etc.).

---

## Tests & Source Gate

```bash
ctest --test-dir build --output-on-failure   # hashi_gc_dev + disc_table + retrace_wait + gx_preload + KMGL build-ID contract tests
scripts/gate.sh                               # source cleanliness & cross-port rules
```

## Repository Layout

| Path | Purpose |
| :--- | :--- |
| `src/` | Shared host (`gc_host.cpp`, `gc_disc.cpp`, `gc_ax.cpp`, `gc_lan.cpp`, headers, `ipl_font_ansi.inc`) |
| `android/` | NDK `CMakeLists.txt` and Android host entry points |
| `tests/` | Hashi `gc-dev` contract test & `disc_table` FST bounds/nesting regression tests |
| `scripts/` | Source gate (`gate.sh`) and reproducible IPL font generator |
| `third_party/` | Vendored GPL-3.0 Hashi components (`gc-dev`, `gc-cheats`) & DejaVu license notice |

## License

GNU General Public License v3.0 only (`GPL-3.0-only`). See [`LICENSE`](LICENSE).
