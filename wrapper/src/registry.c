/* The game's registry, kept in Metal98.ini in the game folder.

   Metal98.exe keeps its settings with MFC's profile functions under HKCU\Software\KnightSoft\Metal Knights,
   writes an uninstall entry under HKLM at every start and a machine stamp under HKLM\SOFTWARE\Classes\KmFmCK at
   the first NetMetal login, and may register its file types under HKCR. KnightSpy.exe keeps its window
   position under the same KnightSoft key. Every Reg* function both programs import is replaced here:

   - every write (create key, set value, delete) goes to our store, which is saved to Metal98.ini at once;
   - a read looks in our store first; keys outside the game's own ones (OWNED) that the store does not hold are
     opened in Windows' registry read-only (MFC reads "WheelScrollLines" and OLE CLSIDs), never written;
   - every handle the game gets is ours: writes through it can never reach Windows.

   Metal98.ini holds one section per key, [HKEY_CURRENT_USER\Software\...], and one line per value:
   name=sz:text, name=dword:0000002a, name=hex:2c,00,..., name=hex(N):... for other types; "@" is the default
   value. In names and texts \\, \n, \r, \t and \= are escaped. Lines before the first key section and sections
   whose name does not start with HKEY_ are kept as they are. */
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Value {
    char *name;                 /* "" = default value */
    DWORD type;
    BYTE *data;
    DWORD size;
    struct Value *next;
} Value;

typedef struct Key {
    char *path;                 /* full path, e.g. HKEY_CURRENT_USER\Software\KnightSoft */
    Value *values;
    struct Key *next;
} Key;

#define HANDLE_MAGIC 0x4b4d4b52 /* "RKMK" */
typedef struct {
    DWORD magic;
    char path[600];
    HKEY real;                  /* Windows' key opened read-only, or NULL */
} Handle;

static Key *g_keys, *g_keys_tail;
static char *g_extra;           /* lines kept as they are (preamble, non-registry sections) */
static char g_file[MAX_PATH];
static CRITICAL_SECTION g_lock;

/* Keys that belong to the game: never read from Windows' registry, even when our store does not hold them. */
static const char *const OWNED[] = {
    "HKEY_CURRENT_USER\\Software\\KnightSoft",
    "HKEY_LOCAL_MACHINE\\SOFTWARE\\Classes\\KmFmCK",
    "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Metal Knights",
};

/* Keys whose writes are dropped: the uninstall entry the game writes at every start (with the game's path)
   is of no use without an installer. */
static const char *const DISCARD[] = {
    "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Metal Knights",
};

static LSTATUS (WINAPI *real_RegOpenKeyExA)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
static LSTATUS (WINAPI *real_RegQueryValueExA)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
static LSTATUS (WINAPI *real_RegCloseKey)(HKEY);

/* ---------------------------------------------------------------- paths */

static const char *root_name(HKEY h)
{
    switch ((ULONG_PTR)h) {
    case (ULONG_PTR)HKEY_CLASSES_ROOT: return "HKEY_CLASSES_ROOT";
    case (ULONG_PTR)HKEY_CURRENT_USER: return "HKEY_CURRENT_USER";
    case (ULONG_PTR)HKEY_LOCAL_MACHINE: return "HKEY_LOCAL_MACHINE";
    case (ULONG_PTR)HKEY_USERS: return "HKEY_USERS";
    case (ULONG_PTR)HKEY_CURRENT_CONFIG: return "HKEY_CURRENT_CONFIG";
    }
    return NULL;
}

static HKEY root_key(const char *path, const char **rest)
{
    static const HKEY roots[] = { HKEY_CLASSES_ROOT, HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE, HKEY_USERS,
                                  HKEY_CURRENT_CONFIG };
    for (int i = 0; i < 5; i++) {
        const char *n = root_name(roots[i]);
        size_t len = strlen(n);
        if (!_strnicmp(path, n, len) && (path[len] == '\\' || !path[len])) {
            *rest = path[len] ? path + len + 1 : "";
            return roots[i];
        }
    }
    return NULL;
}

