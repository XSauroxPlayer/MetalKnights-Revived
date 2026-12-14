/* The in-game upgrade (GETPATCH, after the NetMetal HELLO or from the Upgrade command) downloads Patch.exe to
   %APPDATA%\Metal Knights\ and runs it: an installer that writes to Windows. We keep the download in the game
   folder (downloads\Metal Knights\Patch.exe) and never run it; tools/unpack_setup.py unpacks it instead. */
#include "common.h"
#include <shlobj.h>
#include <shellapi.h>

static HRESULT (WINAPI *real_SHGetSpecialFolderLocation)(HWND, int, LPITEMIDLIST *);
static BOOL (WINAPI *real_SHGetPathFromIDListA)(LPCITEMIDLIST, LPSTR);
static HINSTANCE (WINAPI *real_ShellExecuteA)(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT);

/* Stands for "the AppData folder": the game only passes it back to SHGetPathFromIDListA and never frees it. */
static ITEMIDLIST appdata_marker;

static HRESULT WINAPI my_SHGetSpecialFolderLocation(HWND hwnd, int csidl, LPITEMIDLIST *pidl)
{
    if (csidl == CSIDL_APPDATA) {
        *pidl = &appdata_marker;
        return S_OK;
    }
    return real_SHGetSpecialFolderLocation(hwnd, csidl, pidl);
}

static BOOL WINAPI my_SHGetPathFromIDListA(LPCITEMIDLIST pidl, LPSTR path)
{
    if (pidl != &appdata_marker) return real_SHGetPathFromIDListA(pidl, path);
    game_path(path, "downloads");
    log_line("AppData -> %s", path);
    return TRUE;
}

static BOOL ends_with_patch_exe(LPCSTR file)
{
    int n = file ? lstrlenA(file) : 0;
    return n >= 10 && !lstrcmpiA(file + n - 10, "\\Patch.exe");
}

static HINSTANCE WINAPI my_ShellExecuteA(HWND hwnd, LPCSTR op, LPCSTR file, LPCSTR params, LPCSTR dir, INT show)
{
    if (!ends_with_patch_exe(file)) return real_ShellExecuteA(hwnd, op, file, params, dir, show);
    log_line("patch downloaded, not run: %s", file);
    char msg[MAX_PATH + 160];
    wsprintfA(msg, "The update was saved to\n%s\n\nIt was not installed: Metal Knights Revived unpacks it into the "
                   "game folder instead of running its installer.", file);
    MessageBoxA(hwnd, msg, "Metal Knights", MB_ICONINFORMATION);
    return (HINSTANCE)42;   /* > 32: success, the game quits as after a real start of the installer */
}

void patch_install_hooks(HMODULE exe)
{
    hook_iat(exe, "shell32.dll", "SHGetSpecialFolderLocation", my_SHGetSpecialFolderLocation,
             (void **)&real_SHGetSpecialFolderLocation);
    hook_iat(exe, "shell32.dll", "SHGetPathFromIDListA", my_SHGetPathFromIDListA, (void **)&real_SHGetPathFromIDListA);
    hook_iat(exe, "shell32.dll", "ShellExecuteA", my_ShellExecuteA, (void **)&real_ShellExecuteA);
}
