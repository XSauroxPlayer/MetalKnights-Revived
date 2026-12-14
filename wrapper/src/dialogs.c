/* Windows' Open and Save dialogs (save/load game, map editor) keep their own history in the user's registry
   (HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\ComDlg32: last folders and files, window size) and add
   the chosen file to the Recent folder in AppData. While one of them is open, HKCU is mapped to a private hive in
   the game folder (Dialogs\Dialogs.dat, made by RegLoadAppKey) and the file is kept out of Recent: the dialogs
   still remember their folder and size, but only for this game. */
#include "common.h"
#include <commdlg.h>

static BOOL (WINAPI *real_GetOpenFileNameA)(LPOPENFILENAMEA);
static BOOL (WINAPI *real_GetSaveFileNameA)(LPOPENFILENAMEA);
static HKEY g_hive;

static BOOL redirect_hkcu(void)
{
    if (!g_hive) {
        char path[MAX_PATH];
        game_path(path, "Dialogs");
        CreateDirectoryA(path, NULL);
        game_path(path, "Dialogs\\Dialogs.dat");
        LSTATUS rc = RegLoadAppKeyA(path, &g_hive, KEY_ALL_ACCESS, 0, 0);
        if (rc != ERROR_SUCCESS) {
            log_line("RegLoadAppKey %s failed (%ld)", path, rc);
            g_hive = NULL;
            return FALSE;
        }
    }
    LSTATUS rc = RegOverridePredefKey(HKEY_CURRENT_USER, g_hive);
    if (rc != ERROR_SUCCESS) log_line("RegOverridePredefKey failed (%ld)", rc);
    return rc == ERROR_SUCCESS;
}

/* The dialog is shown only when HKCU is ours: without it, it would write to Windows' registry. */
static BOOL run_dialog(BOOL (WINAPI *real)(LPOPENFILENAMEA), LPOPENFILENAMEA ofn, const char *what)
{
    if (!redirect_hkcu()) {
        MessageBoxA(ofn->hwndOwner, "This dialog is not available: Metal Knights Revived could not keep its settings "
                    "out of the Windows registry.", "Metal Knights", MB_ICONWARNING);
        return FALSE;
    }
    ofn->Flags |= OFN_DONTADDTORECENT;
    BOOL ok = real(ofn);
    RegOverridePredefKey(HKEY_CURRENT_USER, NULL);
    log_debug("%s dialog -> %d %s", what, ok, ok ? ofn->lpstrFile : "");
    return ok;
}

static BOOL WINAPI my_GetOpenFileNameA(LPOPENFILENAMEA ofn) { return run_dialog(real_GetOpenFileNameA, ofn, "Open"); }
static BOOL WINAPI my_GetSaveFileNameA(LPOPENFILENAMEA ofn) { return run_dialog(real_GetSaveFileNameA, ofn, "Save"); }

void dialogs_install_hooks(HMODULE exe)
{
    hook_iat(exe, "comdlg32.dll", "GetOpenFileNameA", my_GetOpenFileNameA, (void **)&real_GetOpenFileNameA);
    hook_iat(exe, "comdlg32.dll", "GetSaveFileNameA", my_GetSaveFileNameA, (void **)&real_GetSaveFileNameA);
}
