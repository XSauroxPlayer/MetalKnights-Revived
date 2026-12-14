# Drives a running Metal98.exe one command at a time (for multi-step dialogs such as the NetMetal wizard).
# Usage: powershell -File tools/mk_ctl.ps1 <command> [args]
#   start                  start game\Metal98.exe (MK_LOG_LEVEL=2) and wait for its splash
#   list                   visible windows of the game, with their child controls (id, class, text)
#   shot [tag]             PrintWindow capture of every visible window into logs\ctl_<tag>_*.png
#   click <id>             BM_CLICK on the control <id> in any visible window of the game (searches child pages too)
#   text <id> <text>       WM_SETTEXT on the control <id> (first match, topmost window first)
#   combo <id> <index>     CB_SETCURSEL + CBN_SELCHANGE on the combo <id>
#   cmd <id>               WM_COMMAND <id> posted to the topmost window of the game (12324 Next, 12325 Finish)
#   menu <id>              WM_COMMAND <id> posted to the main window
#   post <ctrl id> <id>    WM_COMMAND <id> posted to a child window, e.g. 65280 = the game's MDI child (End Turn 32773)
#   stop                   WM_CLOSE to the main window, then kill after 5 s
# Messages go to the game's windows only: the real mouse and keyboard are never used.
# With MK_DESKTOP=<name> the game starts on that hidden desktop (created by start) and every command works there:
# its windows never show up on the user's screen nor take the focus.
param([Parameter(Position = 0)][string]$Command, [Parameter(Position = 1, ValueFromRemainingArguments)][string[]]$Rest)