static Handle *as_handle(HKEY h)
{
    if (root_name(h) || !h) return NULL;
    Handle *k = (Handle *)h;
    return k->magic == HANDLE_MAGIC ? k : NULL;
}

/* parent key + sub key -> full path; FALSE for a handle that is neither a root nor ours */
static BOOL join(HKEY parent, const char *sub, char *out, size_t n)
{
    const char *base = root_name(parent);
    Handle *k = as_handle(parent);
    if (k) base = k->path;
    if (!base) return FALSE;
    snprintf(out, n, "%s", base);
    if (sub) {
        while (*sub == '\\') sub++;
        if (*sub) {
            size_t len = strlen(out);
            snprintf(out + len, n - len, "\\%s", sub);
        }
    }
    size_t len = strlen(out);
    while (len && out[len - 1] == '\\') out[--len] = 0;
    return TRUE;
}

/* a is b or below b */
static BOOL is_under(const char *a, const char *b)
{
    size_t n = strlen(b);
    return !_strnicmp(a, b, n) && (a[n] == '\\' || !a[n]);
}

static BOOL owned(const char *path)
{
    for (int i = 0; i < ARRAYSIZE(OWNED); i++)
        if (is_under(path, OWNED[i])) return TRUE;
    return FALSE;
}

static BOOL discarded(const char *path)
{
    for (int i = 0; i < ARRAYSIZE(DISCARD); i++)
        if (is_under(path, DISCARD[i])) return TRUE;
    return FALSE;
}

/* a parent of one of the game's keys (HKCU\Software for MFC): opens as an empty key of ours */
static BOOL owned_parent(const char *path)
{
    for (int i = 0; i < ARRAYSIZE(OWNED); i++)
        if (is_under(OWNED[i], path)) return TRUE;
    return FALSE;
}

/* ---------------------------------------------------------------- store */

static char *dup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    memcpy(d, s, n);
    return d;
}

static Key *find_key(const char *path)
{
    for (Key *k = g_keys; k; k = k->next)
        if (!_stricmp(k->path, path)) return k;
    return NULL;
}

/* the key or a key below it is in the store */
static BOOL store_has(const char *path)
{
    for (Key *k = g_keys; k; k = k->next)
        if (is_under(k->path, path)) return TRUE;
    return FALSE;
}

static Key *add_key(const char *path)
{
    Key *k = find_key(path);
    if (k) return k;
    k = calloc(1, sizeof *k);
    k->path = dup(path);
    if (g_keys_tail) g_keys_tail->next = k; else g_keys = k;
    g_keys_tail = k;
    return k;
}

static Value *find_value(Key *k, const char *name)
{
    if (!k) return NULL;
    for (Value *v = k->values; v; v = v->next)
        if (!_stricmp(v->name, name)) return v;
    return NULL;
}

static void set_value(Key *k, const char *name, DWORD type, const BYTE *data, DWORD size)
{
    Value *v = find_value(k, name);
    if (!v) {
        v = calloc(1, sizeof *v);
        v->name = dup(name);
        Value **tail = &k->values;
        while (*tail) tail = &(*tail)->next;
        *tail = v;
    }
    free(v->data);
    v->type = type;
    v->size = size;
    v->data = malloc(size ? size : 1);
    if (size) memcpy(v->data, data, size);
}

static BOOL delete_value(Key *k, const char *name)
{
    if (!k) return FALSE;
    for (Value **p = &k->values; *p; p = &(*p)->next) {
        if (_stricmp((*p)->name, name)) continue;
        Value *v = *p;
        *p = v->next;
        free(v->name);
        free(v->data);
        free(v);
        return TRUE;
    }
    return FALSE;
}

