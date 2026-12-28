# Building and testing

The program is built on your own PC from your own disc image. For most people
`install.bat` does all of it: get the [requirements](#requirements) and
[the source](#get-the-source), then follow [Quick install](#quick-install). The rest
of this page is for development. Run the commands from the repository root.

## Supported input

| Property | Value |
|---|---|
| Disc ID | `ULUS10077` |
| Version | USA v1.00 |
| ISO size | `917,307,392` bytes |
| ISO SHA-1 | `87cebe80a93c4231bdbab26ad630c6d8e2fddab5` |
| Main module | `PSP_GAME/SYSDIR/BOOT.BIN` |
| Main entry | `0x08804128` |

`EBOOT.BIN` is encrypted, but the same disc includes the plaintext main ELF as
`BOOT.BIN`. The project verifies both files and uses only the plaintext copy
for static translation.

## Requirements

- Windows 10/11 x64
- Python 3.11 or newer
- Git, to verify the toolkit checkout and its working-tree state
- CMake 3.25 or newer and Ninja
- Visual Studio 2022 Build Tools with clang-cl and a Windows SDK
- Vulkan SDK when building the default Vulkan backend. A standard
  `C:\VulkanSDK\<version>` install is detected automatically.
- `psp-recomp` commit
  `b56ff30ef5997b9f168209df8c33156e82402e7b`, pinned in
  [`config/mga2.toml`](../config/mga2.toml), with no tracked changes or
  non-ignored untracked files. A sibling checkout at
  `..\psp-recomp` is used by default; `PSP_RECOMP_DIR`, CMake's
  `PSP_RECOMP_DIR`, and generator/installer `--toolkit` options can override
  it.

The default preset downloads the pinned SDL3 3.2.20 VC development package
when SDL3 is not already discoverable by CMake. Set `MGA2_FETCH_SDL3=OFF` and
provide `SDL3_DIR` to require a local package instead.

The generator can use `PSP_RECOMP_CODEGEN_CACHE` to accelerate repeat runs;
the default cache below `%LOCALAPPDATA%\psp-recomp` is created on demand.
`PSP_RECOMP_FUNCTION_CATALOG` is optional identity evidence and is never
required for code generation. Set it to `0` to skip matching; any other
explicitly configured catalog path must exist.

## Get the source

Clone this project and the public toolkit beside each other:

```bat
git clone https://github.com/RecklessRonin/MetalGearAcid2-Recomp.git
git clone https://github.com/Tzeentchnet/psp-recomp.git
cd MetalGearAcid2-Recomp
git -C ..\psp-recomp checkout b56ff30ef5997b9f168209df8c33156e82402e7b
```

The pin is deliberate: generated code, runtime behavior, and project
integration are validated together.

## Quick install

`install.bat` verifies the source requirements, initializes the Visual Studio
x64 environment, verifies and extracts the user-owned ISO, generates the
native code, builds the project, and stages a runnable installation. It checks
prerequisites but does not install system software or copy the ISO into the
installation.

After the ISO or ZIP is selected, the installer runs a consolidated preflight
before extracting or building anything. It reports every detected blocker,
including missing or outdated build tools, Visual Studio and SDK components,
an incomplete or unsupported toolkit, invalid configured paths, and
renderer-specific requirements. Resolve each reported `ERROR`, then rerun the
installer.

Place the supported ISO beside the script under its default name, then run
from Command Prompt or double-click:

```bat
install.bat
```

You can also drag and drop the supported ISO, or a ZIP containing exactly one
ISO, onto `install.bat`. A dropped path is treated as the installation source.
ZIP inputs are extracted beside the archive and the extracted ISO is retained
because the game needs it at runtime. The installer reuses a matching extracted
ISO on later runs and never overwrites a conflicting file.

A CSO or a CHD made with `chdman createdvd` is converted once to an ISO in
`build\mga2\iso`, which the game then reads; later runs reuse it while the
source file is unchanged. CHDs compressed with zstd need Python 3.14 or the
`zstandard` package.

The default hardware build is staged in `out\install\clang-cl`. After
installation, start the game from the project root with:

```bat
play.bat
```

The startup script uses the installed hardware build when available, then
falls back to the software-only installation or an existing developer build.
The installed launcher records the verified ISO's original location and uses
an isolated `memstick` directory inside the installation for its saves.

The game checks the ISO's SHA-1 when it starts. After the first full check it
remembers the result in `iso-check.txt` beside its settings, so later starts
skip reading the whole disc until the ISO is replaced or modified. Set
`SR_ISO_VERIFY=full` to check the whole file every time.

Paths and the renderer set can be overridden:

```bat
install.bat "E:\Games\Metal Gear Acid 2 (USA).zip"
install.bat --iso "E:\Games\Metal Gear Acid 2 (USA).iso"
install.bat --toolkit "E:\Source\psp-recomp"
install.bat --install-dir "%LOCALAPPDATA%\Programs\Metal Gear Acid 2"
install.bat --software-only
```

`--software-only` uses the `clang-cl-software` preset and does not require the
Vulkan SDK. Existing `PSP_RECOMP_DIR`, `PSP_RECOMP_CODEGEN_CACHE`, and
`PSP_RECOMP_FUNCTION_CATALOG` values are preserved. The code-generation cache
and function catalog are optional. Run `install.bat --help` for the complete
option summary.

> [!IMPORTANT]
> The installer currently requires an **ASCII-only absolute ISO path**. ZIP
> inputs must also use an ASCII-only path because the extracted ISO is placed
> beside them. Non-ASCII paths cannot be handled reliably by the Windows
> launcher and the runtime's narrow-character file APIs; the installer rejects
> them before extraction. Move the ISO or ZIP to a path such as
> `C:\Games\MGA2.iso`. Full Unicode support for project, toolkit, installation,
> and save folder paths has not been validated either.

The toolkit revision and clean working tree are checked before generation and
again when configuring and building. For deliberate development with a
modified, unpinned, or non-Git toolkit, pass `--allow-unsupported-toolkit` to
`install.bat` to enable an explicitly unsupported build. Its toolkit source
identity is recorded, and changing its source, tool, or asset trees requires
regeneration. This override is not a validated release configuration.

## Run

For normal startup after installation, double-click `play.bat` or run it from
Command Prompt:

```bat
play.bat
```

Pass the supported ISO as the first argument if it has moved since
installation:

```bat
play.bat "E:\Games\Metal Gear Acid 2 (USA).iso"
```

Normal startup opens the graphics and controller launcher before entering the
game. The equivalent manual command for an unstaged developer build is:

```powershell
$env:PSP_ISO = "$PWD\Metal Gear Acid 2 (USA).iso"
$env:SR_MEMSTICK = "$PWD\memstick"
$env:SR_MODULE_LOG = "1"
out\build\clang-cl\mga2.exe --configure
```

The first windowed run opens graphics and controller setup. Save the graphics
settings, then select **Play Game** in the controller window to save the
bindings and start Metal Gear Acid 2. Reopen both dialogs later with:

```powershell
out\build\clang-cl\mga2.exe --configure
```

The configuration launcher starts the game after **Play Game** is selected;
the title-bar close button exits without launching.

Performance benchmarks and Vulkan visual validation are documented in
[`BENCHMARKS.md`](BENCHMARKS.md).

## Starting it from another program

Launchers use two opt-in `play.bat` modes, which print errors and progress
instead of opening windows:

```bat
play.bat --prepare --game "C:\Games\Metal Gear Acid 2 (USA).iso" --data "C:\Games\MGA2\recompdata"
play.bat --play --game "C:\Games\Metal Gear Acid 2 (USA).iso" --data "C:\Games\MGA2\recompdata"
```

`--play` starts `mga2.exe --play`, which uses the saved settings without the
graphics and controller windows. `--fullscreen` or `--windowed` sets the
starting window mode (`SR_FULLSCREEN`); otherwise `RECOMPLAUNCHER_MODE=bigpicture`
starts full screen. `play.bat` without these options behaves as
before.

## Extract and generate

```powershell
python tools\mga2\extract.py ".\Metal Gear Acid 2 (USA).iso"
python tools\mga2\gen.py
```

When a function catalog is available, the generator records matches as
identity evidence. It always relocates each image, maps imports, records the
function inventories, and emits split C; the optional exact cache accelerates
unchanged reruns. The main module is written beneath
`build\mga2\gen`; configured native PRXs use unique symbol prefixes beneath
`build\mga2\gen\modules`. Dynamic tables use runtime JAL resolution and verify
guest function bytes before native dispatch. Normalized catalog matches do not
authorize code reuse.

Extraction checks all configured file hashes before publishing outputs, and
generation rechecks every main and native-module input. Generation stages a
complete split-source tree and publishes a source manifest only on success;
allow enough disk space for a second generated tree during regeneration.
Single-file generation is not supported by this project's CMake build.

For manual development against an unsupported toolkit, pass
`--allow-unsupported-toolkit` to `gen.py` and configure CMake with
`-DMGA2_ALLOW_UNSUPPORTED_TOOLKIT=ON`. Use the same toolkit at both stages.

## Build

From a Visual Studio x64 developer shell:

```powershell
cmake --preset clang-cl
cmake --build --preset clang-cl --target mga2_driver
```

This builds D3D12, Vulkan, and software into one executable. The deterministic
software-only baseline remains available as a separate preset:

```powershell
cmake --preset clang-cl-software
cmake --build --preset clang-cl-software --target mga2_driver
```

Ninja builds are incremental. After changing a runtime source file, rerun the
same targeted `cmake --build` command; do not regenerate game code or delete the
build tree. Changes to generated-code compiler options necessarily rebuild all
361 generated translation units, so batch those changes and measure the
resulting executable before changing the build profile again.

## Tests

Source-only checks require neither an ISO nor the toolkit:

```powershell
python -m unittest discover -s tools\mga2\tests -p "test_*.py"
python -m compileall -q tools\mga2
python tools\mga2\check_release_contents.py
```

The content check examines known protected paths in tracked files and reachable
Git history; it is not a substitute for reviewing the release and its history.
CI runs these checks on Linux and Windows with Python 3.11 and 3.12.

The native test executables are excluded from the default build. After
generating inputs and configuring the combined preset, build them explicitly
in the same developer shell before running CTest:

```powershell
cmake --build --preset clang-cl --target mga2_display_state_tests mga2_perf_stats_tests mga2_ge_patch_math_tests mga2_graphics_config_tests mga2_texture_scaler_tests mga2_d3d12_vertex_tests mga2_vulkan_shader_state_tests
ctest --test-dir out\build\clang-cl --output-on-failure -R "^mga2_"
```

The software-only preset omits the texture-scaler, D3D12, and Vulkan targets.
Neither source-only tests nor these native unit tests establish gameplay or
renderer compatibility.

### Startup shortcut and Arena regression

The optional D3D12 integration tests need the supported ISO, a built executable,
and a completed-save memory-stick root containing `PSP\SAVEDATA\ULUS10077003`:

```powershell
$env:MGA2_STARTUP_TEST_MEMSTICK = "C:\path\to\memory-stick"
$env:MGA2_STARTUP_TEST_EXE = "out\build\clang-cl\mga2.exe"
python -m unittest -v tools.mga2.tests.test_startup_shortcut
```

By default the ISO is `Metal Gear Acid 2 (USA).iso` in the repository root;
set `MGA2_STARTUP_TEST_ISO` to use another path. The tests use temporary
graphics settings and memory-stick copies, including an empty stick. They
check the automatic startup input and main menu, then verify the Arena save
load, stage load, and rendered output with the shortcut both on and off.
The Arena replays include START pulses because scripted input replaces the
runtime's automatic startup input.
