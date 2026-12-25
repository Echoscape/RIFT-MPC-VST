# Rift by ECHOSCAPE

Rift: a granular multi-effect (pitch, stretch, freeze, grain delay, FX slots, drawn envelopes and macros) that also plays Portal presets (.xml).

![Rift](previews/Rift_PERFORM.png)

| | |
|---|---|
| ![GRAINS](previews/Rift_GRAINS.png) | ![TIME](previews/Rift_TIME.png) |
| ![FX](previews/Rift_FX.png) | ![MASTER](previews/Rift_MASTER.png) |
| ![MOD](previews/Rift_MOD.png) |   |

## Downloads (version 2.0.0)

- [`ECHOSCAPE-Rift-v2.0.0-MPC-Gen1.zip`](dist/ECHOSCAPE-Rift-v2.0.0-MPC-Gen1.zip): MPC Live, Live II, One, One+, X, X SE, Key 61/37, Force (32-bit)
- [`ECHOSCAPE-Rift-v2.0.0-MPC-Gen2.zip`](dist/ECHOSCAPE-Rift-v2.0.0-MPC-Gen2.zip): MPC Live III, MPC XL and later (64-bit); effects also load on the MPC Sample
- [`ECHOSCAPE-Rift-v2.0.0-Windows-CLAP.zip`](dist/ECHOSCAPE-Rift-v2.0.0-Windows-CLAP.zip): Windows 64-bit CLAP
- [`ECHOSCAPE-Rift-v2.0.0-Windows-VST3.zip`](dist/ECHOSCAPE-Rift-v2.0.0-Windows-VST3.zip): Windows 64-bit VST3

The same zips can be attached to a GitHub release.

## Install on the MPC

Needs MPC OS 3.10.1 or later with External Plugin Support turned on:
Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support.

  1. Unzip.
  2. Copy the folder "ECHOSCAPE - VST - Rift" into a folder named "VST2 Plugins"
     at the top of your MPC's drive (internal drive, SD card or USB stick). Create the folder if needed.
  3. Restart the MPC, then load Rift as an insert effect.

Each zip also has an INSTALL.txt.

## Source

Full MPC Plugin SDK project: `src/` (engine and plugin), `skin/` (skin builder), `skins/` (built skin), `ui.json`, `plugin.json`, plus the original notes in `PLUGIN-NOTES.md`. Build with `python3 tools/build.py "plugins/Rift" --target all` from the SDK.

*Screens above are rendered with the MPC Plugin SDK previewer; XY pads and live meters are drawn by the MPC itself.*

---
ECHOSCAPE · [thumpermusic.us](https://www.thumpermusic.us) · [Bandcamp](https://thumper1.bandcamp.com/) · [Ko-fi](https://ko-fi.com/jamiestarrmusic)