static BOOL delete_tree(const char *path)
{
    BOOL found = FALSE;
    Key *prev = NULL;
    for (Key *k = g_keys; k;) {
        Key *next = k->next;
        if (is_under(k->path, path)) {
            while (k->values) delete_value(k, k->values->name);
            if (prev) prev->next = next; else g_keys = next;
            if (g_keys_tail == k) g_keys_tail = prev;
            free(k->path);
            free(k);
            found = TRUE;
        } else {
            prev = k;
        }
        k = next;
    }
    return found;
}

/* ---------------------------------------------------------------- Metal98.ini */

static void put_escaped(FILE *f, const char *s, DWORD max)
{
    for (DWORD i = 0; i < max && s[i]; i++) {
        switch (s[i]) {
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n", f); break;
        case '\r': fputs("\\r", f); break;
        case '\t': fputs("\\t", f); break;
        case '=': fputs("\\=", f); break;
        default: fputc(s[i], f);
        }
    }
}

/* undoes put_escaped in place up to an unescaped stop character (0 = end); returns where it stopped */
static char *unescape(char *s, char stop)
{
    char *w = s, *r = s;
    for (; *r && *r != stop; r++) {
        if (*r == '\\' && r[1]) {
            r++;
            *w++ = *r == 'n' ? '\n' : *r == 'r' ? '\r' : *r == 't' ? '\t' : *r;
        } else {
            *w++ = *r;
        }
    }
    char *end = r;
    if (w < end) *w = 0;
    return end;
}

static void save(void)
{
    char tmp[MAX_PATH];
    snprintf(tmp, sizeof tmp, "%s.tmp", g_file);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        log_line("registry: cannot write %s", tmp);
        return;
    }
    if (g_extra) fputs(g_extra, f);
    for (Key *k = g_keys; k; k = k->next) {
        fprintf(f, "[%s]\r\n", k->path);
        for (Value *v = k->values; v; v = v->next) {
            if (*v->name) put_escaped(f, v->name, MAXDWORD); else fputc('@', f);
            fputc('=', f);
            if ((v->type == REG_SZ || v->type == REG_EXPAND_SZ) && v->size && !memchr(v->data, 0, v->size - 1)
                && !v->data[v->size - 1]) {
                fputs(v->type == REG_SZ ? "sz:" : "esz:", f);
                put_escaped(f, (char *)v->data, v->size);
            } else if (v->type == REG_DWORD && v->size == 4) {
                fprintf(f, "dword:%08lx", *(DWORD *)v->data);
            } else {
                if (v->type == REG_BINARY) fputs("hex:", f); else fprintf(f, "hex(%lu):", v->type);
                for (DWORD i = 0; i < v->size; i++) fprintf(f, i ? ",%02x" : "%02x", v->data[i]);
            }
            fputs("\r\n", f);
        }
        fputs("\r\n", f);
    }
    fclose(f);
    if (!MoveFileExA(tmp, g_file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        log_line("registry: cannot replace %s (error %lu)", g_file, GetLastError());
}

static void append_extra(const char *line)
{
    size_t old = g_extra ? strlen(g_extra) : 0, n = strlen(line);
    g_extra = realloc(g_extra, old + n + 3);
    memcpy(g_extra + old, line, n);
    memcpy(g_extra + old + n, "\r\n", 3);
}

static void load(void)
{
    FILE *f = fopen(g_file, "rb");
    if (!f) {
        log_line("registry: %s not found, starting empty", g_file);
        return;
    }
    char line[16384];
    Key *key = NULL;
    BOOL extra = TRUE;          /* in the preamble or in a section of ours */
    int values = 0;
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (line[0] == '[') {
            char *end = strrchr(line, ']');
            if (end && !_strnicmp(line + 1, "HKEY_", 5)) {
                *end = 0;
                const char *rest;
                if (root_key(line + 1, &rest)) {
                    key = add_key(line + 1);
                    extra = FALSE;
                    continue;
                }
            }
            extra = TRUE;
            key = NULL;
        }
        if (extra) {
            append_extra(line);
            continue;
        }
        if (!key || !n || line[0] == ';') continue;
        char *eq = unescape(line, '=');
        if (*eq != '=') continue;
        *eq = 0;
        const char *name = strcmp(line, "@") ? line : "";
        char *val = eq + 1;
        if (!strncmp(val, "sz:", 3) || !strncmp(val, "esz:", 4)) {
            DWORD type = val[0] == 's' ? REG_SZ : REG_EXPAND_SZ;
            val += type == REG_SZ ? 3 : 4;
            unescape(val, 0);
            set_value(key, name, type, (BYTE *)val, (DWORD)strlen(val) + 1);
        } else if (!strncmp(val, "dword:", 6)) {
            DWORD d = strtoul(val + 6, NULL, 16);
            set_value(key, name, REG_DWORD, (BYTE *)&d, 4);
        } else if (!strncmp(val, "hex", 3)) {
            DWORD type = REG_BINARY;
            char *p = val + 3;
            if (*p == '(') type = strtoul(p + 1, &p, 10), p += *p == ')';
            if (*p++ != ':') continue;
            BYTE *data = malloc(strlen(p) / 3 + 2);
            DWORD size = 0;
            while (*p) {
                char *e;
                unsigned long b = strtoul(p, &e, 16);
                if (e == p) break;
                data[size++] = (BYTE)b;
                p = *e == ',' ? e + 1 : e;
            }
            set_value(key, name, type, data, size);
            free(data);
        } else {
            continue;
        }
        values++;
    }
    fclose(f);
    log_line("registry: %s, %d values", g_file, values);
}

