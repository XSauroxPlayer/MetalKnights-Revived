"""Builds the game folder from the original Full Release (MetalKnights98CD.Zip) and our winmm.dll.

Usage: python tools/build.py [--zip MetalKnights98CD.Zip] [--gold gold/Patch.exe] [--out game]

Unpacks the zip (Setup.exe + Disk1..4.dat) with 7-Zip into scratch/cd, unpacks the KnightSoft installer with
tools/unpack_setup.py into the game folder (the installer is never run), leaves out the uninstaller and its
lists, converts Metal98.hlp to help/*.html with tools/hlp2html.py, adds wrapper/build/Release/winmm.dll and the
default Metal98.ini (an existing Metal98.ini is kept: it holds the player's settings).

With the Gold Release patch (the Patch.exe that the NetMetal server's Upgrade command sends to Gold accounts,
default gold/Patch.exe when it exists) its Metal98.exe (computer players) and Intro.pic replace the Full
Release's; its ReadMe.Txt becomes ReadMe-Gold.txt.
"""
import argparse
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from hlp2html import convert  # noqa: E402
from unpack_setup import unpack  # noqa: E402

SEVEN_ZIP = r'C:\Program Files\7-Zip\7z.exe'
LEAVE_OUT = {'uninstall.exe', 'install.lst', 'reset.reg'}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--zip', default=os.path.join(ROOT, 'MetalKnights98CD.Zip'))
    ap.add_argument('--gold', default=os.path.join(ROOT, 'gold', 'Patch.exe'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'game'))
    a = ap.parse_args()

    cd = os.path.join(ROOT, 'scratch', 'cd')
    shutil.rmtree(cd, ignore_errors=True)
    subprocess.run([SEVEN_ZIP, 'x', '-y', f'-o{cd}', a.zip], check=True, stdout=subprocess.DEVNULL)
    files = os.path.join(ROOT, 'scratch', 'cd_files')
    shutil.rmtree(files, ignore_errors=True)
    unpack(os.path.join(cd, 'Setup.exe'), files)

    os.makedirs(a.out, exist_ok=True)
    for name in os.listdir(files):
        if name.lower() not in LEAVE_OUT:
            shutil.copy2(os.path.join(files, name), os.path.join(a.out, name))
    if os.path.exists(a.gold):
        gold = os.path.join(ROOT, 'scratch', 'gold_files')
        shutil.rmtree(gold, ignore_errors=True)
        unpack(a.gold, gold)
        for name in os.listdir(gold):
            target = 'ReadMe-Gold.txt' if name.lower() == 'readme.txt' else name
            shutil.copy2(os.path.join(gold, name), os.path.join(a.out, target))
        print('Gold Release applied:', a.gold)
    dll = os.path.join(ROOT, 'wrapper', 'build', 'Release', 'winmm.dll')
    if not os.path.exists(dll):
        sys.exit('build the wrapper first (build.bat)')
    shutil.copy2(dll, a.out)
    help_dir = os.path.join(a.out, 'help')
    shutil.rmtree(help_dir, ignore_errors=True)
    convert(os.path.join(a.out, 'Metal98.hlp'), help_dir)
    ini = os.path.join(a.out, 'Metal98.ini')
    if not os.path.exists(ini):
        shutil.copy2(os.path.join(ROOT, 'wrapper', 'Metal98.ini'), ini)
    print('game folder:', a.out)


if __name__ == '__main__':
    main()
