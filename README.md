<p align="center"><img src="docs/img/zeraps5-logo.png" alt="ZeraPS5" width="240"></p>

# ZeraPS5

Experimental PlayStation 5 emulation for Windows x64, maintained by **metallrockdev**.

## Version 0.1.1 build 984

Version 0.1.1 includes the Vulkan resource paths and fallbacks, native memory/fiber safety fixes, older-CPU compatibility and the compact F10 diagnostics. It remains experimental. Game results retain their tested build and hardware; see [compatibility](COMPATIBILIDADE.md) and [candidate validation](dist/docs/VALIDACAO.txt).

## Build 984 downloads and corresponding source

The Windows program and its corresponding modified source are provided as **two highlighted downloads in the same release**:

- **[Download for Windows](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.1-b984/ZeraPS5-v0.1.1-b984-win64.zip)**
- **[Download source code](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.1-b984/ZeraPS5-v0.1.1-b984-win64-source.zip)**

These links are tied to build 984 and become available when the reviewed release is published. The last public baseline used in this validation is [build 898](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.0-b898). Check the [release page](https://github.com/zeraps5/ZeraPS5-Releases/releases) for currently published downloads and SHA-256 checksums.

The versioned source asset contains the actual modified sources for this build. The automatically generated source archives on the release page describe the distribution repository. Use the versioned source asset for the emulator sources. The Windows package also contains the same source snapshot, FFmpeg source, application relink objects and response files under `sources/`.

## What to expect

ZeraPS5 is experimental. Results depend on the game version, emulator build, settings, scene and hardware. See the [compatibility list](https://github.com/zeraps5/ZeraPS5-Releases/blob/main/COMPATIBILITY.md) for each game's last documented tested version.

Build 898 adds direct PS5 fPKG loading and package-aware PlayGo status, reduces CPU/GPU synchronization work, improves texture and shader handling, and expands the launcher with play-time tracking, display modes, mod folders and shortcuts. PS4 package support is experimental and uses user-provided keys. See CHANGELOG.md and COMPATIBILIDADE.md for the recorded changes and tested scenes.

Compatibility records retain their original tested build, hardware and settings. The Last of Us Part I still produces black frames in the recorded test. Release validation is recorded alongside the versioned download.

## Run

Download the Windows ZIP, verify its checksum, extract it into a writable folder and run `ZeraPS5.exe`. Python, CMake and a compiler are not required to run the distributed executables.

Read `LEIA-ME.txt`, `docs/LIMITACOES.txt`, `docs/REPORTING.txt` and the help document for your interface language. Configure your own game folders and libraries lawfully obtained from your console. Games, console modules, firmware, keys, saves and private settings are not distributed.

### In-game performance panel

Press **F10** in the game window to show or hide the panel, or enable it in the launcher's general settings. It shows frame timing, CPU/GPU models, CPU use, RAM, committed memory, OS version, the GPU's supported Vulkan version (VK SUP) and output size. The compact text adapts to small windows.

The 0.1.1 development build also substitutes unsupported guest instructions on Ivy Bridge-era x64/AVX CPUs. General settings offer automatic detection, a forced compatibility mode for testing, and an off switch. This does not replace the GPU's Vulkan requirements; see [older-CPU testing](dist/docs/TESTE-CPU-ANTIGA.md).

RAM and commit distinguish system totals from the ZeraPS5 process. GPU usage is the Vulkan driver's estimate for this process; the driver budget and device-local heap capacity are shown separately. Integrated GPUs are labeled as shared memory. Unsupported measurements display N/A. Hardware counters refresh once per second while the panel is visible.

## Build and contribute

See the [source repository](https://github.com/zeraps5/ZeraPS5) for contributions and the [rebuild instructions](dist/docs/RECOMPILAR.txt) for the distributed materials. Small, reproducible fixes, tests, documentation and compatibility reports are welcome.

Use the matching versioned source archive for reproducible builds and patch preparation. The distribution repository does not replace that corresponding-source snapshot.

## Credits and licenses

See [LICENSE](LICENSE), [credits](dist/CREDITS.txt) and [component notices](dist/licenses/). Preserve upstream author credits and component licenses when modifying or redistributing these sources. FFmpeg licensing and corresponding sources are included with the distribution; see the rebuild instructions for relinking.

ZeraPS5 is not affiliated with Sony.