/* ---------------------------------------------------------------- the Reg* functions */

static Handle *new_handle(const char *path)
{
    Handle *k = calloc(1, sizeof *k);
    k->magic = HANDLE_MAGIC;
    lstrcpynA(k->path, path, sizeof k->path);
    if (!owned(path)) {
        const char *rest;
        HKEY root = root_key(path, &rest);
        if (root && real_RegOpenKeyExA(root, rest, 0, KEY_READ, &k->real) != ERROR_SUCCESS) k->real = NULL;
    }
    return k;
}

static LSTATUS open_key(HKEY parent, const char *sub, PHKEY out, BOOL create, LPDWORD disposition)
{
    char path[600];
    if (!out) return ERROR_INVALID_PARAMETER;
    *out = NULL;
    if (!join(parent, sub, path, sizeof path)) return ERROR_INVALID_HANDLE;
    EnterCriticalSection(&g_lock);
    LSTATUS r = ERROR_SUCCESS;
    BOOL existed = store_has(path);
    Handle *k = NULL;
    if (create) {
        if (!existed && !discarded(path)) {
            add_key(path);
            save();
        }
        k = new_handle(path);
        if (disposition) *disposition = existed || k->real ? REG_OPENED_EXISTING_KEY : REG_CREATED_NEW_KEY;
    } else if (existed || owned_parent(path)) {
        k = new_handle(path);
    } else if (!owned(path)) {
        k = new_handle(path);
        if (!k->real) {
            free(k);
            k = NULL;
            r = ERROR_FILE_NOT_FOUND;
        }
    } else {
        r = ERROR_FILE_NOT_FOUND;
    }
    LeaveCriticalSection(&g_lock);
    *out = (HKEY)k;
    log_debug("Reg%sKey %s -> %ld%s", create ? "Create" : "Open", path, r, k && k->real ? " (Windows, read-only)" : "");
    return r;
}

static LSTATUS WINAPI my_RegOpenKeyExA(HKEY h, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    (void)opt;
    (void)sam;
    return open_key(h, sub, out, FALSE, NULL);
}

static LSTATUS WINAPI my_RegOpenKeyA(HKEY h, LPCSTR sub, PHKEY out)
{
    return open_key(h, sub, out, FALSE, NULL);
}

