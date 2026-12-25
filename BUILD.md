# Building engine-unreal1

The engine of Unreal (1998) at version 226, for the browser, for native Linux and Windows, and for Android. Its
source is Unreal Engine 1's v400 source, with v226's classes, network version and behaviour. The web build produces a
WebAssembly artifact that the frontend repository
([10-p/unreal-frontend-arch-private](https://github.com/10-p/unreal-frontend-arch-private)) serves; the Android
build is a Gradle project (`Android/`, below); game assets (an Unreal v226 install) live outside this repository
and no build reads them.

## Presets

All presets are in `Source/CMakePresets.json`; run `cmake --preset …` from `Source/`. Build trees go to the repo
root (`build-<preset>/`, gitignored).

| Preset | Output | What it is |
|---|---|---|
| `native` | `build-native/Unreal/Unreal.bin` + `libopenal.so.1`, `build-native/UCC/ucc-bin` | 32-bit Linux, one static binary (needs a 32-bit SDL2) |
| `native64` | `build-native64/Unreal/…`, `build-native64/UCC/ucc-bin` | the same at x86_64 (LP64) |
| `windows` | `build-windows/Unreal/Unreal.exe` + `OpenAL32.dll`, `build-windows/UCC/ucc.exe` | 32-bit Windows, MinGW-w64 (cross or MSYS2) |
| `windows64` | `build-windows64/Unreal/…`, `build-windows64/UCC/ucc.exe` | 64-bit Windows, MinGW-w64 (x86_64), the shipped 32-bit `.u` unchanged |
| `android-arm64`, `android-armv7`, `android-x86_64` | `build-android-<abi>-client/Unreal/libUnreal.so` | the Android game library without the APK (needs `ANDROID_NDK_HOME`); the APK is Gradle's ("Android" below) |
| `android-arm64-ucc`, `android-armv7-ucc` | `build-android-arm64/UCC/ucc-bin`, `build-android-armv7/UCC/ucc-bin` | the headless `ucc-bin` for Android (no SDL, renderer or audio) |
| `wasm` | `build-wasm/SDLLaunch/` | web, the development build: -O2 with DWARF and assertions |
| `wasm-debug` | `build-wasm-debug/SDLLaunch/` | web at -O0, for a bug the optimiser is suspected of |
| `wasm-perf` | `build-wasm-perf/SDLLaunch/` | web, the shipping build: -O2 compile, -O3 link, no debug info, no assertions |

```bash
source <emsdk>/emsdk_env.sh                                                  # emsdk 5.0.7; sets $EMSDK
cmake --preset wasm-perf && cmake --build --preset wasm-perf -j"$(nproc)"   # the web build
cmake --preset native    && cmake --build --preset native    -j"$(nproc)"
cmake --preset windows   && cmake --build --preset windows   -j"$(nproc)"
```

Every preset is `BUILD_STATIC`: all packages link into one executable (`--whole-archive`, `UNREAL_STATIC`), and
`appGetDllHandle` resolves a package through the internal export table (`Source/Core/Src/UnStaticExports.cpp`) instead of
`dlopen`/`LoadLibrary`. Every preset builds the stripped, GUI-less Editor package, which game content needs at run
time. The playable presets have SoftDrv and NullDrv beside the GL renderers. `ucc` (the dedicated server, `make`, the
other commandlets) is built on every native target.

## CMake options

| Option | Default | Meaning |
|---|---|---|
| `UE_WEB_PERF` | OFF | web: the shipping link (-O3 -g0, no assertions, a symbol map beside the loader) |
| `UE_WITH_PROXYNET` | ON (web only) | ProxyNetDrv and its shim `vendor/glue/proxynet-shim.js`; OFF leaves both out of the wasm |
| `UE_WEB_DEBUG` | OFF | web: compile at -O0 instead of -O2 |
| `UE_BUNDLED_OPENAL` | ON | native Linux: build openal-soft and ship `libopenal.so.1` beside the binary instead of linking the system libopenal |
| `UE_ALLOW_64BIT` | OFF | build x86_64 as a 64-bit engine; OFF demotes an x86_64 compiler to -m32 (an arm64 compiler always builds 64-bit; 64-bit MSVC is refused) |
| `BUILD_STATIC` | OFF (ON in every preset) | one binary |
| `USE_SDL` | ON | the SDL2 client and the game; OFF (the `android-*-ucc` presets) builds `ucc` alone |
| `BUILD_EDITOR` | ON | the Editor package |
| `BUILD_NOPENGLDRV`, `BUILD_NOPENGLESDRV`, `BUILD_SOFTDRV`, `BUILD_NULLDRV` | OFF, ON, ON, ON (the Windows presets have `BUILD_NOPENGLDRV` ON and `BUILD_NOPENGLESDRV` OFF) | render devices |
| `BUILD_XOPENGLDRV`, `BUILD_UTGLR` | OFF, OFF (ON in every playable preset) | the fetched render devices: XOpenGLDrv and OpenGLDrv/UTGLR |
| `USE_GL4ES` | OFF (ON on the web and Android) | build UTGLR against gl4es (desktop GL → GLES2); implies `BUILD_UTGLR` |
| `BUILD_NOPENALDRV`, `BUILD_NULLSOUNDDRV` | ON, ON | audio devices (OpenAL, silent) |
| `LOW_MEMORY` | OFF | compile for size, with smaller caches (no preset sets it) |
| `SOFTDRV_MAX_SCREEN` | 4096 (8192 on the web presets) | the bound of SoftDrv's screen-sized tables |

The web (`if(EMSCRIPTEN)` in `Source/CMakeLists.txt`) forces its own set: static, SDL, Editor, NOpenGLESDrv,
SoftDrv, NullDrv, NOpenALDrv, the null audio device, no NOpenGLDrv, `ASM=0`, `-pthread` at compile time; XOpenGLDrv
and UTGLR (through gl4es) are on by default there.

## Fetched libraries

The first configure of a preset fetches:

- openal-soft from [10-p/openal-soft-web](https://github.com/10-p/openal-soft-web), branch `ufront/web`
  (`Source/cmake/OpenALSoft.cmake`): static on the web, a shared `libopenal.so.1` on native Linux;
- libxmp `libxmp-4.7.1` (`Source/NOpenALDrv/CMakeLists.txt`; `LIBXMP_SOURCE_DIR` points at a local checkout);
- XOpenGLDrv from [10-p/XOpenGLDrv](https://github.com/10-p/XOpenGLDrv), branch `ufront` (`XOPENGL_GIT_REPOSITORY`,
  `XOPENGL_GIT_TAG`), and its texture encoders, etcpak and ARM's astc-encoder, at pinned commits (`ETCPAK_GIT_TAG`,
  `ASTCENC_GIT_TAG`); the build glue and notes are in `Source/XOpenGLDrv`;
- UTGLR from [10-p/utglr-copy](https://github.com/10-p/utglr-copy), branch `main` (`UTGLR_GIT_REPOSITORY`,
  `UTGLR_GIT_TAG`), with its build glue and notes in `Source/OpenGLDrv`;
- gl4es from [10-p/gl4es](https://github.com/10-p/gl4es), branch `ufront`, for UTGLR on the web and Android
  (`GL4ES_GIT_REPOSITORY`, `GL4ES_GIT_TAG`; `GL4ES_SOURCE_DIR` points at a local checkout);
- for `windows` when cross-compiling: SDL2 2.32.10's MinGW binaries and OpenAL Soft 1.25.2's Windows binaries,
  hash-pinned (`Source/cmake/SDL2Mingw.cmake`, `Source/cmake/OpenALMingw.cmake`).

A branch is fetched again at every configure (`cmake --preset …`), never by a plain `cmake --build`. The web
build's `meta.json` names each fetched library as `<repo>@<branch|tag>`, or `local:<path>` for a local
checkout (`FETCHCONTENT_SOURCE_DIR_<NAME>`, `LIBXMP_SOURCE_DIR`); `Source/cmake/ArtifactDeps.cmake` builds that
list from the same cache variables the fetch reads.

## The web build

The link (`Source/Unreal/CMakeLists.txt`) emits a bare loader, `SDLLaunch.{js,wasm,data}` with no HTML page, and
`meta.json` (`Source/Unreal/cmake/emit-artifact-meta.mjs`): target `unreal1-226`, engine family `UE1`, `abiVersion`
read from `vendor/glue/ue_abi.h` (2), `loaderStyle: global-module`, the git sha, the Emscripten version, the
fetched libraries, the main link flags and the files' checksums. The frontend's build validates it.

- **Threads.** The engine runs on a pthread (`-sPROXY_TO_PTHREAD`, `PTHREAD_POOL_SIZE=4`) and `#canvas` is
  transferred to it. NSDLViewport creates the WebGL context itself (`emscripten_webgl_create_context`; WebGL 2
  only, `-sMIN_WEBGL_VERSION=2`; without it SoftDrv draws instead) and presents each frame with
  `emscripten_webgl_commit_frame` under `-sOFFSCREEN_FRAMEBUFFER`; SDL2 keeps the window and input. SoftDrv
  draws into a driver-owned framebuffer that the viewport blits through a 2D context.
- **Frame loop.** `MainLoop` (`Source/Unreal/Src/Launch.cpp`) returns to the worker's event loop every frame,
  because that is when the canvas is composited, and resumes at the display's next frame (with a frame-rate cap,
  the first display frame its due time reaches; a timer while the page is hidden, or with `-TIMERFRAMES`). The wait
  is Asyncify (`-sASYNCIFY`, an `EM_ASYNC_JS` import); `emscripten_set_main_loop` is not used, because its unwind
  would cross `main()`'s try/catch.
- **Files.** WasmFS with a JSImpl backend: `vendor/glue/wasmfs-shim.js` forwards the backend's operations to the
  host-injected `Module.UE.fs.backend`, which serves game files on demand. `Engine/Config/web/{Default,DefUser}.ini` are
  preloaded into `/System`; `main()` changes to `/System`, and `appBaseDir` is the working directory.
- **Glue ABI.** `vendor/glue/` is vendored from the frontend's `@ufront/glue` at ABI version 2: `ue_abi.h` (the C
  declarations), `net-shim.js` (the `ue_net_*` imports WebRTCDrv calls, forwarded to `Module.UE.net`),
  `wasmfs-shim.js`, and `webgl-shim.js` (Emscripten's canvas resize, made to survive a lost WebGL context), plus the
  optional proxynet module (`ue_proxynet_abi.h`, `proxynet-shim.js`: ProxyNetDrv's transport). They are
  `--js-library` inputs of the link, with `Source/Unreal/msaa-backbuffer.js`. The engine exports
  `ue_exec_command`, which runs a console command and returns its output.
- **Rendering.** NOpenGLESDrv runs its GLES2 calls on WebGL 2, and so does UTGLR through gl4es
  (`Source/OpenGLDrv/WEB-INTEGRATION.md`); their antialiasing (`NumAASamples`; UTGLR's `UseAA` too) is a
  multisampled replacement for Emscripten's emulated back buffer (`msaa-backbuffer.js`), resolved at the present
  and before any read of framebuffer 0. XOpenGLDrv draws with GLES 3 and multisamples framebuffers of its own
  (`Source/XOpenGLDrv/WEB_INTEGRATION.md`). `Source/Unreal/offscreen-depth24.sh` rewrites the
  emitted loader so that emulated framebuffer has 24-bit depth and a stencil, and fails the build if the
  expected rewrites are not found.
- **Exceptions.** The engine's objects are compiled without exception support, so on the web a throw is never
  caught: package and map loading fail soft there instead (a failed load resolves to NULL, a bad startup map
  falls back to the menu), and `appThrowf` prints `[appThrowf] <message>` before it throws. openal-soft throws
  internally, so its objects use `-fexceptions` and the link enables catching for them
  (`-sNO_DISABLE_EXCEPTION_CATCHING`). The link also has `-sEXCEPTION_STACK_TRACES`: a throw nothing catches (an
  `appError`'s `throw(1)`, an `appThrowf`) reaches the page as an Error named after the thrown type, with `what()`
  as its message and the stack from the throw site, which the page's crash record keeps.
- **Network.** WebRTCDrv (web only) is the net driver: a configured `IpDrv.TcpNetDriver` is replaced with
  `WebRTCDrv.WebRTCNetDriver` at startup. A `<room>?connect` startup URL joins a room; the stock "Find Local
  Servers" menu lists rooms through a synthetic LAN (`Source/WebRTCDrv/WebRTCLan.cpp`). The listen peer's
  prefix is `u1`.
- **Proxy networking.** `NetworkDevice=ProxyNetDrv.ProxyNetDriver` joins a native server through the frontend's game
  proxy; `[ProxyNetDrv.ProxyNetDriver]` holds its net settings, and a missing value falls back to a built-in one
  (logged). In that mode the in-game server browser lists the proxy's servers. Hosting stays with WebRTCDrv.
- **Exit.** A normal exit returns the page to the launcher.

## Native Linux

`native` links the bundled openal-soft (`DT_NEEDED libopenal.so.1`, found through `$ORIGIN`) and copies it beside
the binary: a run tree that takes `Unreal.bin` takes `libopenal.so.1` with it. Its backends are those the build
host's headers allowed (the configure log lists them under `Building OpenAL with support for the following
backends`), each loaded at run time. `-DUE_BUNDLED_OPENAL=OFF` links the system library instead.

A server advertises its address to the LAN (the beacon behind "Find Local Servers"). When the host name resolves to
a loopback address (Debian and Ubuntu map it to `127.0.1.1`), the address of the first interface that
is up and not a loopback is used instead (one that can broadcast first; `WinSock: <name> resolves to a loopback
address, using <ip>` in the log); `-MULTIHOME=<ip>` names it outright.

The log goes to `System/Unreal.log` (`LOG=<file>` names another) and every line is mirrored to stdout. SIGTERM,
SIGINT and SIGHUP request a clean exit (`Signal: SIGINT [interrupt]: requesting exit.` on stdout). Another one within
two seconds is ignored; a later one ends the process at once, as the first one does under `ucc make`. The engine takes its base directory from the
executable's path, so the binary must sit in the run tree's `System/`.

## 64-bit (LP64)

`native64`, `windows64` and the 64-bit Android ABIs build an engine that runs the retail 32-bit `.u` packages unchanged; 32-bit targets
are unaffected. What it rests on (general code, not `#if`-guarded):

- **Script object references are 4-byte object indices** in memory (`UObject::GetScriptObject`), so
  bytecode keeps the layout the 32-bit compiler gave it. Every multi-byte operand is read by copy
  (`ReadScriptOperand<T>`, `ALWAYS_INLINE`).
- **The script mirror.** Every header that declares a scripted native class is `#pragma pack(push,4)`; object
  properties align to 4; the script variables that stand in for C++ data (the object header, secondary
  vtables, private pointers) take their C++ size (`NativePlaceholderSize`, `Core/Src/UnClass.cpp`). A native
  class whose C++ size differs from its script layout is a fatal error (`[layout]`).
- **Layout values in packages** are recomputed on load and written in the 32-bit script format on save: a
  function's `ParmsSize`/`ReturnValueOffset` and a database class's `ClassRecordSize`. The script compiler writes
  the script format too (`ScriptFormatElementSize`, `ScriptFormatStructSize`, `ScriptFormatOffset`), so a 64-bit
  `ucc make` writes the bytes a 32-bit one does but for the package GUID.
- A call lays each parameter where the callee's linked property reads it; a None context clears its whole
  destination; `PTRINT`/`UPTRINT` wherever a pointer passes through an integer.

Test tools (headless, on an Xvfb display, loopback only):

```bash
UE_ASSETS_DIR=<game folder> tools/dev/mkrun.sh build-native64 <run-tree>   # a run tree with its own Save/Cache
cd <run-tree>/System
gdb -batch -x <repo>/tools/dev/layout-sweep.gdb --args ./ucc-bin make                # script vs C++ offsets
DISPLAY=:98 gdb -batch -x <repo>/tools/dev/layout-sweep.gdb --args ./Unreal.bin -NULLRENDERER
./Unreal.bin "DmDeck16?game=U64Test.U64Game" -server        # U64 DONE passed=<n> failed=0
<repo>/tools/dev/botmatch.sh <server-tree> 300 [<client-tree>]                     # a dedicated server + a client
unshare -rn <repo>/tools/dev/census/play.sh <tree> -NOPENGLESRENDERER "DmDeck16?game=UnrealShare.DeathMatchGame" /tmp/p \
    "stat global" "rmode 1" shot "savegame 5" "open ?load=5"
<repo>/tools/dev/inputtest/run.sh <tree> <repo>/tools/dev/inputtest/move.scen <out-dir> \
    "DmDeck16.unr?Game=UnrealShare.DeathMatchGame" -SOFTWARERENDERER "-ini:System:[UnrealShare.DeathMatchGame]:InitialBots=0"
<repo>/tools/dev/inputtest/rate.py <out-dir>/game.log 0                              # speed and direction per tag
```

- `-INPUTTEST=<file>` opens the input test channel (`Source/NSDLDrv/Src/NSDLInputTest.h`): commands appended to the
  file drive a virtual SDL game controller that takes the pad's place, run console commands and watch the player
  once per input tick. `tools/dev/inputtest/run.sh` runs the native build under Xvfb with it and feeds it a scenario
  (`move.scen`: the move stick's speed against tilt and its directions); `rate.py` reads the watch lines.

- `tools/test/U64Test` holds the script VM checks; it is compiled by `ucc make`
  (`EditPackages=U64Test` in Unreal.ini, the folder beside `System`), and must pass on 32-bit before 64-bit.
- `tools/test/MemCacheTest` holds checks of the memory cache (`FMemCache`) that need only Core. The native
  presets build it as `build-<preset>/MemCacheTest.bin`; it needs no run tree, prints one line per check and
  exits 1 when one fails.
- Run the layout sweep in both hosts: some reflected layouts exist in only one of them.
- `tools/dev/census/` (`census.py`, `gcovdump.c`) reports which engine functions a `--coverage` build ran. Keep
  the preset's `-DASM=0` in the coverage flags.
- The engine writes its ini back on exit, and a `-*RENDERER` switch is saved as the player's choice
  (`botmatch.sh` restores the trees' ini files). An `appError` leaves the process waiting on SDL's message box
  (`play.sh` stops at a `Critical:` line).

## Windows (MinGW-w64)

`windows` cross-compiles for `i686-w64-mingw32` (`Source/cmake/toolchain-mingw-w64.cmake`) or builds from an MSYS2
`MINGW32` prompt, where pacman's SDL2 is used and nothing is fetched for it. The preset builds a 32-bit exe;
`windows64` builds a 64-bit one for `x86_64-w64-mingw32` (Windows is LLP64: `long` stays 4 bytes, pointers are 8).

- SDL.h renames `main()` to `SDL_main`, and SDL2main provides the `WinMain` that calls it (`-lmingw32 -lSDL2main`
  before `-lSDL2`).
- The GCC runtime and winpthread link statically, so the exe imports only system DLLs and `OpenAL32.dll`, which
  the build copies beside it. `ucc.exe` is the console program.
- `Source/Unreal/Src/Res/LaunchRes.rc` finds its icon beside itself (the build passes that directory to windres).
- Renderers: NOpenGLDrv (the default), XOpenGLDrv and UTGLR through the system `opengl32`, SoftDrv and NullDrv. NOpenGLESDrv is not built (`BUILD_NOPENGLESDRV` is
  off in both presets): a GLES2 context on Windows needs ANGLE's `libEGL.dll`/`libGLESv2.dll` beside the exe. An ini
  or a saved choice that names it starts on NOpenGLDrv (`persisted render device ... -> preference order` in the
  log).
- The exe is a GUI program: read `System/Unreal.log`. In a console, Ctrl-C, Ctrl-Break or closing it requests a
  clean exit.

Without Windows, `wine` and Xvfb check that it starts (CPU-only renderers):

```bash
Xvfb :99 -screen 0 1024x768x24 &
export WINEDLLOVERRIDES="mscoree,mshtml="    # a new prefix otherwise waits on the Mono/Gecko installers
DISPLAY=:99 WINEPREFIX=<prefix> wine Unreal.exe -SOFTWARERENDERER   # or -NULLRENDERER
WINEPREFIX=<prefix> wineserver -k
```

Check the log for `Opened viewport` and `Init: Game engine initialized`. Copy the exe and `OpenAL32.dll` into the run
tree (the base directory comes from the binary's path) and dereference asset symlinks (`cp -rL`). Without a renderer
switch and on a real display, NOpenGLDrv runs on the host's GPU (`Got OpenGL <version> (<GPU>)` in the log).

## Android

`Android/` is a Gradle project (Android Gradle plugin 9.4.0, Gradle 9.6.0 through the wrapper) whose
`externalNativeBuild` is `Source/CMakeLists.txt`, configured with the NDK for `armeabi-v7a`, `arm64-v8a` and
`x86_64` (32-bit and 64-bit ARM devices, x86 Chromebooks and the emulator, in one APK). The APK holds the engine
(`libUnreal.so`: the static package set, openal-soft and libxmp in it, `SDL_main` in
`Source/Unreal/Src/Launch.cpp`), `libSDL2.so`, the process set-up bridge (`libunreal1_android_bridge.so`) and the
Android `Default.ini` and `DefUser.ini`; the game folder stays on the device's storage.

Ubuntu's packages (Debian's `google-android-*-installer`s fetch Google's SDK parts into `/usr/lib/android-sdk`):

```
sudo apt install openjdk-17-jdk cmake ninja-build adb android-sdk-platform-tools-common \
  google-android-cmdline-tools-19.0-installer google-android-platform-36-installer \
  google-android-build-tools-36.0.0-installer google-android-ndk-r28c-installer
printf 'sdk.dir=/usr/lib/android-sdk\ncmake.dir=/usr\n' > Android/local.properties   # this machine's SDK and CMake
```

```
cd Android
./gradlew assembleRelease      # -> app/build/outputs/apk/release/app-release.apk (assembleDebug: the debuggable one)
adb install -r app/build/outputs/apk/release/app-release.apk
#   -Psdl2Dir=<dir>       a local SDL2 checkout (or SDL2_SOURCE_DIR)
#   -PunrealAbis=x86_64   a test APK for one ABI (a comma-separated list) instead of all three
#   -PxopenglDir=<dir>    a local XOpenGLDrv checkout (or XOPENGL_SOURCE_DIR)
#   -PnativeDebug         the engine at the Gradle variant's own build type (-O0 for debug)
```

- Signing: every variant is signed with the key the Gradle property `ueAndroidSigning` names, a properties file kept
  outside the repository (`storeFile`, `storePassword`, `keyAlias`, `keyPassword`), set in `~/.gradle/gradle.properties`
  or as `UE_ANDROID_SIGNING`. One key signs every release, so each APK installs over the last; without the property
  the build uses the debug key.
- The Gradle daemon runs on an installed JDK 17 (`gradle/gradle-daemon-jvm.properties`), whatever `java` is on the
  `PATH`; Android Studio opens `Android/` as it is.
- The SDK parts are the packages' exactly: `compileSdk` 36 (platform 36), build-tools 36.0.0 (what AGP 9.4 asks for)
  and NDK 28.2.13676358. The SDK in `/usr/lib/android-sdk` is read-only, so a part AGP would download instead fails
  the build with its name. `targetSdk` stays 34 (Android 14's behaviour for the app); `minSdk` is 24 (Android 7:
  reading the game folder in place from shared storage asks for All files access from Android 11, the storage
  permission before).
- `if(ANDROID AND USE_SDL)` in `Source/CMakeLists.txt` forces the set: static, SDL, Editor, NOpenGLESDrv (the device's OpenGL
  ES 2 through SDL's EGL), XOpenGLDrv (OpenGL ES 3), UTGLR through gl4es (OpenGL ES 2), SoftDrv, NullDrv, NOpenALDrv, the null audio device, no NOpenGLDrv, `ASM=0`,
  `-fno-delete-null-pointer-checks`. The arm64 compiler builds the 64-bit (LP64) engine (above), the armeabi-v7a one
  the 32-bit engine.
- SDL2: one checkout for SDL's C library (`Source/cmake/SDL2Android.cmake` builds it shared, handed the checkout as
  `FETCHCONTENT_SOURCE_DIR_SDL2`) and SDL's Java classes (`SDLActivity`, compiled from its `android-project`
  sources), so the two always match; the build clones `release-2.32.x` once into `Android/build/SDL2`. The engine's
  `"SDL2/SDL.h"` includes resolve through a link to the checkout's `include/`.
- openal-soft (`Source/cmake/OpenALSoft.cmake` ANDROID) is a static archive on the OpenSL ES backend, without C++20
  modules (the NDK's clang rejects libc++'s range adaptors across a module boundary) and without RTKit; libxmp is
  fetched as for Linux.
- The engine is built `RelWithDebInfo` in every Gradle variant.
- The Android inis (`Engine/Config/android/{Default,DefUser}.ini`, generated by `tools/dev/sync-android-ini.py` from the
  native ones without `BorderlessFullscreen`; `--check` fails when they are not that) are installed into the game
  folder's `System/` before every start, only where they differ. `Unreal.ini` and `User.ini` are derived from them on a
  folder without them; a retail `Unreal.ini` is kept, and its WinDrv, Galaxy and SoftDrv choices are replaced at startup
  as on every target.
- The game folder: a folder `Unreal` with `System/`, `Maps/`, `Textures/`, `Sounds/`, `Music/` (an Unreal v226
  install without its binaries). The engine reads it by path, so the launcher (`MainActivity`) offers:
  - the app's internal copy (`/data/data/com.unreal1.android/files/Unreal`, fast, deleted with the app), made from
    a folder chosen with Android's folder picker ("Choose the Unreal folder": the app gets that folder only, on the
    shared storage or an SD card) by "Copy to internal storage" (only what is new or changed: a stopped copy
    resumes; with no folder chosen yet it opens the picker first), after which the game runs from the copy;
  - the game in place on shared storage: in the app's own folder (`Android/data/com.unreal1.android/files/Unreal`)
    with no permission, or at `/sdcard/Unreal` or the top of an SD card with All files access. Starting from there
    without it asks "Allow access to all files?" with Allow access (Android's page for it; the game starts on the
    way back once it is on), Copy to internal storage, or Cancel.

  It also clears the internal copy, and copies the settings and saves (`System/Unreal.ini`, `System/User.ini`, `Save/`) back to the
  chosen folder (or the shared one). Its resolution scale (a slider from 0.25 to 1 and a field that takes 0.1 to 4,
  above 1 supersampling; 1, the screen's own resolution, by default) sizes the surface SDL draws to
  (`GameActivity.applyRenderScale`, `SurfaceHolder.setFixedSize`): the compositor scales it to the screen and the
  engine sees a window of that size. SDL's surface view (`FrameSurface`) scales every touch and mouse position from
  the screen to that surface before SDL reads it, so a position lands where it is drawn at every scale.
  The launcher's renderer selection, at the bottom of its page (the game's choice, then NOpenGLES, XOpenGL, UTGLR and
  Software; Null for debugging), adds that render device's `-*RENDERER` switch after any command line the launcher was started
  with. The game keeps the device it last started with, also under "The game's choice": a device whose GPU draws the
  default wrong is switched once.
- The log goes to logcat: every `Unreal.log` line under the tag `Unreal`, what is printed to stdout under
  `Unreal-stdio` (`adb logcat -s Unreal Unreal-stdio UnrealBridge SDL`); `System/Unreal.log` is written as on a desktop. The GL
  window asks EGL for a 24-bit depth buffer (SDL's Android default is 16 bits).
- An engine command line from adb, to the launcher (the game's activity is not exported), whose countdown then
  starts the game:

  ```
  adb shell am start -n com.unreal1.android/.MainActivity --es com.unreal1.android.ARGS 'DmDeck16'
  ```

The client on Android: the window is the whole screen (immersive, landscape either way up; `SetClientSize` and the
menus' resolution take the surface's size whatever is asked), a touch is the mouse only in the menus that show a
cursor (UWindow's: the server browser), off the on-screen pad's keys, the system's Back is Escape except on the
first page of the menu while no game runs (the intro map, `[URL] LocalMap`, or the entry level), where it asks
"Exit game?" (Cancel focused; the pad's A clicks the focused button, B cancels, the D-pad moves between Cancel and
Exit; Exit quits through SDL, so the engine saves and shuts down as usual), and the on-screen pad is a virtual SDL controller fed from the
app's overlay (`Source/NSDLDrv/Src/NSDLAndroid.cpp`, `Android/app/src/main/java/com/unreal1/android/PadOverlayView.java`):
in the menus a D-pad, A B X Y, Start, Back and the shoulders and triggers (the menus' pad map: A is Enter, B
Escape, the D-pad the arrows); in a game a move stick (left half) and a look stick (right half) where the finger
lands, the triggers, A B X Y, the shoulders, the stick clicks, a small D-pad, Start and Back (the `Joy` bindings).
The move stick moves in the drag's direction and tilts fully as the launcher's "On-screen pad: move stick" settings
say: full speed at a drag of 12 dp from its base (4 to 60) and a dead zone of 3 dp for a resting finger (0 to 10,
always below full speed), saved with the launcher's other settings and handed to the game when it starts
(`GameActivity.EXTRA_MOVE_FULL_TILT_DP`, `EXTRA_MOVE_DEAD_ZONE_DP`); past full tilt its base follows the finger. The
game reads it as any pad's left stick (`PadTiltSpeed`, below).
It is the pad the game reads unless a real pad was connected first (it then stays off and its overlay hides; a real
pad connected later takes over, and the on-screen pad takes the place back when it goes); the "pad" key at the
bottom hides it. The pad last used is player one's: a real pad's button, or a stick, trigger or hat pushed half way
(Android's input events, `GameActivity.dispatchKeyEvent`/`dispatchGenericMotionEvent`), hides the whole overlay and
gives that pad the place; a touch on the screen shows the overlay again and gives the place back to the on-screen
pad (`nativeTouchPadWant`, `UNSDLClient::SwitchTouchPad`). The touch that shows it does nothing else, nor does the
real pad's press that takes the place.

Gyro aiming is the launcher's "Gyro aiming" switch (off by default) and its horizontal and vertical sensitivities (0.1
to 5, 1 by default), saved with the other settings and handed to the game when it starts (`GyroAim.EXTRA_GYRO_AIM`,
`EXTRA_GYRO_YAW_SCALE`, `EXTRA_GYRO_PITCH_SCALE`). A sensitivity is view degrees per device degree: at 1 the view
turns as far as the device. `GyroAim.java` reads the gyroscope and gravity while the game is in front, in either
landscape: tilting the device's top edge towards the player looks up; left and right is the turn about the world's
vertical ("player space": turning the device, and twisting it like a wheel once it is tilted back), never more than
the device's own turn and twist. In play `UNSDLClient::ApplyGyro` (`NSDLAndroid.cpp`) adds the turn to the player's
`aTurn` and `aLookUp` in whole rotation units (65536 a turn, the rest carried to the next tick), past ReadInput's and
the player state's scales, so the mouse's sensitivity and smoothing do not change it. The zoom slows it as it slows the
mouse: the turn is times `DesiredFOV` over the player class's default `DesiredFOV`, the field of view the rifle's zoom
returns to (1 unzoomed, at any aspect ratio, since AutoFOV widens only the drawn view). While a menu is up, or over a
load (the game not ticking for half a second), it is dropped. There is no smoothing, acceleration or dead zone. With
`-UFRONTLOG` the log has the totals once the gyro rests (`Gyro: <yaw> degrees right and <pitch> up in play in all, <n>
yaw and <n> pitch units (zoom <z>)`: the degrees before the zoom, the units after it, the zoom of the last turn).

In the background (the home screen, the recent apps, another app on top) the game is suspended. SDL's activity
pauses on `onStop`, and its event pump then blocks the game thread until the app returns, so nothing ticks;
NOpenALDrv pauses its OpenAL device (`alcDevicePauseSOFT`, ALC_SOFT_pause_device) on SDL's
`SDL_APP_DIDENTERBACKGROUND`, just before the block, so openal-soft's mixer and the OpenSL ES output stop and no
sound plays, and resumes it on `SDL_APP_WILLENTERFOREGROUND`; the overlay stops reading the engine's state while it
cannot be seen. Back in the foreground SDL restores the GL context on the new surface and the game goes on where it
was (`NOpenALDrv: output paused (the app is in the background)` / `output resumed` in the log).

## Run-time behaviour shared with the other engines

- **Render devices.** `-NOPENGLRENDERER` (native and Windows), `-NOPENGLESRENDERER` (Linux, the web and Android),
  `-XOPENGLRENDERER`, `-UTGLRRENDERER`, `-SOFTWARERENDERER`, `-NULLRENDERER` pick the device before `Engine->Init`; a switch whose device initializes is
  saved as the player's choice (`[Engine.Engine] ufrontUserRenderDevice`). Without a switch the saved device is used
  when it is in the build and is a hardware default or the player's choice, else the first of NOpenGLESDrv,
  NOpenGLDrv, XOpenGLDrv and UTGLR that the build has: NOpenGLDrv on Windows, NOpenGLESDrv elsewhere. The web, native
  and Android `Default.ini` name NOpenGLESDrv. A device that cannot
  start (a window or GL context the driver cannot give; no WebGL context in the browser; a failed Init) gives way to
  SoftDrv for the rest of the run, in a window without GL (`Render device <device> cannot start: falling back to
  SoftDrv.SoftwareRenderDevice for this run`, once), and `ToggleFullscreen` keeps SoftDrv. Nothing is written to the
  ini, so the next start tries the chosen device again.
- **Subsystems.** Before `Engine->Init`, a configured `ViewportManager`, `AudioDevice` or `NetworkDevice` the build
  does not contain (a retail ini names `Galaxy.GalaxyAudioSubsystem`) is replaced by the best one it has
  (NSDLClient; NOpenALDrv, then SoundDrv; TcpNetDriver, or WebRTCNetDriver on the web) and logged.
- **Fullscreen.** Alt+Enter and `ToggleFullscreen` switch between the window and fullscreen, and
  `[NSDLDrv.NSDLClient] StartupFullscreen` starts in fullscreen. On the native desktop, with `BorderlessFullscreen`
  (True) fullscreen is SDL's desktop fullscreen: the window covers its display at the display's own resolution, the game renders at that
  size (`NSDLViewport: borderless fullscreen at <w>x<h>`), `FullscreenViewportX/Y` are left as they are, and `SetRes` (the
  menus' resolution) is not applied there (`SetRes <w>x<h> not applied: borderless fullscreen stays at <w>x<h>`).
  With `False` fullscreen is exclusive: the display changes to the mode nearest `FullscreenViewportX/Y`, and `SetRes` changes
  the mode and keeps its size in `FullscreenViewportX/Y`. Leaving fullscreen gives the window back its size. The web and Android
  builds do not read the key.
- **Antialiasing and anisotropic filtering.** NOpenGLESDrv and NOpenGLDrv have `NumAASamples` (default 4; 0 or 1 is
  off) and `MaxAnisotropy` (default 16, clamped to the driver's maximum), UTGLR the same two and the switch `UseAA`.
  Natively NSDLViewport asks for the device's sample count when it creates the window. Log lines: `GLES2:`/`OpenGL:
  antialiasing <n>x (multisampled window|multisampled back buffer)` or `… antialiasing off`; UTGLR on the web: `AA: <n>x
  multisampled back buffer` or `AA: off`. XOpenGLDrv (`UseAA`, `NumAASamples`) multisamples framebuffers of its own.
- **AutoFOV.** `[ufront.AutoFOV]` `AutoFOV` (0 off, 1 Hor+, 2 Adaptive, the default), `ReferenceAspect`,
  `WeaponScale`; `[AutoFOV]` log lines with `-UFRONTLOG`.
- **`-UFRONTLOG`.** Also logs the port's diagnostic and repeated lines (`GUfrontLog`): the `[AutoFOV]` lines, the
  per-actor travel lines (`[ufront/travel] SKIP`/`EXPORT`, `SpawnPlayActor: Spawned travelling actor`), the
  `[WebRTC-LAN]` discovery rounds and the first reverb zone. The tests pass it; a player's log leaves them out.
  Status lines, warnings, errors and console-command answers are always logged.
- **Command line.** `-ini:<File>:[<Section>]:<Key>=<Value>` sets a config key at startup (`User` and `System` both
  mean the one default ini); a token that does not fit the 4,096-character command line is dropped whole, with a
  warning.
- **Frame-rate cap.** `[Engine.Engine] FrameRateCap` (default 120, 0 uncapped) when no net or demo rate applies.
- **Cheats and the FPS log.** `WHEREAMI` prints `<x> <y> <z> <yaw> <pitch>`; `TELEPORT <x> <y> <z> [<yaw>
  [<pitch>]]` moves the local player. Allowed in a standalone game and for a listen host, refused elsewhere unless
  `[Engine.GameEngine] AllowNetCheats=True`; each use logs a `Cheat:` line. `[Engine.GameEngine]
  FpsLogSeconds=<s>` or `FPSLOG <s>` logs an `FPS:` line every `<s>` seconds.
- **Default inis.** The engine makes `Unreal.ini` and `User.ini` from `Default.ini` and `DefUser.ini` when they are
  missing. `Engine/Config/web/` holds the web pair; `tools/dev/sync-native-ini.py` writes the native pair,
  `Engine/Config/{Default,DefUser}.ini`, from it, and `tools/dev/sync-android-ini.py` the Android pair from the native one
  (`--check` verifies each).
- **ucc.** `ucc help` lists the commandlets the game's `.int` files name; `ucc <name>` runs one of those or any linked
  into the binary (`batchexport`). Files that `#exec` lines name are found with backslashes and in any case, on Linux too.
- **Config.** `SaveConfig` writes the file at once; `FLUSHCONFIG` writes the whole config cache. A setting is one line of
  its file: its name and its value end at their first line break, and a section named over two lines is not written.
- **Limits.** A mesh has 16 textures and 65,535 vertices a frame at most, a texture 12 mips and sides of 8,192 pixels, a fire
  or water texture sides of 256.
- **Playing on a server.** `appServerScript()` is true while the level comes from a remote server, and on a client from
  the first package opened that a server sent (a `.uxx` or `.tmp` file, by any path) until the game exits.
  `[Core.System]`, `[Engine.StatLog]` and `CdPath` then keep their values, an object's config and the demos of `DEMOREC`
  go into the System folder, commandlets started by script (`Commandlet.Main`) and the log files of `StatLogFile` and
  `TimeDemo` are not available, a server's level is not saved, and an address outside the game opens only when it is http,
  https, ftp or mailto and has no spaces, quotes or `<`, `>`, `|`. Servers are not limited, nor is a client that has only
  met installed packages once it has left.
- **The original rules for servers.** `[ufront.Servers]` of `Unreal.ini`, read once at the start.
  `OriginalServerScripts=True`: none of the limits above, nor those of `RELAUNCH` below, as in v226.
  `OriginalServerSaves=True`: a game on a server can be saved. The game itself never writes this section.
- **New connections.** A server on UDP takes 60 new connections per address and minute, then ignores that address until
  the minute is over: `[IpDrv.TcpNetDriver] MaxConnPerIPPerMinute` (0 or no key is 60, a negative value no limit).
- **Status queries.** A server's query port gives an address 8 answers at once and then one a second, and 100 a second in
  all.
- **A player's calls.** `ServerReStartGame` starts the map again only once the match has ended for that player (the pawn
  is in its `GameEnded` state), and `ShowPath` makes one path marker a second per player. A call at another time is
  ignored (`DevNet` in the log).
- **Downloads.** A client downloads packages of 1 GB at most.
- **Relaunch.** `RELAUNCH <arguments>` (Epic's command; the multiplayer server menu's dedicated start sends
  `<url> -server`): the game exits and its running executable starts again with the arguments. On Windows it starts
  at the command, as Epic's did; on Linux once the old process has ended. With `-server` the game binary is the
  dedicated server. An Android app closes; on the web it is a fatal error, `Failed to launch process. Relaunch:
  <arguments>`. It is not available on a server's level, nor to a key's binding or an alias (`GInputCommands`).
  It takes `LOG=` with the plain name of a `.log` file, which is one in the System folder, and `INI=` and `USERINI=` with
  the ini files of the running game, and leaves out the other options that name files or settings (`EXEC=`, `INPUTTEST=`,
  `-ini:` and others); the log has a warning for each argument left out.
- **The player's class.** One that cannot be loaded gives way to `[DefaultPlayer] Class` of `DefUser.ini`, then to the game's.
- **Language.** `[Engine.Engine] Language` (`Init: Language: <ext>` in the log); localized properties are read from
  `<Package>.<lang>`, falling back to `<Package>.int` per key.
- **Game pads.** `[NSDLDrv.NSDLClient] UseJoystick` (on by default) is read every tick, so the game's own option
  (`windrv.windowsclient usejoystick`, which `GET` and `SET` take for this client's) opens or closes the first pad at
  once; pads hot-plug; sticks and triggers are read from the pad's state. The left stick is the move stick: its dead
  zone (`DeadZoneXYZ`, 0.1) is radial, so every direction between the axes keeps both of its parts. Out of it a player
  with physics gets the direction at full length on the bindings, so it sets off
  at once as on a key, and, with `PadTiltSpeed` (on unless the ini says False), the tilt past the dead zone is that share
  of full speed (`GMoveStickPawn`, `GMoveStickSpeed`, read in `APawn::calcVelocity`). On a client of a server the server
  moves the player at its own speed and corrects the client. With the switch off, a tilt below `PadWalkTilt` (0.5 of the
  stick's travel; 0 never) walks, as the Walking button does: the stick keeps a bit of its own set in the player's `bRun`
  (the Walking key writes the whole byte; the stick sets its bit again the next tick), and the moves a client sends to
  its server carry `bRun`. A spectator, moved directly by its input, gets X and Y as they are. The right stick keeps a
  dead zone per axis (`DeadZoneRUV`).
- **Pads in the menus.** In the game's own menus A is Enter, B, Back and Start are Escape, Y and X answer yes and no and
  the D-pad is the arrow keys (`GameMenuKey` in `NSDLViewport.cpp`). While UWindow shows its cursor (the server browser),
  any pad press or a stick pushed out of its dead zone gives the cursor to the pad: the left stick moves it (across the
  viewport's width in `PadCursorSeconds` at full tilt), A clicks, Back and B are Escape, Start is Enter, the D-pad is the
  arrow keys (`GPadMenuKeys`), and the keys bound to `Fire` and `AltFire` click left and right. The mouse's own motion (a
  touch's on Android) takes the cursor back. A menu that waits for a key to bind gets the pad's own keys.
- **Saves** are made where the game runs: `SAVEGAME` at a client of a server says so. They sort their name, import and
  export tables with a stable sort, so the same save gives the same file on every platform.

## Release archives

`vendor/release/package.py` makes the release archives, the same way in CI and for a versioned release. It is
vendored from the frontend (`packages/build/engine-release/package.py`, written and checked by its
`packages/build/bin/vendor-release.mjs`): re-vendor it, never edit it here. This game's data is
`release/release.json`: each platform's files in its build tree, the default inis the archives ship, and the text of
their `README.txt`.

```bash
python3 vendor/release/package.py check                     # release.json names files that exist
python3 vendor/release/package.py version                   # 1.2.0 at a release tag, else git describe
python3 vendor/release/package.py archive linux-x86_64 --version 1.2.0 --out <dir> --kind release
python3 vendor/release/package.py notes --version 1.2.0 --kind release   # the release text's install part
```

`archive <platform>` writes `unreal-<version>-<platform>`: `linux-x86` and `linux-x86_64` (`.tar.gz`, from
`build-native` and `build-native64`: `Unreal.bin`, `libopenal.so.1` and `ucc-bin`), `windows-x86` and `windows-x86_64` (`.zip`,
from `build-windows` and `build-windows64`: `Unreal.exe`, `OpenAL32.dll` and `ucc.exe`). Each holds `System/` with those
files and `Engine/Config/{Default,DefUser}.ini`, and a `README.txt` for its platform. `archive android` copies the APK Gradle's
`assembleRelease` wrote as `unreal-<version>-android-test.apk`, or `-android-release.apk` with `--kind release`.

## CI

`.github/workflows/build.yml` runs on every push and pull request. It checks the generated inis
(`tools/dev/sync-*-ini.py --check`) and `release/release.json`; builds `native` and `native64` (in an
`ubuntu:24.04` container), `windows` and `windows64`, `wasm` and the Android APK; checks that each Linux build is one
engine binary, that each Windows exe imports only system DLLs, that `meta.json` names the commit built and that the
APK packages all three ABIs and is signed with the key the job made; and uploads each platform's release archive,
the APK (`unreal-<version>-android-test.apk`, `assembleRelease` signed with that throwaway key: it cannot update an
installed release) and the web build for 7 days. The version is `package.py version`'s. A push to `main` also
replaces the rolling `latest` release with those files and the packer's notes. CI does not run the game, and it makes
no versioned release.
