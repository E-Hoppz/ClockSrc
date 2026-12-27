# ClockSrc

GoldSrc for the Dreamcast, by Elisha Joseph Caez Martinez, FrogHouse Records, Hilo, Hawaii.

ClockSrc is a Dreamcast engine research project built on the Xash3D FWGS
lineage, with FrogHouse WORLD_CLOCK timing work on top: the Dreamcast AICA
sound chip is the master clock, and entity tick, animation, physics, map
triggers, and movement sampling lock to the audio signal instead of separate
CPU timers.

## You need a real copy of Half-Life

This repository contains NO Valve game assets. No maps, models, sprites,
sounds, textures, or game data of any kind.

To run ClockSrc you need a real copy of Half-Life that you own. Copy your
own `valve` folder into `valve/` locally for testing. Never commit, upload,
or release those files. The asset checker in `tools/` fails the build if
Valve asset files are present in the tree.

## What is in here

- `ENGINE/xash3d-fwgs_dc` - Xash3D FWGS engine source, Dreamcast port work
- `ENGINE/hlsdk-portable_dc` - portable Half-Life SDK lane, Dreamcast build
- `ENGINE/WORLD_CLOCK` - FrogHouse WORLD_CLOCK shared static library and tools
- `TIMEPIECE` - TimePiece level editor skeleton and project files
- `tools/check_no_valve_assets.py` - release gate, run before any push
- `valve/README.md` - empty placeholder, your own Half-Life copy goes here

## Status

Research engine. The Half-Life train sequence spawns on the Dreamcast
research build. Movement, mouse and keyboard, second loading point, and
clean hardware boot proof are the next milestones. This is not a finished
game and not a Half-Life release.

## Credits and licenses

Built on Xash3D FWGS with respect and gratitude. Uncle Mike and the
original Xash3D work, Maxim and the Xash3D FWGS team and contributors,
John Carmack and John Romero for engine lineage, Gabe Newell and the Valve
crew for GoldSrc and the games, and the Dreamcast homebrew community,
KallistiOS included.

Original licenses and copyright notices remain intact in source files.
ClockSrc presentation, AICA timing systems, input tuning, TimePiece, and
Dreamcast-specific work by Elisha Caez Martinez, FrogHouse Records.

ClockSrc is an unofficial fan research project. It is not affiliated with
or endorsed by Valve. Half-Life and GoldSrc are trademarks of Valve.
