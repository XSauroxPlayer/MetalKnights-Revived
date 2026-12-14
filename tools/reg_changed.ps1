# Lists HKCU keys written since a time (key LastWriteTime), read-only: proof that a test run left the user registry alone.
# Usage: powershell -File tools/reg_changed.ps1 <ISO local time, e.g. 2026-12-13T19:53:50> [subkey]
param([Parameter(Mandatory)][string]$Since, [string]$Root = "")
Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class R {
    [DllImport("advapi32.dll", CharSet = CharSet.Unicode)] static extern int RegOpenKeyEx(IntPtr k, string sub, int opt, int sam, out IntPtr res);
    [DllImport("advapi32.dll")] static extern int RegCloseKey(IntPtr k);
    [DllImport("advapi32.dll", CharSet = CharSet.Unicode)] static extern int RegEnumKeyEx(IntPtr k, int i, StringBuilder name, ref int len, IntPtr r, IntPtr c, IntPtr cl, out long ft);
    [DllImport("advapi32.dll", CharSet = CharSet.Unicode)] static extern int RegQueryInfoKey(IntPtr k, IntPtr c, IntPtr cl, IntPtr r, IntPtr sk, IntPtr msk, IntPtr mc, IntPtr v, IntPtr mvn, IntPtr mvl, IntPtr sd, out long ft);
    public static List<string> Changed(string root, DateTime since) {
        var o = new List<string>(); long t = since.ToFileTimeUtc();
        IntPtr k; if (RegOpenKeyEx((IntPtr)unchecked((int)0x80000001), root, 0, 0x20019, out k) != 0) return o;
        Walk(k, root, t, o); RegCloseKey(k); return o;
    }
    static void Walk(IntPtr k, string path, long t, List<string> o) {
        long ft; if (RegQueryInfoKey(k, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, out ft) == 0 && ft >= t)
            o.Add(DateTime.FromFileTimeUtc(ft).ToLocalTime().ToString("HH:mm:ss") + "  HKCU\\" + path);
        for (int i = 0; ; i++) {
            var sb = new StringBuilder(512); int len = 512; long cft;
            if (RegEnumKeyEx(k, i, sb, ref len, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, out cft) != 0) break;
            string name = sb.ToString(), sub = path.Length > 0 ? path + "\\" + name : name;
            IntPtr c; if (RegOpenKeyEx(k, name, 0, 0x20019, out c) != 0) continue;
            Walk(c, sub, t, o); RegCloseKey(c);
        }
    }
}
"@
[R]::Changed($Root, [DateTime]::Parse($Since)) | Sort-Object
