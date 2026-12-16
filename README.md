# Perfect Dark — Miyoo A30

A Miyoo A30 port of the [Perfect Dark PC port](https://github.com/perfect-dark-pc-port/perfect_dark),
built on the [Perfect Dark decompilation](https://github.com/n64decomp/perfect_dark).

This repository is the A30 fork. The upstream project and its desktop, macOS
and console builds live here: **https://github.com/perfect-dark-pc-port/perfect_dark**

> [!IMPORTANT]
> **AI Disclosure — this is a heavily AI-assisted fork.**
>
> The A30 platform integration, the build system and toolchain plumbing, the
> GLES2 Fast3D renderer changes, the handheld kit and device menu, the ROM
> discovery and save-state work, much of the port-specific C/C++ code, and
> this documentation were produced largely with AI coding agents under human
> direction, review, and hardware testing.
>
> AI-generated code can be incorrect, insecure, incomplete, or incompatible
> with your device or setup. Treat this port as experimental. The human
> maintainer is responsible for what is published here, but no warranty of any
> kind is provided. Review the code before relying on it.
>
> This fork is **not** endorsed by, affiliated with, or supported by Rare,
> Nintendo, or the upstream Perfect Dark maintainers. If you are not
> comfortable with AI-generated code, use the upstream project instead.

## What this is

- A port of Perfect Dark to the **Miyoo A30** (ARMv7, Mali-400, 480×640 panel,
  glibc 2.23 / Linux 3.4, spruceOS).
- The A30 target is selected with `MIYOO_A30` / `PLATFORM_MIYOO`; desktop,
  macOS and console builds keep their existing platform paths.
- **No ROM, game data, or copyrighted files are included in the release
  package.** You must supply your own Perfect Dark (USA) Rev 1 ROM.
- Not affiliated with Rare, Nintendo, or the upstream maintainers.

## A30 port features

- 640×480 virtual framebuffer rendered and rotated into the A30's 480×640
  panel, with a GLES2 path for the Mali-400.
- Verified depth/stencil screen framebuffer with a fallback to separate depth
  and stencil renderbuffers when the packed attachment silently fails on the
  Mali driver.
- GLSL ES 1.00 shader path (CPU-supplied texture sizes, shader-side texture
  flips) and camspy lens screen copies via `glCopyTexSubImage2D` because the
  Mali-400 has no `glBlitFramebuffer`.
- In-game menu (**HOME / MENU**): RESUME, SAVE STATE, LOAD STATE, CONTROLS,
  EXIT GAME, with nine save-state slots plus the auto save.
- Persisted controller remapping tailored to the A30 (`data/controls.cfg`).
- Auto save on exit/power-off and sleep/idle, with a RESUME GAME / NEW GAME
  prompt on the next start.
- ROM discovery and SHA-1 validation with on-screen progress and error
  screens; finds any `.z64`/`.v64`/`.n64` named Perfect Dark (USA) Rev 1 on
  the card and saves a `.z64` copy in `data/perfectdark.z64`.
- The first run extracts the game's title wordmark from the ROM and publishes
  it as `Imgs/Perfect Dark.png` / `.qoi` for the spruceOS **Perfect Dark**
  menu entry.
- Safe EEPROM writes (temp file, fsync, rename) and copy-on-write ROM mapping
  to keep memory use down.
- Resampled audio output for the A30's ALSA device, with buffering, declick,
  gain and bass-cut controls.
- Fixed memory layout (non-PIE, fixed heap and ROM addresses) so save states
  load after a restart; save states are rejected if written by another build.
- Fix for the camspy/eyespy angle hang caused by uninitialised mouse deltas.

Technical notes and current status: [`docs/A30.md`](docs/A30.md)

## Install

### ROM requirements

| | |
| --- | --- |
| Game | Perfect Dark (USA) |
| Revision | 1 (v1.1) |
| SHA1 | `af8788ac4d1a57260eae9c53ffe851fcf2a3319b` |
| Size | 32 MB (33,554,432 bytes) |
| Format | `.z64`, `.v64` or `.n64` (any byte order) |

1. Download `PerfectDark-A30.zip` from this repository's
   [Releases](https://github.com/Zandengoff/PerfectDark-a30/releases).
2. Extract it into `/mnt/SDCARD/Roms/A30PORTS/`.
3. Put your supported Perfect Dark ROM on the SD card, either as
   `Perfect Dark/rom.z64` or anywhere the ROM search can find it (the root,
   `Roms/`, `Roms/N64/`, or up to two folders deep).
4. Launch **Perfect Dark** from **Games → Ports**.

Expected layout:

```
A30PORTS/
  Perfect Dark.sh
  Imgs/
    Perfect Dark.png   # created on first run from the ROM
    Perfect Dark.qoi
  Perfect Dark/
    pd
    rom.z64        # optional; supplied by you
    data/          # created on first start
      perfectdark.z64   # copy made from a ROM found on the card
      console.log
      eeprom.bin
      controls.cfg      # created when you change controls
```

A `rom.z64` in the game's folder is checked once and used in place. A ROM
found elsewhere on the card is checked by SHA-1 and copied once to
`data/perfectdark.z64`; the first start shows progress on screen and explains
why a dump is refused. Create `data/rebuild` to repeat the search on the next
start.

## Controls

| Action | A30 control |
| --- | --- |
| Walk and turn | D-pad |
| Action, reload (hold: switch fire mode; or A + B) | A |
| Fire | B |
| Next weapon (hold: weapon wheel) | X |
| Aim (hold): D-pad moves the crosshair | Y |
| Strafe left / right | L1 / R1 |
| Look down / up (aiming: crouch / stand) | L2 / R2 |
| N64 D-pad | SELECT + D-pad |
| Pause | START |
| In-game menu | MENU (HOME) |

In the menu, up/down pick an entry, left/right change the save slot, A or
START selects, and B or MENU closes it.

Menu items:

- **RESUME** — back to the game
- **SAVE STATE** — write `data/state_NN.sav` (left/right changes the slot)
- **LOAD STATE** — restore a slot, or the AUTO SAVE on the first slot left
- **CONTROLS** — remap the buttons (saved in `data/controls.cfg`)
- **EXIT GAME** — write the resume/auto save and quit

The next start offers RESUME GAME or NEW GAME when an auto save exists. A
power-off (SIGTERM) writes the auto save, and the sleep/idle save writes it
before the device sleeps. Controls can be rebound from **MENU → CONTROLS**.

## Build from source

The A30 build needs a GCC 13.3 ARM cross toolchain and the A30 root
filesystem, packaged as the `a30-toolchain:latest` Docker image, plus
`python3` on the host for asset-header generation.

```sh
# Build or obtain the a30-toolchain:latest image (see a30/README.md)
sh a30/build.sh
sh a30/package.sh          # PerfectDark-A30.zip (no ROM)
# sh a30/package.sh baserom.z64   # optionally include your own ROM
```

Full requirements, layout and troubleshooting: [`a30/README.md`](a30/README.md)

The PC port's source is built in place; the A30 target is selected with
`MIYOO_A30`/`PLATFORM_MIYOO` and the toolchain files live in `a30/`.

## Known limitations

- The Mali-400 is OpenGL ES 2.0 only. Framebuffer-copy effects are limited:
  the pause-menu backdrop blur is not reproduced (drawn black), and MSAA is
  effectively disabled.
- This is a work-in-progress port; expect rough edges and verify behaviour on
  your own device.

## Upstream and credits

- [perfect-dark-pc-port/perfect_dark](https://github.com/perfect-dark-pc-port/perfect_dark)
  — upstream PC port this fork builds on
- [fgsfdsfgs/perfect_dark](https://github.com/fgsfdsfgs/perfect_dark) — original
  PC port and emulator-side work
- [n64decomp/perfect_dark](https://github.com/n64decomp/perfect_dark) —
  Perfect Dark decompilation
- [Kenix3/libultraship](https://github.com/Kenix3/libultraship) — Fast3D
  renderer lineage used by the port
- The shared `a30-toolchain` build image and patterns from the other Miyoo A30
  ports on the same device

See [`LICENSE`](LICENSE) for the upstream license.
