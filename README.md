# Metal Knights Revived

*[Italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

**Metal Knights Gold** v1.81 (KnightSoft, 1996-2009), the turn-based strategy game of cities, bases and armies,
on Windows 10 and 11: no installer, computer opponents, any resolution, the original help back, and nothing
written to the Windows registry.

![Metal Knights on Windows 11](docs/screenshot.png)

## Play

1. Download `MetalKnights-Revived.zip` from the [releases](../../releases) and unzip it anywhere.
2. Run `Metal98.exe`.

Choose **Start Local Game**, then **Add Player**: next to human players (hot seat) you can add computer
opponents, Expansionist, Aggressive, Very Expansionist or Very Aggressive. Pick one of the almost 290
battlefields and conquer it. **Internet > Connect** plays online on the NetMetal servers, which still run (a
NetMetal account is needed).

![Computer opponents](docs/new-game.png)

## What it fixes

The unchanged `Metal98.exe` loads our `winmm.dll` from its folder, which:

- keeps every setting in `Metal98.ini` next to the game: the game wrote them to the Windows registry, plus an
  uninstall entry under HKLM at every start and a machine stamp at the first NetMetal login (Windows 10/11 moved
  those to VirtualStore);
- opens the original help, converted from WinHelp (which Windows 10 and 11 no longer have) to HTML pages;
- runs the Open/Save windows with their history kept in the game folder (`Dialogs\`) instead of the user's
  registry, and keeps saved games out of Windows' Recent list;
- saves what Game > Upgrade Software downloads to `downloads\` in the game folder instead of AppData, and never
  runs it as an installer;
- does the same for `KnightSpy.exe`, the NetMetal turn notifier, which is not added to Windows startup;
- finds the game's files when it is started from another folder.

The game itself already draws at any resolution: the window can be maximized on a big screen and the map fills
it (View > Zoom changes the map size). The release ships the Gold build (computer players) on top of the Full
Release (graphic sets Cartoon, Hostile, Deruvian, Old Fashion, Wargame and about 290 maps).

## Settings

`Metal98.ini` holds what the game kept in the registry, one section per key: options, window placement, graphic
set, NetMetal account. Delete it to start again with the default settings. `mk_log.txt` in the game folder says
what happened if something goes wrong; `MK_LOG_LEVEL=2` logs every registry access.

## Building

Needs Visual Studio 2022 (C++), Python 3, 7-Zip, the Full Release `MetalKnights98CD.Zip` (from the official site)
and the Gold Release patch `gold\Patch.exe` (what Game > Upgrade Software downloads for a Gold account). The
KnightSoft installers are never run: `tools/unpack_setup.py` unpacks them.

```
build.bat                                   :: wrapper\build\Release\winmm.dll
python tools\build.py --out game            :: game folder from the Full Release (+ Gold when present)
powershell -File tools\make_dist.ps1        :: dist\MetalKnights-Revived.zip
```

`tools/hlp2html.py` converts WinHelp 3/4 files to HTML; `tools/gen_winmm_proxy.py` generates the stubs that pass
the other winmm functions to the system DLL; `tools/check_build.py` tells which edition an installer holds.
`NOTES.md` has the analysis (Ghidra) and the details.

## Testing

`tools/mk_ctl.ps1` starts the game and drives it one step at a time by window messages (the real mouse and
keyboard are not touched), captures its windows with PrintWindow and can run it on a hidden desktop
(`MK_DESKTOP=<name>`); `tools/reg_changed.ps1 <time>` lists the user registry keys written since then:

```
powershell -File tools\mk_ctl.ps1 start
powershell -File tools\mk_ctl.ps1 click 1098
powershell -File tools\mk_ctl.ps1 shot newgame
```

## License

The code in this repository is under the MIT license (see `LICENSE`).
Metal Knights and its data belong to their rights holders.

## Support

This project is free. If it is useful to you, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).
