# ZeraPS5

<p>
  <img src="docs/zeraps5-logo.png" alt="ZeraPS5" width="240" align="middle" />
  &nbsp;
  <img src="docs/zeraps5-mascot.png" alt="ZeraPS5 capybara mascot" width="64" align="middle" />
</p>

[![Windows application downloads (latest release)](docs/downloads.svg)](https://github.com/zeraps5/ZeraPS5-Releases/releases/latest)

*Windows application ZIP downloads for the latest release, including updates and tests; not unique users. Updated automatically on an hourly schedule and after a release. GitHub may delay refreshes or cache the image.*

**[Download the latest Windows build](https://github.com/zeraps5/ZeraPS5-Releases/releases/latest)** · **[Browse b1238 source](https://github.com/zeraps5/ZeraPS5-Releases/tree/v0.1.1-b1238/src)** · **[Build and contribute](CONTRIBUTING.md)** · **[Game compatibility](COMPATIBILITY.md)**

## Download and run

**Current release: [v0.1.1-b1238](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.1-b1238).**

**Built-in AGC rendering fixes.** KAGE reached its title screen and opening sequence. Little Nightmares Enhanced Edition reached its title screen. Both startup tests used an empty `system/modules` directory and the emulator’s built-in AGC implementation. [Test details](COMPATIBILITY.md#b1238-startup-tests-with-built-in-agc).

**KAGE: Shadow of the Ninja reached 60 FPS on a third-generation Intel Core i5 (Ivy Bridge)** in a project test reported on 24 November 2026. [Older CPU test and instruction compatibility](COMPATIBILITY.md#older-cpu-test).

**Latest recorded gameplay:** Quake reached the first map at approximately 33–37 FPS on Intel Iris Xe in a 23 November development session. The compatibility list gives the scope and hardware of every record, including earlier runs of Sonic Origins Plus, Sonic Superstars and Quake II.

- [Latest release, downloads, and release notes](https://github.com/zeraps5/ZeraPS5-Releases/releases/latest)
- [Download for Windows x64 — build 1238](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.1-b1238/ZeraPS5-v0.1.1-b1238-win64.zip)
- [Download matching source — build 1238](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.1-b1238/ZeraPS5-v0.1.1-b1238-win64-source.zip)

1. Download the application ZIP above, rather than GitHub’s automatic source archive.
2. Extract the ZIP to a short, writable folder (for example, `C:\ZeraPS5`) and open **ZeraPS5.exe**. Very long paths can exceed Windows extraction limits during updates.
3. Read the included instructions, then add your own games and required console libraries.

## Game compatibility

**b1238 passed 200 automated Windows checks, including 35 GPU checks.** [Release notes](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.1-b1238).

[Latest b1238 startup tests](COMPATIBILITY.md#b1238-startup-tests-with-built-in-agc) · [Game compatibility and tested builds](COMPATIBILITY.md) · [Contribute or report a result](CONTRIBUTING.md)

[b1238 technical changelog](https://github.com/zeraps5/ZeraPS5-Releases/blob/v0.1.1-b1238/CHANGELOG.md) · [Matching source revision](https://github.com/zeraps5/ZeraPS5-Releases/blob/v0.1.1-b1238/SOURCE-VERSION.txt) · [SHA-256 checksums](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.1-b1238/SHA256SUMS)

Public distribution maintained by **Metallrock (metallrockdev)**. Matching sources and FFmpeg relinking materials are also included inside the Windows package.

## Experimental software

ZeraPS5 is experimental. Compatibility, stability, and FPS are not guaranteed.
Games, firmware, keys, and console modules are not included in the packages.
Read `LEIA-ME.txt`, `docs/LIMITACOES.txt`, and `docs/RECOMPILAR.txt` inside the ZIP.

## Licensing and credits

See [LICENSE](LICENSE) and [CREDITS.txt](CREDITS.txt). Packages include component licenses,
corresponding source code, FFmpeg sources, and object files for relinking.
Private development is kept separate from this distribution repository.
ZeraPS5 is not affiliated with Sony.
