# Grishenko

**GoldenEye 007 (Xbox 360 / XBLA) as a native game for Android handhelds, Windows and Linux.**

Grishenko is a fork of [GoldenEye-Recomp](https://github.com/jeffory/GoldenEye-Recomp).
That project *statically recompiles* the original game into C++ with the ReXGlue
SDK, so the game runs as a real native program, with no emulator. Grishenko
takes it further on Android: a pause menu made for a handheld, steadier sound,
checkpoints, gyro aiming and a long list of fixes, developed and tested on an
AYN Odin 3 Portal.

> [!IMPORTANT]
> **The source here contains no game code and no game files**, and nothing here
> can be played on its own. You always supply your own copy of GoldenEye 007
> (Xbox 360 / XBLA): see [Game files](#game-files-what-to-supply-and-where).
> Then either install the ready-built Android APK from the
> [Releases](https://github.com/theincredibleplexus/grishenko/releases) page, or build
> it yourself: see [Building from source](#building-from-source).

## What Grishenko adds

On top of what the upstream project already does
(see [Inherited from upstream](#inherited-from-upstream)):

- **A pause menu made for a handheld.** Picture, sound, controls and game
  settings in one place, worked with the controller or by touch. Settings are
  saved.
- **The game stands still while the menu is open, and when you leave the app.**
  Left in the background it rests almost completely, so Android does not close
  it, and it carries on from where you left it. Both can be switched off.
- **Checkpoints.** SAVE CHECKPOINT keeps a mission as it stands and LOAD
  CHECKPOINT goes back to it. A checkpoint is kept until you start another
  mission or quit.
- **Steadier sound on Android**: smoother output, a volume setting, and fixes
  for gaps and for sound that came back late after a pause.
- **Controls**: a weapon wheel (hold Y, point, let go), stick speed, curve and
  dead zones, rumble on Android with a strength setting, gyro aiming, and a
  player for each controller.
- **Picture**: resolution, sharpness, anti-aliasing and screen refresh under
  plain names, and an option to lower the resolution when the device runs hot.
- **Frame pacing** that rests between frames instead of keeping a processor
  core busy.
- **Saved games** can be exported to the Downloads folder and imported again,
  and a screenshot can be saved from the menu.
- **Logs you can act on**: every session starts with the app version and the
  build it came from, and SHARE LOGS packs the logs and settings to send to
  someone.
- **New first-run, loading and recovery screens**, and an application id of its
  own (`com.grishenko.goldeneye`), so it installs beside the upstream app
  instead of replacing it.

## Status

- **Version 1.0**, the first release. A ready-built Android APK is attached to
  it on the [Releases](https://github.com/theincredibleplexus/grishenko/releases)
  page; what that APK carries is listed under
  [Artwork and font](#artwork-and-font).
- **Android**: developed and tested on one device, the AYN Odin 3 Portal
  (Android 15, Adreno 830). It is written to work on other Android devices, but
  none has been tried. Upstream's requirement still applies: an arm64 device
  with a Qualcomm Adreno GPU (the renderer needs the Vulkan feature
  `vertexPipelineStoresAndAtomics`; Mali is not supported).
- **Windows**: builds and passes its tests. It is used here as a test bench for
  the code shared with Android.
- **Linux**: inherited from upstream; not built or tested in this fork.
- **Online play** is upstream's feature. It is offered on Windows and Linux
  only and needs a server that someone runs; Grishenko does not offer it on
  Android.

## Game files: what to supply and where

This repository contains no game data. You supply your own **GoldenEye 007
(Xbox 360 / XBLA)** dump. The game reads it from a single folder, the **game
data root**, and expects the dump's original layout, unchanged:

```
<game data root>/
├── default.xex                          ← the executable the game is recompiled from
├── music.xgs   music.xsb   music.xwb    ← XACT music banks
├── sfx.xgs     sfx.xsb     sfx.xwb      ← XACT sound banks
└── files/
    ├── loc/        english/…
    ├── misc/
    ├── new/        background, char, gun, head, prop, skydome, texture
    ├── original/   background, char, gun, head, prop
    └── texture/
```

That is **1,800 required files, about 700 MB**. If your dump unpacked into a
folder named something like `GoldenEye 007 XBLA`, it is the **contents** of that
folder that make up the game data root. Do not rename or flatten anything: the
game looks these paths up by name (ignoring upper and lower case).

### Android

No PC is needed to set the game up. The app asks where your dump is the first
time it runs:

1. Copy the dump anywhere on the device with any file manager, for example to an
   `Internal storage/GoldenEye` folder. It does **not** have to go into
   `Android/data`.
2. Launch **GoldenEye 007**. The first screen has two steps: **Allow access to
   files** (grant *All files access* when Android asks) and **Choose your game
   folder**.
3. Pick the folder that holds `default.xex`. (Picking its parent works too, as
   long as only one folder inside looks like a dump.)

The dump is then read **in place**. Nothing is copied, so leave the folder where
it is. Your choice is remembered in
`Android/data/com.grishenko.goldeneye/files/user/ge_game_path.txt`. To choose
another folder later, use CHANGE GAME FOLDER in the pause menu, under SCREENSHOT
AND FILES.

> [!NOTE]
> The **All files access** permission (`MANAGE_EXTERNAL_STORAGE`) is needed
> because the game reads the dump with ordinary file calls from native code,
> which the folder picker's own temporary access does not cover. It is only ever
> used to read the folder you selected.

**Prefer to use a PC?** Put the dump in the app's own external data folder
instead. That needs no permission at all, and the app uses it whenever no folder
has been picked:

```sh
adb push <dump>/. /sdcard/Android/data/com.grishenko.goldeneye/files/
```

```
/sdcard/Android/data/com.grishenko.goldeneye/files/
├── default.xex
├── music.xwb   sfx.xwb   …
└── files/…              ← yes: a "files" folder inside "files"
```

### Windows and Linux

The game data root defaults to an **`assets/` folder next to the executable**.
A build from source leaves the executable under `out/build/`, so point it at
your files instead:

```sh
GoldenEye.exe --game_data_root=C:\path\to\assets     # Windows
./GoldenEye --game_data_root=/path/to/assets         # Linux
```

### If files are missing

The whole list of required files is checked before the game starts, so a bad
copy fails with a list instead of a crash somewhere in the game:

- **Android**: the loading screen turns into an error screen naming the missing
  files, and reopening the app returns you to the folder picker so you can
  select a complete dump.
- **Windows and Linux**: an error dialog naming the first few missing files.

The complete list is written to `ge_missing_files.txt` in the user data folder
(`Android/data/com.grishenko.goldeneye/files/user/` on Android). If you are
deliberately running a dump that differs from the original,
`--no-ge_fatal_on_missing_file` turns the check into a warning.

## Building from source

The steps below were run on Windows 11 for this fork: the Windows game, the
unit tests and the Android APK were all built from a fresh copy of this
repository. The Linux commands are upstream's and have not been tried here.

### 1. Get the source

```sh
git clone --recurse-submodules --shallow-submodules https://github.com/theincredibleplexus/grishenko.git
cd grishenko
```

The engine's third-party libraries are git submodules under
`rexglue/thirdparty`. If you cloned without `--recurse-submodules`, fetch them
with `git submodule update --init --recursive`.

> [!NOTE]
> **Windows and symbolic links.** One of those libraries (libmspack) keeps some
> of its sources as symbolic links. Git for Windows checks those out as small
> text files unless Windows Developer Mode is on and git's `core.symlinks` is
> `true`. If yours are placeholders (the build stops and says so), replace them
> with copies of what they point at:
>
> ```
> python rexglue/scripts/materialize-symlinks.py rexglue/thirdparty/libmspack
> ```

### 2. What you need

- **CMake 3.25+**, **Ninja**, **Python 3** and a **Clang** that knows C++23
  (this fork is built with Clang 20).
- **Windows**: LLVM's `clang` / `clang++`, run from a Visual Studio *x64 Native
  Tools* prompt so the MSVC headers and libraries are found. Clang must be new
  enough for your Visual Studio's C++ library: MSVC 14.52 refuses any Clang
  older than 22 (`error STL1000`). This fork is built with Clang 20.1.8 against
  MSVC 14.50.
- **Linux**: Clang 18 or later with **libc++**.
- **Android**: the Android SDK with **NDK 27.1.12297006**, and **JDK 17**. Tell
  Gradle where the SDK is, either with the `ANDROID_HOME` environment variable
  or with a line `sdk.dir=/path/to/sdk` in `android/local.properties`.
- Your own game files, placed in `assets/` at the top of this repository
  ([layout](#game-files-what-to-supply-and-where)).

### 3. Turn your copy of the game into C++

Every build starts here. First build the recompiler, `rexglue`, which is part
of the engine:

```sh
cd rexglue
cmake --preset win-amd64                    # on Linux: linux-amd64
cmake --build out/build/win-amd64 --config Release --target rexglue
cd ..
```

Then run it once from the top of the repository. It reads `assets/default.xex`
and writes the recompiled game to `generated/`:

```bat
:: Windows
set REX_MAX_JUMP_TABLE_ENTRIES=2048
rexglue\out\win-amd64\Release\rexglue.exe codegen ge_manifest.toml
```

```sh
# Linux
REX_MAX_JUMP_TABLE_ENTRIES=2048 rexglue/out/linux-amd64/Release/rexglue codegen ge_manifest.toml
```

`generated/` is made from the game itself. It is ignored by git on purpose:
never commit it or share it.

### 4. Build the game

**Windows (x64)**

```bat
cmake --preset win-amd64-relwithdebinfo -DATOMIC_LIBRARY=kernel32
cmake --build --preset win-amd64-relwithdebinfo
:: out\build\win-amd64-relwithdebinfo\GoldenEye.exe
```

`-DATOMIC_LIBRARY=kernel32` is needed with LLVM's Windows toolchain: the project
otherwise asks for a `libatomic` that this toolchain neither has nor needs.

**Linux (x86-64)**

```sh
cmake --preset linux-amd64-relwithdebinfo
cmake --build --preset linux-amd64-relwithdebinfo
# out/build/linux-amd64-relwithdebinfo/GoldenEye
```

**Android (arm64-v8a)**

Gradle drives the same CMake build through the NDK. `arm64-v8a` only: the game
reserves a 4 GiB address space.

```sh
cd android
./gradlew assembleDebug          # Windows: gradlew.bat assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

For a release build signed with a key of your own, create
`android/keystore.properties` as [`docs/RELEASING.md`](docs/RELEASING.md)
describes and run `assembleRelease`. Two options are worth knowing:

- `-PappId=<id>` builds under another application id.
- `-PbrandingDir=<folder>` names the artwork folder (below).

See [`android/README.md`](android/README.md) for how the Android app is put
together.

### Your own artwork (optional)

The source does not carry the logo or the display font that the release APK
uses (see [Artwork and font](#artwork-and-font)). Without any, the Android app
gets a plain icon and the menus use the typewriter font that comes with the
source. To use your own, put any of these files in a folder named `branding`
beside the repository (or name another folder with `-PbrandingDir=` for Gradle
and `-DGE_BRANDING_DIR=` for CMake):

| File | Used for |
| --- | --- |
| `icon-boxart-256.png` | the launcher icon (Android) |
| `007 GoldenEye.ttf` | the display font of the menus and setup screens |
| `logo-goldeneye-007.png` | the logo in the menus and on the setup screens |

The three files the release APK was built with are attached to the
[release](https://github.com/theincredibleplexus/grishenko/releases) as
`Grishenko-1.0-branding.zip`, with their credits. Unzip it beside the
repository folder and the builds pick them up.

### Tests

Each block starts from the top of the repository.

```sh
# The game's own rules (menu, checkpoints, pacing): builds in seconds
cmake -S tests -B out/build/unit-tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake --build out/build/unit-tests
out/build/unit-tests/ge_unit_tests
```

```sh
# The engine (the test program is built under rexglue/out/)
cd rexglue
cmake --preset win-amd64 -DREXGLUE_BUILD_TESTS=ON
cmake --build out/build/win-amd64 --config Release --target unit_tests
```

```sh
# The Java side of the Android app (no device needed)
cd android
./gradlew :app:testReleaseUnitTest
```

On Windows, 15 of the engine's tests (in `function_dispatcher`,
`migration_scan` and `template_registry`) were already failing in the code this
fork started from, and still are.

> [!NOTE]
> **Continuous integration.** Pushes to `main` are compile-checked on Linux,
> Windows and Android by GitHub Actions
> ([`.github/workflows/build.yml`](.github/workflows/build.yml)): a few of the
> game's source files are checked against the engine's headers on all three.
> CI cannot build the game itself, because that needs the code generated from
> your own copy.

## What is where

| Folder | Holds |
| --- | --- |
| [`src/`](src/) | the game-specific code: hooks into the recompiled game, the pause menu (`src/menu/`), checkpoints, input, frame pacing |
| [`android/`](android/) | the Android app: its Java shell and the Gradle build |
| [`rexglue/`](rexglue/) | the ReXGlue SDK, which is the engine the game runs on and the recompiler, with Grishenko's changes |
| [`tests/`](tests/) | unit tests for the game's rules (the engine's are in `rexglue/tests/`) |
| [`docs/`](docs/) | design notes, most of them from upstream |

`ge_manifest.toml` and `ge_config.toml` drive the recompiler.

## Inherited from upstream

Everything [GoldenEye-Recomp](https://github.com/jeffory/GoldenEye-Recomp)
could do at the point this fork started (its v1.7.1) is still here:

- Native **Windows** and **Linux** builds, with keyboard and mouse.
- **Weapon quick select.** Switching weapons calls the game's own routine
  directly instead of cycling through the inventory. On a PC, number keys `1`
  to `9` jump to the Nth weapon you carry and the mouse wheel steps through
  them. On dual-screen Android handhelds such as the AYN Thor, the second
  screen shows a touch menu of every weapon you carry.
- **Picture adjustments**: brightness, contrast, saturation, tint, vignette and
  more, with saved looks.
- **Restored music** that the Xbox 360 build shipped but never played: the
  watch and pause theme, Mission Select music after a mission ends, and the
  Control and Caverns elevator tracks.
- **On-screen touch controls** on Android.
- **Online multiplayer** on Windows and Linux. One person runs the
  [server](https://github.com/SunJaycy/GoldenEye-Recomp-Server) and shares its
  address; everyone enters it under ONLINE PLAY in the pause menu.

## Credits

Grishenko stands on other people's work:

- **[SunJaycy](https://github.com/SunJaycy)**'s
  [GoldenEye-Recomp](https://github.com/SunJaycy/GoldenEye-Recomp) is the
  original project this all comes from. You can support them on
  [Ko-fi](https://ko-fi.com/sunjayy).
- **[jeffory](https://github.com/jeffory)** maintains the forks Grishenko is
  based on: of the [game](https://github.com/jeffory/GoldenEye-Recomp) and of
  the [SDK](https://github.com/jeffory/GoldenEye-Recomp-rexglue).
- The **[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)** is the
  recompiler and runtime underneath, itself derived from the
  [Xenia](https://xenia.jp) project.
- **[mrfox-1](https://github.com/mrfox-1)** reverse-engineered the mission-music
  state machine that brought back the game's native music transitions
  ([PR #114](https://github.com/SunJaycy/GoldenEye-Recomp/pull/114)), and wrote
  tank-turret mouse aiming
  ([PR #116](https://github.com/SunJaycy/GoldenEye-Recomp/pull/116)). Original
  work:
  [GoldenEye-Recomp-Watch-Music-Fix](https://github.com/mrfox-1/GoldenEye-Recomp-Watch-Music-Fix).
- The community data and code bug fixes are from the **BeanTools / GoldenEye
  Community Edition** patch set.

### Artwork and font

These files are other people's work. They are used here with credit and are not
covered by this project's licence:

- **The GoldenEye 007 box art**, in the copy that came with the upstream
  project as its program icon ([`Icon.ico`](Icon.ico)). It is the Windows
  program icon and the launcher icon of the release APK.
- **The [GoldenEye 007 logo](https://www.deviantart.com/jadusable64/art/GoldenEye-007-logo-887838174)**,
  in the copy published by Jadusable64 on DeviantArt. It is shown in the menus
  and on the setup screens of the release APK. It is not in the source.
- **[007 GoldenEye](https://www.dafont.com/007-goldeneye.font)**, a font by
  Jens R. Ziehn (Filmhimmel), offered on DaFont as free for personal use. It is
  the display font of the menus and setup screens in the release APK. It is
  not in the source.

The box art and the logo are the game's own artwork and belong to its rights
holders. A build from source uses the logo and the font only if you supply
them. The three files are attached to the release for that: see
[Your own artwork](#your-own-artwork-optional).

## Legal

GoldenEye 007 and everything related to it belong to their respective rights
holders. The source in this repository holds no ROM, no XEX, no textures, no
audio and no recompiled game code; the one piece of the game's artwork in it is
the program icon listed under [Artwork and font](#artwork-and-font). It only
automates turning a copy *you already have* into a build you can run.

The release APK is such a build, made ahead of time. It holds the program
recompiled from the game's executable and the artwork and font listed under
[Artwork and font](#artwork-and-font), and none of the game's data, so it does
nothing without your own game files. Do not ask for game files here, and do not
share them.

## License

The game-specific code in this repository is released into the **public
domain** ([The Unlicense](LICENSE)). The ReXGlue SDK in [`rexglue/`](rexglue/)
keeps its own BSD 3-Clause licence ([`rexglue/LICENSE`](rexglue/LICENSE)), and
the third-party libraries under `rexglue/thirdparty` and `thirdparty/` keep
theirs. The typewriter font in `resources/fonts` is Courier Prime, under the SIL
Open Font Licence.
