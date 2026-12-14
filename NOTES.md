# Metal Knights on Windows 11: notes

Goal: the original game runs on Windows 10/11 from a folder, no installer, at high resolution, and never writes to
Windows (registry, VirtualStore, C:\Windows). Route: our own `winmm.dll` next to the unchanged `Metal98.exe`,
which loads it from its folder.

## Material

| Path | Contents |
| --- | --- |
| `MetalKnights98CD.Zip` | the v1.81 "Full Release" (2009-10-07): `Setup.exe` + `Disk1..4.dat`. **The source used by `tools/build.py`.** |
| `MetalKnights98.Zip` | the v1.81 "Standard Release": one `Setup.exe`, same 73 files without the add-ons |
| `MetalknightsSetup.exe` | first volume of an older multi-volume set (title v1.705, `Metal98.exe` 787968 bytes, 2004); its `Disk*.dat` are missing |
| `game/` | test game folder built by `tools/build.py` |
| `decomp/v181/` | `all.c`, `functions.tsv`, `strings.tsv` exported by `tools/ghidra/ExportDecomp.java` |
| `ghidra_project/` | Ghidra project with the v1.81 `Metal98.exe` |
| `wrapper/` | the winmm.dll (CMake, C, 32-bit) and the default `Metal98.ini` |

Installer format ("KnightSoft Setup", `tools/unpack_setup.py`): after the title string `Metal Knights v1.81\0`,
entries `u32 packed, u32 size, u16 name length, name, zlib stream`. In a multi-volume set the last entry of a volume
is named after the next volume (`Disk1.dat`) and holds the first part of the stream; the next volume starts with
the real header and the rest. The Full Release = the Standard Release files (all identical, `Metal98.exe` too) +
5 graphic sets (Cartoon, Hostile, Deruvian, Old Fashion, Wargame), about 290 maps, 5 more WAVs.

## The program

- `Metal98.exe` v1.81: 806912 bytes, PE timestamp `0x4aca3f43`, MSVC + MFC 4.2 static, MDI frame, GDI only (no
  DirectX), 8-bit palette code that works in 32-bit modes. Imports WINMM (midiStream for the `.mds` music,
  PlaySoundA), WSOCK32 (NetMetal), ADVAPI32 Reg*, comdlg32, WinHelpA.
- `KnightSpy.exe`: tray notifier for NetMetal turns (timestamp `0x43d64362`), imports WINMM too, so our DLL also
  loads in it. The installer put it in HKCU\...\Run; we do not.
- `InitInstance` = `FUN_00415550`: WSAStartup, `FUN_0043c4d0(GetCurrentDirectory)` writes the uninstall entry
  (HKLM, virtualized to HKCU\Software\Classes\VirtualStore without our DLL), `SetRegistryKey("KnightSoft")`, splash
  dialog 158 (1 Continue, 1098 Start Local Game, 1099 Connect to Internet).
- The game folder is the current directory at start; files are opened by bare name.
- NetMetal servers `metalknights.com:22220`, `knightsoft.ca:22220`: still answer (2026-12-04).

## Registry use (all emulated, `wrapper/src/registry.c`)

- MFC profile under `HKCU\Software\KnightSoft\Metal Knights`: `Settings` (Window, Font, Toolbar, GraphicSet,
  bMusic...), `NetMetal` (Server, Alias, Password, Reg...), `Management Lab`, `Tip`, `KnightSpy`.
- `HKLM\SOFTWARE\Classes\KmFmCK` (name stored +5-obfuscated at 0x498170): `dw1` = date, `dw2` = random, written
  at the first NetMetal login (`FUN_00415b00`), a machine stamp sent to the server.
- Uninstall entry under HKLM at every start: dropped.
- Read-only from Windows: `HKCU\Control Panel\Desktop\WheelScrollLines` (MFC), HKCR CLSIDs (MFC OLE).

## Registration levels

`NetMetal\Reg` (DWORD), set from the server's answer to the NetMetal login (`FUN_00416xxx`, around all.c line
14700): `REG` -> 2 "Registered Player", `GOLD`/`VIP`/`BETA` -> 3 "Gold Registration", `LITE`/`STUDENT` -> 1,
otherwise 0 "UNREGISTERED Player". Read in `FUN_004034e0` (create an alliance), `FUN_0042c500` (3 controls
disabled when 0), `FUN_004330a0` (a control enabled when > 1). The default `Metal98.ini` sets 3; the server's
answer replaces it at every NetMetal login.

**This build has no computer players**: the "Add a Player" combo (dialog 140, control 1295) lists only `Human`
(DLGINIT resource), no code adds "Computer", dialog 225 "Computer Playing - Please Wait" is never constructed and
`Computer.pic` is never referenced. The Gold Release was a different exe.

### Search for a Gold Release (2026-12-04)

Official history: computer opponents since v1.1 ("Special Release to Gold Members"), v1.2/1.3 Beta, v1.5 "New
product: Gold Release Introduced!", v1.51 "easier AI difficulty level (Gold Release)". Installer titles name the
edition ("v1.5 Internet", "v1.59 Internet"). Every public build checked with `tools/check_build.py` has only
"Human" in the player combo:

| Source | Installer title | Metal*.exe timestamp |
| --- | --- | --- |
| PC World Interactive Nov 1997 (archive.org `pcwnov97`) | v0.98 Beta | 0x33d385ff (Metal95.exe) |
| Metal Knights 95 (archive.org `swizzle_demu_MK`) | (zip) | 0x33f36447 (METAL95.EXE) |
| CD-ROM Spil 1998-07 (archive.org) | v1.5 Internet | 0x35396c5a |
| K-CD 1999 Ekstra 101 Spil (archive.org) | v1.59 Internet | 0x36eea762 |
| archive.org `metalknights_98` | v1.61 | 0x38f730dd |
| Wayback metalknights.com/Files/MetalKnights98CD.Zip 2001 (= our `MetalknightsSetup.exe` + Disk1..3) | v1.64 CDROM | 0x3b6ecb30 |
| Wayback metalknights.com/Files/Patch.exe 2003 | v1.705 | 0x3e60f048 |
| metalknights.com today (Standard and Full) | v1.81 | 0x4aca3f43 |

No Gold file was ever on metalknights.com (Wayback CDX of the whole domain: only gold.html and two gif). SoftLookup
lists a "Metal Knights Gold Release" (4.7 MB) with 0 mirrors. The Gold build went to buyers only. The route that works:
the in-game upgrade (`GETPATCH`, `FUN_00418440`) downloads what the server offers the account, and for a Gold
account that is the Gold Release `Patch.exe` (see below).

## Fixes (`wrapper/src`)

| Problem | Fix |
| --- | --- |
| Settings in the Windows registry (+ HKLM writes in VirtualStore) | `registry.c`: every Reg* import of the exe goes to `Metal98.ini` (one section per key; sz/dword/hex values); keys outside the game's are read from Windows read-only; uninstall entry dropped |
| WinHelp missing | `tools/hlp2html.py` (from the Rats port, extended to WinHelp 4: LZ77 topic blocks, Hall phrase compression, tables) converts `Metal98.hlp` to `help/*.html` at build time; `help.c` opens `help\index.html` or `help\context_<id>.html` |
| Open/Save dialogs write their history to HKCU\...\Explorer\ComDlg32 and add files to AppData\Recent | `dialogs.c`: HKCU overridden by an app hive `Dialogs\Dialogs.dat` in the game folder while the dialog is open, OFN_DONTADDTORECENT |
| In-game upgrade downloads Patch.exe to %APPDATA% and runs its installer | `patch.c`: AppData -> `downloads\` in the game folder, Patch.exe never run (unpack it with `tools/unpack_setup.py`) |
| Started from another folder: files not found | `SetCurrentDirectory(game folder)` in DllMain |

Resolution: the MDI frame opens maximized and the map view uses the whole client (checked at 3440 x 1440: map,
World Map and Status panels fine). Zoom is the game's own (View menu).

## Tools

- Build: `build.bat` (VS 2022 cmake, Win32) -> `wrapper/build/Release/winmm.dll`.
- `python tools/build.py [--out game]`: game folder from `MetalKnights98CD.Zip` (keeps an existing Metal98.ini).
- `powershell -File tools/run_test.ps1 -Seconds 12 -Shots "5 9" -Actions "3:dlg 1098;5:topdlg 1155;7:text 1033 Red;8:combo 1295 0;9:menu 57667;10:close;11:dlg 6"`:
  `MK_LOG_LEVEL=2`, `MK_TEST_NO_BROWSER=1` (help pages only logged), PrintWindow captures in `logs/`.
- `powershell -File tools/mk_ctl.ps1 start|list|shot|click <id>|text <id> <t>|combo <id> <i>|cmd <id>|stop`: drives
  a running game one step at a time (wizard pages included), by window messages only.
- `python tools/dump_dialogs.py <exe> [text]`, `python tools/dump_strings.py <exe>`: resources.
- Ghidra headless (JAVA_HOME = a JDK 21):
  `analyzeHeadless.bat ghidra_project Metal -import decomp\v181\Metal98.exe -scriptPath tools\ghidra -postScript ExportDecomp.java decomp\v181`.
- `powershell -File tools/reg_changed.ps1 <ISO local time>`: HKCU keys written since then (read-only walk of
  LastWriteTime); run it after a test to prove the user registry was left alone (Windows' own keys always show up).
- `MK_DESKTOP=<name>`: `tools/mk_ctl.ps1` starts and drives the game on a hidden desktop (no window on the user's
  screen, no focus theft). `post <child id> <cmd>`: WM_COMMAND to a child, e.g. `post 65280 32773` End Turn.
- Gold Release (`gold/Patch.exe`, from the Upgrade command for Gold accounts): Metal98.exe timestamp 0x4acb6966,
  same imports and system call sites as v1.81; Add a Player combo 1295: Human, Expansionist, Aggressive, Very
  Expansionist, Very Aggressive.
- Local commands: 1098 local game; New Game dialog 139: 1155 Add Player, 1 Start; Add a Player 140: 1033 name;
  battlefield list: 1 Select; quit asks a Yes/No box (6 = Yes). Help: 57667 (0xE143) Help Topics, 57670 context.