$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root "game"
$out = Join-Path $root "logs"
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class C {
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
    [DllImport("user32.dll", EntryPoint = "SendMessageA", CharSet = CharSet.Ansi)] public static extern IntPtr SendS(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll", EntryPoint = "SendMessageA", CharSet = CharSet.Ansi)] public static extern IntPtr SendSB(IntPtr h, uint m, IntPtr w, StringBuilder l);
    public delegate bool CB(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(CB cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumDesktopWindows(IntPtr d, CB cb, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr CreateDesktop(string name, IntPtr dev, IntPtr mode, uint flags, uint access, IntPtr sa);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr OpenDesktop(string name, uint flags, bool inherit, uint access);
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] public struct SI {
        public int cb; public string res, desk, title; public int x, y, w, h, cx, cy, fill, flags; public short show, res2; public IntPtr res3, i, o, e;
    }
    [StructLayout(LayoutKind.Sequential)] public struct PI { public IntPtr proc, thread; public uint pid, tid; }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern bool CreateProcess(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string dir, ref SI si, out PI pi);
    public static IntPtr Desk = IntPtr.Zero;
    /* Starts exe on the desktop (created if missing; the game's threads keep it alive), returns its pid. */
    public static uint StartOn(string desk, string exe, string dir) {
        if (OpenDesktop(desk, 0, false, 0x10000000) == IntPtr.Zero && CreateDesktop(desk, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero) == IntPtr.Zero)
            throw new Exception("CreateDesktop failed: " + Marshal.GetLastWin32Error());
        var si = new SI(); si.cb = Marshal.SizeOf(si); si.desk = "WinSta0\\" + desk;
        PI pi;
        if (!CreateProcess(exe, "\"" + exe + "\"", IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, dir, ref si, out pi))
            throw new Exception("CreateProcess failed: " + Marshal.GetLastWin32Error());
        return pi.pid;
    }
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, CB cb, IntPtr l);
    public static List<IntPtr> Top(uint pid) {
        var o = new List<IntPtr>();
        /* On a new desktop Windows gives the process its own input-indicator windows (classes "UAC_..."): skip them */
        CB f = (h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h) && !Cls(h).StartsWith("UAC")) o.Add(h); return true; };
        if (Desk != IntPtr.Zero) EnumDesktopWindows(Desk, f, IntPtr.Zero); else EnumWindows(f, IntPtr.Zero);
        return o;
    }
    public static List<IntPtr> Kids(IntPtr w) {
        var o = new List<IntPtr>();
        EnumChildWindows(w, (h, l) => { o.Add(h); return true; }, IntPtr.Zero);
        return o;
    }
    public static string Text(IntPtr h) { var s = new StringBuilder(512); SendSB(h, 0x0D, (IntPtr)512, s); return s.ToString(); }
    public static string Cls(IntPtr h) { var s = new StringBuilder(64); GetClassName(h, s, 64); return s.ToString(); }
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
[C]::SetProcessDpiAwarenessContext([IntPtr]-4) | Out-Null
if ($env:MK_DESKTOP -and $Command -ne "start") {
    [C]::Desk = [C]::OpenDesktop($env:MK_DESKTOP, 0, $false, 0x10000000)
    if ([C]::Desk -eq [IntPtr]::Zero) { throw "desktop $env:MK_DESKTOP not found" }
}

function Get-Game { Get-Process Metal98 -ErrorAction SilentlyContinue | Select-Object -First 1 }
# The MFC frame window (Process.MainWindowHandle only sees the current desktop)
function Get-MainWindow { foreach ($w in [C]::Top([uint32](Get-Game).Id)) { if ([C]::Cls($w).StartsWith("Afx:")) { return $w } }; throw "main window not found" }
function Find-Control([int]$id) {
    foreach ($w in [C]::Top([uint32](Get-Game).Id)) {
        foreach ($k in [C]::Kids($w)) { if ([C]::GetDlgCtrlID($k) -eq $id -and [C]::IsWindowVisible($k)) { return $k } }
    }
    throw "control $id not found"
}

switch ($Command) {
    "start" {
        if (Get-Game) { throw "Metal98 is already running" }
        $env:MK_LOG_LEVEL = 2; $env:MK_TEST_NO_BROWSER = 1
        if ($env:MK_DESKTOP) {
            $id = [C]::StartOn($env:MK_DESKTOP, (Join-Path $game "Metal98.exe"), $game)
            [C]::Desk = [C]::OpenDesktop($env:MK_DESKTOP, 0, $false, 0x10000000)
        } else {
            $id = (Start-Process -FilePath (Join-Path $game "Metal98.exe") -WorkingDirectory $game -PassThru).Id
        }
        for ($i = 0; $i -lt 60 -and -not ([C]::Top([uint32]$id).Count); $i++) { Start-Sleep -Milliseconds 500 }
        "started pid $id, $([C]::Top([uint32]$id).Count) window(s)$(if ($env:MK_DESKTOP) { " on desktop $env:MK_DESKTOP" })"
    }
    "list" {
        foreach ($w in [C]::Top([uint32](Get-Game).Id)) {
            "window 0x{0:X} [{1}] '{2}'" -f $w.ToInt64(), [C]::Cls($w), [C]::Text($w)
            foreach ($k in [C]::Kids($w)) {
                if (-not [C]::IsWindowVisible($k)) { continue }
                $t = [C]::Text($k); if ($t.Length -gt 70) { $t = $t.Substring(0, 70) + "..." }
                "   {0,6} {1,-18} '{2}'" -f [C]::GetDlgCtrlID($k), [C]::Cls($k), ($t -replace "`r?`n", " ")
            }
        }
    }
    "shot" {
        $tag = if ($Rest) { $Rest[0] } else { "x" }
        foreach ($w in [C]::Top([uint32](Get-Game).Id)) {
            $r = New-Object C+RECT; [C]::GetWindowRect($w, [ref]$r) | Out-Null
            $bw = [Math]::Max(1, $r.R - $r.L); $bh = [Math]::Max(1, $r.B - $r.T)
            $bmp = New-Object System.Drawing.Bitmap $bw, $bh
            $g = [System.Drawing.Graphics]::FromImage($bmp)
            $dc = $g.GetHdc(); [C]::PrintWindow($w, $dc, 2) | Out-Null; $g.ReleaseHdc($dc)
            $name = ([C]::Text($w) -replace '[^A-Za-z0-9]', '')
            $file = Join-Path $out ("ctl_{0}_{1}.png" -f $tag, $name)
            $bmp.Save($file); $g.Dispose(); $bmp.Dispose()
            "screenshot $file (${bw}x$bh)"
        }
    }
    "click" { [C]::SendMessage((Find-Control $Rest[0]), 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null; "clicked $($Rest[0])" }
    "text" {
        $c = Find-Control $Rest[0]
        [C]::SendS($c, 0x0C, [IntPtr]::Zero, ($Rest[1..($Rest.Count - 1)] -join " ")) | Out-Null
        # EN_CHANGE, so that the dialog (wizard pages enable Next on it) sees the new text
        [C]::SendMessage([C]::GetParent($c), 0x111, [IntPtr]((0x300 -shl 16) -bor [int]$Rest[0]), $c) | Out-Null
        "text $($Rest[0]) set"
    }
    "combo" {
        $c = Find-Control $Rest[0]
        [C]::SendMessage($c, 0x14E, [IntPtr][int]$Rest[1], [IntPtr]::Zero) | Out-Null
        [C]::SendMessage([C]::GetParent($c), 0x111, [IntPtr]((1 -shl 16) -bor [int]$Rest[0]), $c) | Out-Null
        $n = [int][C]::SendMessage($c, 0x146, [IntPtr]::Zero, [IntPtr]::Zero)
        $items = for ($i = 0; $i -lt $n; $i++) { $sb = New-Object System.Text.StringBuilder 256; [C]::SendSB($c, 0x148, [IntPtr]$i, $sb) | Out-Null; $sb.ToString() }
        "combo $($Rest[0]) = $($Rest[1]) of [$($items -join ' | ')]"
    }
    "cmd" { $w = [C]::Top([uint32](Get-Game).Id)[0]; [C]::PostMessage($w, 0x111, [IntPtr][int]$Rest[0], [IntPtr]::Zero) | Out-Null; "command $($Rest[0]) to '$([C]::Text($w))'" }
    "post" { [C]::PostMessage((Find-Control $Rest[0]), 0x111, [IntPtr][int]$Rest[1], [IntPtr]::Zero) | Out-Null; "posted $($Rest[1]) to $($Rest[0])" }
    "menu" { [C]::PostMessage((Get-MainWindow), 0x111, [IntPtr][int]$Rest[0], [IntPtr]::Zero) | Out-Null; "menu $($Rest[0])" }
    "stop" {
        $p = Get-Game; if (-not $p) { "not running"; break }
        [C]::PostMessage((Get-MainWindow), 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
        if (-not $p.WaitForExit(5000)) { Stop-Process -Id $p.Id -Force; "killed" } else { "exited with code $($p.ExitCode)" }
    }
    default { "unknown command '$Command'" }
}
