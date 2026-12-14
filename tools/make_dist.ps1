# Builds the playable release: the Full Release files with the Gold Release applied, plus our winmm.dll, the
# default settings, the help pages and the readme.
# Usage: powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-Zip MetalKnights98CD.Zip] [-Gold gold\Patch.exe]
# Writes "dist\Metal Knights\" and dist\MetalKnights-Revived.zip. Needs 7-Zip, Python 3 and Visual Studio 2022 (C++).
param([string]$Zip = "", [string]$Gold = "")
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "Metal Knights"
$out = Join-Path $dist "MetalKnights-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }
if (-not $Zip) { $Zip = Join-Path $root "MetalKnights98CD.Zip" }
if (-not $Gold) { $Gold = Join-Path $root "gold\Patch.exe" }
foreach ($f in $Zip, $Gold) { if (-not (Test-Path $f)) { throw "missing: $f" } }

& cmd /c (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
python -I (Join-Path $root "tools\build.py") --zip $Zip --gold $Gold --out $game
if ($LASTEXITCODE) { throw "building the game folder failed" }
Copy-Item (Join-Path $root "docs\README-Revived.txt") $game

# The release must be complete and must be the Gold build (computer players).
$required = "Metal98.exe", "KnightSpy.exe", "winmm.dll", "Metal98.ini", "ReadMe-Gold.txt", "README-Revived.txt",
    "help\index.html", "Standard.Set", "Intro.pic", "Bastille.mds", "Explosion.Wav"
foreach ($f in $required) { if (-not (Test-Path (Join-Path $game $f))) { throw "missing in the release: $f" } }
$exe = [IO.File]::ReadAllBytes((Join-Path $game "Metal98.exe"))
$stamp = [BitConverter]::ToUInt32($exe, [BitConverter]::ToInt32($exe, 0x3C) + 8)
if ($stamp -ne 0x4acb6966) { throw ("Metal98.exe is not the Gold build (timestamp 0x{0:x8})" -f $stamp) }
foreach ($f in "Dialogs", "downloads", "mk_log.txt") {
    if (Test-Path (Join-Path $game $f)) { throw "personal or test file in the release: $f" }
}

& $sevenZip a -tzip -mx=9 $out $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
$hash = (Get-FileHash $out -Algorithm SHA256).Hash
Write-Output "$out ($([math]::Round((Get-Item $out).Length / 1KB)) KB), SHA-256 $hash"
