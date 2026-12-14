/* Metal Knights Revived: our winmm.dll, loaded by the unchanged Metal98.exe (and KnightSpy.exe) from the game
   folder. */
#pragma once
#include <windows.h>

/* log.c: mk_log.txt next to the game. MK_LOG_LEVEL=0 off, 1 (default) important, 2 debug. */
extern int g_log_level;
void log_open(void);
void log_line(const char *fmt, ...);
#define log_debug(...) do { if (g_log_level >= 2) log_line(__VA_ARGS__); } while (0)

/* main.c */
extern char g_dir[MAX_PATH];            /* game folder, with a trailing backslash */
void hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig);
void game_path(char *out, const char *name);  /* name relative to the game folder -> full path */
BOOL patch_bytes(DWORD addr, const BYTE *orig, const BYTE *repl, int n);   /* same-length code patch */

/* winmm_fwd.c (generated) */
void winmm_forward_init(HMODULE sys);

/* registry.c: the game's registry lives in Metal98.ini in the game folder, Windows' registry is never written */
void registry_install_hooks(HMODULE exe);

/* help.c: WinHelp calls open the HTML pages made from Metal98.hlp (help\*.html) */
void help_install_hooks(HMODULE exe);

/* patch.c: the in-game upgrade downloads Patch.exe to the game folder (downloads\) and never runs it */
void patch_install_hooks(HMODULE exe);

/* dialogs.c: the Open/Save dialogs keep their history in a hive in the game folder, not in the user's registry */
void dialogs_install_hooks(HMODULE exe);