static LSTATUS WINAPI my_RegCreateKeyExA(HKEY h, LPCSTR sub, DWORD res, LPSTR cls, DWORD opt, REGSAM sam,
                                         const LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disposition)
{
    (void)res, (void)cls, (void)opt, (void)sam, (void)sa;
    return open_key(h, sub, out, TRUE, disposition);
}

static LSTATUS WINAPI my_RegCreateKeyA(HKEY h, LPCSTR sub, PHKEY out)
{
    return open_key(h, sub, out, TRUE, NULL);
}

static LSTATUS WINAPI my_RegCloseKey(HKEY h)
{
    if (root_name(h)) return ERROR_SUCCESS;
    Handle *k = as_handle(h);
    if (!k) return ERROR_INVALID_HANDLE;
    if (k->real) real_RegCloseKey(k->real);
    k->magic = 0;
    free(k);
    return ERROR_SUCCESS;
}

static LSTATUS query(const char *path, HKEY real, const char *name, LPDWORD type, LPBYTE data, LPDWORD size)
{
    if (!name) name = "";
    EnterCriticalSection(&g_lock);
    Value *v = find_value(find_key(path), name);
    LSTATUS r;
    if (v) {
        r = ERROR_SUCCESS;
        if (type) *type = v->type;
        if (data && (!size || *size < v->size)) r = size ? ERROR_MORE_DATA : ERROR_INVALID_PARAMETER;
        else if (data) memcpy(data, v->data, v->size);
        if (size) *size = v->size;
    } else if (real) {
        r = real_RegQueryValueExA(real, name, NULL, type, data, size);
    } else {
        r = ERROR_FILE_NOT_FOUND;
    }
    LeaveCriticalSection(&g_lock);
    log_debug("RegQueryValue %s [%s] -> %ld%s", path, name, r, !v && real ? " (Windows)" : "");
    return r;
}

static LSTATUS WINAPI my_RegQueryValueExA(HKEY h, LPCSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD size)
{
    (void)res;
    char path[600];
    Handle *k = as_handle(h);
    if (!join(h, NULL, path, sizeof path)) return ERROR_INVALID_HANDLE;
    return query(path, k ? k->real : NULL, name, type, data, size);
}

static LSTATUS set(HKEY h, const char *sub, const char *name, DWORD type, const BYTE *data, DWORD size)
{
    char path[600];
    if (!join(h, sub, path, sizeof path)) return ERROR_INVALID_HANDLE;
    if (discarded(path)) {
        log_debug("RegSetValue %s [%s]: dropped", path, name ? name : "");
        return ERROR_SUCCESS;
    }
    EnterCriticalSection(&g_lock);
    set_value(add_key(path), name ? name : "", type, data, size);
    save();
    LeaveCriticalSection(&g_lock);
    log_debug("RegSetValue %s [%s] type %lu, %lu bytes", path, name ? name : "", type, size);
    return ERROR_SUCCESS;
}

static LSTATUS WINAPI my_RegSetValueExA(HKEY h, LPCSTR name, DWORD res, DWORD type, const BYTE *data, DWORD size)
{
    (void)res;
    return set(h, NULL, name, type, data, size);
}

/* the default value of a sub key, as text */
static LSTATUS WINAPI my_RegSetValueA(HKEY h, LPCSTR sub, DWORD type, LPCSTR data, DWORD size)
{
    (void)size;
    if (type != REG_SZ || !data) return ERROR_INVALID_PARAMETER;
    return set(h, sub, "", REG_SZ, (const BYTE *)data, (DWORD)strlen(data) + 1);
}

