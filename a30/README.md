# Perfect Dark on the Miyoo A30

ARMv7 port of the Perfect Dark PC port for the Miyoo A30 (Allwinner A33,
Mali-400, 480×640 panel, glibc 2.23 / Linux 3.4, spruceOS).

The A30 target is selected with `MIYOO_A30` or `PLATFORM_MIYOO`; desktop
builds keep their existing platform paths. The toolchain files needed to
reproduce the A30 build are in this directory.

## Layout

| Path | Purpose |
| --- | --- |
| `build.sh` | Configures and builds inside the `a30-toolchain` image, strips to `pd.stripped` and copies it to `build/a30/pd` |
| `package.sh` | Packages `dist/a30/` and `PerfectDark-A30.zip` in the A30PORTS layout |
| `Perfect Dark.sh` | Launcher packaged as `Perfect Dark.sh` (the spruceOS menu entry) |
| `README.txt` | Release README packaged into the zip |
| `toolchain-a30.cmake` | GCC 13.3 ARM hard-float toolchain (C++20, static libstdc++/libgcc, `--gc-sections`) |
| `include/` | Vendored Khronos EGL/GLES2/GLES3/KHR headers |
| `Dockerfile`, `.dockerignore` | Toolchain image definition (needs the `ubuntu24/` inputs described below) |
| `../cmake/miyooa30-deps.cmake` | CMake include for A30 dependency paths, defines and link flags |
| `../port/a30/`, `../port/miyoo/` | A30 platform glue, Fast3D GLES2 changes, input/audio/ROM discovery and the handheld kit |
| `../docs/A30.md` | Technical notes and verified results |

## 1. Get the toolchain image

The build runs in `a30-toolchain:latest`, a GCC 13.3 cross compiler targeting
the A30's glibc 2.23. The image definition is in `Dockerfile`; it needs an
`ubuntu24/` input tree that is **not** part of this repository:

```
a30/ubuntu24/a30rootfs/miyooa30    # target root filesystem (libs, SDL2 backend)
a30/ubuntu24/sdl2-include/include  # SDL2 2.26.1 headers
a30/ubuntu24/a30sysroot            # Debian buster armhf sysroot (glibc 2.28)
```

These contain third-party binaries and device system files, so they are not
distributed here. If you already have the image, skip this step:

```sh
cd a30
docker build --network=host -f Dockerfile -t a30-toolchain:latest .
```

## 2. Build

```sh
sh a30/build.sh
```

The script runs `tools/gen_headers.sh` on the host (needs `python3`; the
asset metadata in `src/assets/ntsc-final` is already present), mounts the
repository at `/src` and `build/a30` at `/builddir`, configures with
`a30/toolchain-a30.cmake`, builds the `pd` target, strips the binary to
`build/a30/pd.stripped` and copies it over `build/a30/pd`.

Useful overrides: `A30_IMAGE`, `A30_BUILD_DIR`, `A30_JOBS`.
`--configure-only` stops after the CMake configure step. Both `build/` and
`*.stripped` are git-ignored.

The generated binary is a 32-bit ARM ELF with a static C++ runtime; it does
not depend on a host `libstdc++.so.6`.

## 3. Package

```sh
sh a30/package.sh                   # ROM-free package
sh a30/package.sh baserom.z64       # also put your ROM in Perfect Dark/rom.z64
```

This creates `dist/a30/` and `PerfectDark-A30.zip` with the layout:

```
A30PORTS/
  Perfect Dark.sh
  README.txt
  Perfect Dark/
    pd
    data/
```

The ROM itself is never needed to build. If you pass one to `package.sh`, the
resulting zip contains your ROM — keep that copy private.

## 4. Install

Extract the zip into `/mnt/SDCARD/Roms/A30PORTS/` and launch **Perfect Dark**
from **Games → Ports**. The port needs **Perfect Dark (USA) Rev 1 (v1.1)**:

- SHA1 `af8788ac4d1a57260eae9c53ffe851fcf2a3319b`
- 32 MB, any byte order (`.z64`, `.v64`, `.n64`)

Put the ROM in `Perfect Dark/rom.z64`, or anywhere on the card down to two
folders deep (the root, `Roms/`, `Roms/N64/`, ...). On the first start the
port checks the ROM and writes a `.z64` copy to
`Perfect Dark/data/perfectdark.z64`; a `rom.z64` in the game folder is checked
once and used where it is. The screen shows progress and reports why a dump
is refused. Put a file named `rebuild` in `Perfect Dark/data/` to search and
copy again on the next start.

The first run also publishes the title wordmark from the ROM as
`A30PORTS/Imgs/Perfect Dark.png` and `.qoi`, which spruceOS shows for the
**Perfect Dark** menu entry. Delete those files to have the next launch
extract them again.

See the top-level [`README.md`](../README.md) for the full controls and menu
reference.

## Known limitation

The Mali-400 exposes OpenGL ES 2.0 only, so MSAA is effectively disabled and
the pause-menu framebuffer blur is drawn black. See
[`docs/A30.md`](../docs/A30.md) for the full technical notes.
