/* Entry point of our winmm.dll: passes winmm to the system DLL and hooks the game's imports so that the game
   keeps everything in its own folder and never writes to Windows (registry, VirtualStore). */
#include "common.h"
#include <string.h>

char g_dir[MAX_PATH];

/* The builds we know, by PE timestamp: the v1.81 release (2009-10-07) of both programs and the v1.81 Gold Release
   (with computer players), which the server's Upgrade command sends to Gold accounts. */
#define METAL98_V181_TIMESTAMP 0x4aca3f43
#define METAL98_V181_GOLD_TIMESTAMP 0x4acb6966
#define KNIGHTSPY_TIMESTAMP 0x43d64362

void hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig)
{
    BYTE *base = (BYTE *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, dll)) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (lstrcmpA((char *)ibn->Name, fn)) continue;
            DWORD old;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (orig) *orig = (void *)addrs->u1.Function;
            addrs->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            return;
        }
    }
    log_debug("hook_iat: %s!%s not imported", dll, fn);
}

BOOL patch_bytes(DWORD addr, const BYTE *orig, const BYTE *repl, int n)
{
    BYTE *p = (BYTE *)(ULONG_PTR)addr;
    if (memcmp(p, orig, n)) {
        log_line("patch 0x%08lx: unexpected bytes, not patched", addr);
        return FALSE;
    }
    DWORD old;
    VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(p, repl, n);
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return TRUE;
}

void game_path(char *out, const char *name)
{
    lstrcpynA(out, g_dir, MAX_PATH);
    lstrcpynA(out + lstrlenA(out), name, MAX_PATH - lstrlenA(out));
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)inst;
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;

    char sys[MAX_PATH];
    GetSystemDirectoryA(sys, MAX_PATH);   /* SysWOW64 for us: the file system redirector maps it */
    lstrcatA(sys, "\\winmm.dll");
    HMODULE real = LoadLibraryA(sys);
    if (!real) return FALSE;
    winmm_forward_init(real);

    GetModuleFileNameA(NULL, g_dir, MAX_PATH);
    char *slash = strrchr(g_dir, '\\');
    if (slash) slash[1] = 0;
    log_open();

    HMODULE exe = GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    DWORD stamp = nt->FileHeader.TimeDateStamp;
    log_line("Metal Knights Revived: %s, exe timestamp 0x%08lx", g_dir, stamp);
    /* Metal98.exe takes the current directory as its game folder (InitInstance) and opens its files by bare
       name: make it the exe's folder, whatever shortcut or command line started the game. */
    SetCurrentDirectoryA(g_dir);
    /* Whatever the build, the registry never reaches Windows. */
    registry_install_hooks(exe);
    help_install_hooks(exe);
    patch_install_hooks(exe);
    dialogs_install_hooks(exe);
    if (stamp != METAL98_V181_TIMESTAMP && stamp != METAL98_V181_GOLD_TIMESTAMP && stamp != KNIGHTSPY_TIMESTAMP)
        log_line("unknown exe: registry in Metal98.ini and HTML help only");
    return TRUE;
}