static LSTATUS WINAPI my_RegQueryValueA(HKEY h, LPCSTR sub, LPSTR data, PLONG size)
{
    HKEY k;
    LSTATUS r = open_key(h, sub, &k, FALSE, NULL);
    if (r != ERROR_SUCCESS) return r;
    DWORD type, n = size ? (DWORD)*size : 0;
    r = my_RegQueryValueExA(k, NULL, NULL, &type, (LPBYTE)data, size ? &n : NULL);
    if (r == ERROR_FILE_NOT_FOUND) {    /* a key without a default value reads as "" */
        r = ERROR_SUCCESS;
        n = 1;
        if (data && size && *size > 0) data[0] = 0;
    }
    if (size) *size = (LONG)n;
    my_RegCloseKey(k);
    return r;
}

static LSTATUS WINAPI my_RegDeleteValueA(HKEY h, LPCSTR name)
{
    char path[600];
    if (!join(h, NULL, path, sizeof path)) return ERROR_INVALID_HANDLE;
    EnterCriticalSection(&g_lock);
    BOOL found = delete_value(find_key(path), name ? name : "");
    if (found) save();
    LeaveCriticalSection(&g_lock);
    log_debug("RegDeleteValue %s [%s] -> %d", path, name ? name : "", found);
    return found ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND;
}

static LSTATUS WINAPI my_RegDeleteKeyA(HKEY h, LPCSTR sub)
{
    char path[600];
    if (!sub || !*sub) return ERROR_INVALID_PARAMETER;
    if (!join(h, sub, path, sizeof path)) return ERROR_INVALID_HANDLE;
    EnterCriticalSection(&g_lock);
    BOOL found = delete_tree(path);
    if (found) save();
    LeaveCriticalSection(&g_lock);
    log_debug("RegDeleteKey %s -> %d", path, found);
    return found ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND;
}

void registry_install_hooks(HMODULE exe)
{
    HMODULE adv = LoadLibraryA("advapi32.dll");
    real_RegOpenKeyExA = (void *)GetProcAddress(adv, "RegOpenKeyExA");
    real_RegQueryValueExA = (void *)GetProcAddress(adv, "RegQueryValueExA");
    real_RegCloseKey = (void *)GetProcAddress(adv, "RegCloseKey");
    InitializeCriticalSection(&g_lock);
    game_path(g_file, "Metal98.ini");
    load();

    static const struct { const char *name; void *fn; } hooks[] = {
        { "RegOpenKeyExA", my_RegOpenKeyExA }, { "RegOpenKeyA", my_RegOpenKeyA },
        { "RegCreateKeyExA", my_RegCreateKeyExA }, { "RegCreateKeyA", my_RegCreateKeyA },
        { "RegCloseKey", my_RegCloseKey }, { "RegQueryValueExA", my_RegQueryValueExA },
        { "RegQueryValueA", my_RegQueryValueA }, { "RegSetValueExA", my_RegSetValueExA },
        { "RegSetValueA", my_RegSetValueA }, { "RegDeleteValueA", my_RegDeleteValueA },
        { "RegDeleteKeyA", my_RegDeleteKeyA },
    };
    for (int i = 0; i < ARRAYSIZE(hooks); i++) hook_iat(exe, "advapi32.dll", hooks[i].name, hooks[i].fn, NULL);

    /* anything else in advapi32 the exe imports that could write to the registry would slip past us */
    BYTE *base = (BYTE *)exe;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); dir.VirtualAddress && d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, "advapi32.dll")) continue;
        IMAGE_THUNK_DATA *t = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        for (; t->u1.AddressOfData; t++) {
            if (IMAGE_SNAP_BY_ORDINAL(t->u1.Ordinal)) continue;
            const char *fn = (char *)((IMAGE_IMPORT_BY_NAME *)(base + t->u1.AddressOfData))->Name;
            BOOL ours = FALSE;
            for (int i = 0; i < ARRAYSIZE(hooks); i++) ours |= !strcmp(fn, hooks[i].name);
            if (!ours && !strncmp(fn, "Reg", 3)) log_line("registry: %s is not redirected", fn);
        }
    }
}
