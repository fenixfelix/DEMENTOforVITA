# Haunting Ground — PS Vita (unofficial port, based on OpenHuey)

Experimental (beta) native port of Haunting Ground (PS2) to the PS Vita, built on
[OpenHuey](https://github.com/ArnautDaniel/OpenHuey) (GPL-3). **No game data is included**:
you need your own copy of the game (USA version, SLUS-21075).

## What you need (from your own disc)

Put **one** of these in `ux0:data/hg/`:

- **Option A (easiest):** the full disc image, e.g. `ux0:data/hg/SLUS_210.75.iso`. The port reads
  `DATA.CVM` and `SLUS_210.75` straight from inside it.
- **Option B:** the extracted files `DATA.CVM` **and** `SLUS_210.75`, side by side.

If `DATA.CVM` is present, it is used first; otherwise the first `.iso` in the folder is used.
`SLUS_210.75` is always required (inside the ISO or next to `DATA.CVM`): the public build does
not contain the PS2 executable's data and reads it from that file at startup.

Then install the `.vpk` on the Vita (VitaShell).

The first boot takes longer: shaders are compiled, and with some ISOs the port has to search the
image for `DATA.CVM` (its position is then saved in `ux0:data/hg/<iso name>.cvm`).

## Controls

See the manual page in the app's LiveArea. Besides the buttons, the front touch screen corners
act as: bottom-left L2, bottom-right R2, top-left L3, top-right R3 (tell Hewie to stay).

## Status

Playable from start to finish (tested on firmware 3.65), with known issues:

- Most of the game runs at 30 fps; a few rooms drop lower (e.g. the ice-pillar room, ~24–26 fps,
  due to the smoke particles).
- Minor visual glitches.
- 16:9 output; some full-screen transparent cutscene effects are shown pillarboxed.

`ux0:data/hg/log.txt` is written on every run; please attach it when reporting a problem.

## Building

Requires Linux, VitaSDK, Python 3, vitaGL, SDL3 for Vita and FFmpeg (libavcodec/libavutil) built
for the Vita.

1. Follow OpenHuey's README to put **your own** `SLUS_210.75` in its `baserom/` and generate `asm/`.
2. `sh prepare.sh` — clones OpenHuey at commit `5ca33de`, applies `openhuey_vita.patch`, runs
   `tools/native_gen.py` (with and without `--strip`), converts the output to ARM syntax, applies
   `vita/tools/fix_cartao2.py` (a data word that the generator mistakes for a pointer) and generates
   the ARM thunks.
3. `cd /tmp/oh/vita && sh build_rel.sh` → `out/rel/hg.vpk` (public build, no game data).

`build.sh` builds the development version: it **contains game data** and has the FX diagnostics
panel. For personal use only; never distribute it or the generated folders (`gen`, `gen_rel`,
`/tmp/ohgen*`).

The scripts currently expect this layout: `/tmp/oh/OpenHuey`, `/tmp/oh/vita`, `/tmp/ohgen`,
`/tmp/ohgen_strip`, VitaSDK in `/home/claude/vitasdk` and FFmpeg in `/home/claude/src/ffinst`.
Adjust the paths in `build.sh` / `build_rel.sh` if yours differ.

## Layout

- `vita/src` — video (vitaGL/GXM), sound, input, screen effects, diagnostics
- `vita/platform` — ISO / DATA.CVM reading, copying data from SLUS_210.75, settings
- `vita/gamepatch` — adjusted versions of OpenHuey's `model.c` and `room.c`
- `vita/tools` — build helper scripts
- `openhuey_vita.patch` — changes to OpenHuey's code

## License

GPL-3, same as OpenHuey (see `LICENSE`). Haunting Ground is © Capcom. This project is not
affiliated with Capcom or Sony.
