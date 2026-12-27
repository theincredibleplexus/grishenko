# GoldenEye 007 — Android (arm64) build

NativeActivity shell that packages the recompiled game (`libge.so`) and the
ReXGlue runtime (`librexruntime.so`) into an APK. Made for a controller, with
optional on-screen touch controls.

> **Status:** runs on the AYN Odin 3 Portal (Android 15), the one device this
> fork has been tested on. See the [main README](../README.md#status).

## Prerequisites

- Android SDK + **NDK 27.1.12297006** (Vulkan-capable), and **JDK 17**.
- The **ReXGlue SDK** is the `rexglue/` folder of this repository; nothing else
  has to be checked out. (`-PrexSdkDir=<folder>` builds against another copy.)
- The `rexglue` tool and **your own GoldenEye 007 XBLA XEX** (this repository
  ships none), to make `generated/`.

## Build steps

```sh
# 1. From the top of the repository: generate the recompiled game code from
#    YOUR copy (see "Building from source" in the main README).
REX_MAX_JUMP_TABLE_ENTRIES=2048 rexglue codegen ge_manifest.toml   # creates generated/

# 2. Build the APK (CMake is driven by Gradle's externalNativeBuild).
cd android
./gradlew assembleDebug

# APK: android/app/build/outputs/apk/debug/
```

`assembleRelease` needs `android/keystore.properties` to produce an APK that can
be installed (see [`docs/RELEASING.md`](../docs/RELEASING.md)).

## How it wires together

- `AndroidManifest.xml` declares `android.app.NativeActivity` with
  `android.app.lib_name=ge` → loads `libge.so`.
- The SDK's `rexglue_setup_target` links `android_native_app_glue` (exports
  `ANativeActivity_onCreate`) and `windowed_app_main_android.cpp` (`android_main`).
- `android_main` creates an `AndroidWindowedAppContext`, looks up the registered
  app, and runs the ALooper loop. `APP_CMD_INIT_WINDOW` hands the `ANativeWindow`
  to `AndroidWindow`, which builds a `VK_KHR_android_surface` for the existing
  Vulkan renderer.

## Notes / current limitations

- `arm64-v8a` only (the guest reserves a 4 GiB address space).
- Render backend is Vulkan; SDL3 (GLES/AAudio) is bundled for audio/input.
- Game data comes from one of two places, resolved identically by
  `GameSetupActivity.resolveGameRoot()` (Java) and `GeApp::ApplyChosenGameRoot`
  (`src/ge_app.h`) — keep the two in step:
  1. the folder recorded in `files/user/ge_game_path.txt` by the first-run
     setup screen (`GameSetupActivity`, the launcher entry), read in place via
     `MANAGE_EXTERNAL_STORAGE`; or
  2. the app's external files dir, when no folder has been picked — the
     `adb push` route, and the default `android_main` passes as
     `--game_data_root`.

  Only `game_data_root` moves; `log_file` / `cache_path` / `user_data_root`
  stay in app-private storage because they must be writable.
