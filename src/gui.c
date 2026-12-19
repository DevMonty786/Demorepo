/* gui.c - WineSkin Win32 front end.  SPDX-License-Identifier: MIT
 *
 * Plain Win32 + common controls only (no MFC/.NET/GDI+), so it runs inside
 * Wine / Winlator.  Build:  see Makefile  (-municode -mwindows).
 */
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define _WIN32_IE    0x0600
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "skin.h"
#include "regtweaks.h"
#include "plat.h"

/* ------------------------------------------------------------------ ids */
enum {
    IDC_STYLE = 100, IDC_NATIVE, IDC_NATIVE_B, IDC_SYS32, IDC_SYS32_B, IDC_WOW, IDC_WOW_B,
    IDC_RUNTIME, IDC_RUNTIME_B, IDC_STRIP, IDC_DRY, IDC_LIST, IDC_SCAN, IDC_APPLY,
    IDC_RESTORE, IDC_ICONS, IDC_REG, IDC_LOG, IDC_ALL, IDC_NONE,
    /* registry window */
    IDR_VER = 300, IDR_SIZE, IDR_THEME, IDR_THEME_B, IDR_APPLY, IDR_EXPORT,
    /* icon browser */
    IDI_PATH = 400, IDI_BROWSE, IDI_LOAD, IDI_LIST, IDI_INFO
};

static HINSTANCE g_inst;
static HWND g_main, g_style, g_native, g_sys32, g_wow, g_runtime, g_strip, g_dry, g_list, g_log;
static Profile g_profile;
static int g_have_profile;
static wchar_t g_exedir[MAX_PATH];
static wchar_t (*g_prof_paths)[MAX_PATH];
static int g_nprof;

/* ------------------------------------------------------------- utilities */
static char *w2u(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = n > 0 ? malloc((size_t)n) : NULL;
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}
static wchar_t *u2w(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc((size_t)n * sizeof(wchar_t)) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static char *edit_utf8(HWND e)
{
    wchar_t buf[1024];
    GetWindowTextW(e, buf, 1024);
    return w2u(buf);
}

static void gui_log(void *ud, const char *msg)
{
    wchar_t *w = u2w(msg);
    int len;
    (void)ud;
    if (!w) return;
    len = GetWindowTextLengthW(g_log);
    SendMessageW(g_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)w);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
    free(w);
}

static HWND mk(HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style,
               int x, int y, int w, int h, int id, DWORD ex)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                           parent, (HMENU)(INT_PTR)id, g_inst, NULL);
}

static BOOL CALLBACK set_font_cb(HWND h, LPARAM f) { SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE); return TRUE; }
static void apply_font(HWND parent) { EnumChildWindows(parent, set_font_cb, (LPARAM)GetStockObject(DEFAULT_GUI_FONT)); }

static int browse_folder(HWND owner, HWND edit)
{
    BROWSEINFOW bi; LPITEMIDLIST pidl; wchar_t path[MAX_PATH];
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = owner;
    bi.lpszTitle = L"Choose a folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return 0;
    if (SHGetPathFromIDListW(pidl, path)) SetWindowTextW(edit, path);
    CoTaskMemFree(pidl);
    return 1;
}

static int browse_file(HWND owner, HWND edit, const wchar_t *filter, int save)
{
    OPENFILENAMEW o; wchar_t path[MAX_PATH] = L"";
    (void)save;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = owner; o.lpstrFile = path; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = filter; o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&o)) return 0;
    SetWindowTextW(edit, path);
    return 1;
}

/* ------------------------------------------------------- profile handling */
static void fill_targets(void)
{
    ListView_DeleteAllItems(g_list);
    if (!g_have_profile) return;
    for (size_t i = 0; i < g_profile.ntargets; i++) {
        const MapTarget *t = &g_profile.targets[i];
        wchar_t *d = u2w(t->dll), *s = u2w(t->install_only ? "(copied as-is)" : t->source);
        LVITEMW it; memset(&it, 0, sizeof it);
        it.mask = LVIF_TEXT; it.iItem = (int)i; it.pszText = d;
        SendMessageW(g_list, LVM_INSERTITEMW, 0, (LPARAM)&it);
        ListView_SetItemText(g_list, (int)i, 1, s);
        ListView_SetCheckState(g_list, (int)i, TRUE);
        free(d); free(s);
    }
}

static int load_profile_path(const wchar_t *wpath)
{
    char *p = w2u(wpath), err[200];
    Profile np;
    int r;
    if (!p) return -1;
    r = profile_load_file(p, &np, err, sizeof err);
    if (r) {
        wchar_t msg[300]; wchar_t *e = u2w(err);
        _snwprintf(msg, 300, L"Cannot load profile:\n%ls", e ? e : L"?");
        MessageBoxW(g_main, msg, L"WineSkin", MB_ICONERROR);
        free(e); free(p);
        return -1;
    }
    if (g_have_profile) profile_free(&g_profile);
    g_profile = np; g_have_profile = 1;
    free(p);
    fill_targets();
    return 0;
}

static void scan_profiles(void)
{
    wchar_t pat[MAX_PATH]; WIN32_FIND_DATAW fd; HANDLE h;
    int cap = 0;
    _snwprintf(pat, MAX_PATH, L"%ls\\profiles\\*.map", g_exedir);
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (g_nprof == cap) {
                cap = cap ? cap * 2 : 8;
                g_prof_paths = realloc(g_prof_paths, (size_t)cap * sizeof *g_prof_paths);
            }
            _snwprintf(g_prof_paths[g_nprof], MAX_PATH, L"%ls\\profiles\\%ls", g_exedir, fd.cFileName);
            {   /* use the 'profile <name>' line as the label when possible */
                char *u = w2u(g_prof_paths[g_nprof]), err[64]; Profile tmp; wchar_t *lab = NULL;
                if (u && !profile_load_file(u, &tmp, err, sizeof err)) {
                    if (tmp.name[0]) lab = u2w(tmp.name);
                    profile_free(&tmp);
                }
                SendMessageW(g_style, CB_ADDSTRING, 0, (LPARAM)(lab ? lab : fd.cFileName));
                free(lab); free(u);
            }
            g_nprof++;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    SendMessageW(g_style, CB_ADDSTRING, 0, (LPARAM)L"Custom .map file...");
}

/* --------------------------------------------------------------- job setup */
typedef struct { char *native; char *dirs[8]; int n; int *enabled; size_t ntargets; } UiJob;

static int dir_exists(const char *p)
{
    wchar_t *w = u2w(p); DWORD a;
    if (!w) return 0;
    a = GetFileAttributesW(w); free(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void add_dir(UiJob *j, char *d)
{
    if (!d || !*d || j->n >= 8) { free(d); return; }
    j->dirs[j->n++] = d;
}

static void ui_collect(UiJob *j)
{
    char *rt;
    memset(j, 0, sizeof *j);
    j->native = edit_utf8(g_native);
    add_dir(j, edit_utf8(g_sys32));
    add_dir(j, edit_utf8(g_wow));
    rt = edit_utf8(g_runtime);
    if (rt && *rt) {
        char *a = plat_join(rt, "x86_64-windows"), *b = plat_join(rt, "i386-windows");
        int any = 0;
        if (a && dir_exists(a)) { add_dir(j, a); any = 1; } else free(a);
        if (b && dir_exists(b)) { add_dir(j, b); any = 1; } else free(b);
        if (!any) { add_dir(j, rt); rt = NULL; }
    }
    free(rt);
    j->ntargets = g_have_profile ? g_profile.ntargets : 0;
    j->enabled = calloc(j->ntargets ? j->ntargets : 1, sizeof(int));
    for (size_t i = 0; i < j->ntargets; i++) j->enabled[i] = ListView_GetCheckState(g_list, (int)i) ? 1 : 0;
}

static void ui_free(UiJob *j)
{
    free(j->native); free(j->enabled);
    for (int i = 0; i < j->n; i++) free(j->dirs[i]);
}

static void make_skinjob(SkinJob *s, UiJob *u, int dry_override)
{
    memset(s, 0, sizeof *s);
    s->native_dir = u->native; s->wine_dirs = (const char **)u->dirs; s->nwine = (size_t)u->n;
    s->profile = &g_profile; s->enabled = u->enabled;
    s->strip_png = SendMessageW(g_strip, BM_GETCHECK, 0, 0) == BST_CHECKED;
    s->dry_run = dry_override || SendMessageW(g_dry, BM_GETCHECK, 0, 0) == BST_CHECKED;
    s->log = gui_log;
}

static void do_scan(void)
{
    UiJob u; SkinJob s;
    if (!g_have_profile) return;
    ui_collect(&u); make_skinjob(&s, &u, 0);
    for (size_t i = 0; i < g_profile.ntargets; i++) {
        char st[160]; wchar_t *w;
        skin_scan_target(&s, &g_profile.targets[i], st, sizeof st);
        w = u2w(st);
        ListView_SetItemText(g_list, (int)i, 2, w ? w : L"");
        free(w);
    }
    ui_free(&u);
}

static void do_run(int restore)
{
    UiJob u; SkinJob s; int fails;
    if (!g_have_profile) { MessageBoxW(g_main, L"Choose a Windows style first.", L"WineSkin", MB_ICONINFORMATION); return; }
    ui_collect(&u);
    if (!u.n) { MessageBoxW(g_main, L"Enter at least one Wine DLL folder.", L"WineSkin", MB_ICONINFORMATION); ui_free(&u); return; }
    if (!restore && (!u.native || !*u.native)) { MessageBoxW(g_main, L"Choose the folder that contains your own Windows DLLs.", L"WineSkin", MB_ICONINFORMATION); ui_free(&u); return; }
    make_skinjob(&s, &u, 0);
    if (!s.dry_run) {
        const wchar_t *q = restore ? L"Restore the original Wine DLLs from the backups?"
            : L"Patch the selected Wine DLLs?\n\nOriginals are backed up first (.wineskin-backup).\nClose all Wine programs first for best results.";
        if (MessageBoxW(g_main, q, L"WineSkin", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) { ui_free(&u); return; }
    }
    SetCursor(LoadCursorW(NULL, IDC_WAIT));
    gui_log(NULL, restore ? "=== Restore ===" : "=== Apply ===");
    fails = restore ? skin_restore(&s) : skin_apply(&s);
    if (restore) gui_log(NULL, fails ? "Restore finished with problems." : "Restore finished.");
    SetCursor(LoadCursorW(NULL, IDC_ARROW));
    ui_free(&u);
    do_scan();
}

/* ------------------------------------------------------------ registry window */
static HWND g_reg_wnd;

static void reg_options(HWND w, RegOptions *o, char **keep1, char **keep2)
{
    static const char *vers[] = { NULL, "win7", "win10", "win11" };
    static const int sizes[] = { 0, 32, 48, 64 };
    int v = (int)SendDlgItemMessageW(w, IDR_VER, CB_GETCURSEL, 0, 0);
    int z = (int)SendDlgItemMessageW(w, IDR_SIZE, CB_GETCURSEL, 0, 0);
    memset(o, 0, sizeof *o);
    o->win_version = (v > 0 && v < 4) ? vers[v] : NULL;
    o->icon_size = (z > 0 && z < 4) ? sizes[z] : 0;
    *keep1 = edit_utf8(GetDlgItem(w, IDR_THEME));
    *keep2 = NULL;
    o->theme_msstyles = (*keep1 && **keep1) ? *keep1 : NULL;
}

static LRESULT CALLBACK reg_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE: {
        HWND c;
        mk(h, L"STATIC", L"Windows version reported by Wine:", 0, 12, 14, 240, 18, 0, 0);
        c = mk(h, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 260, 10, 180, 120, IDR_VER, 0);
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"(leave unchanged)");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Windows 7");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Windows 10");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Windows 11");
        SendMessageW(c, CB_SETCURSEL, 0, 0);
        mk(h, L"STATIC", L"Shell (desktop/explorer) icon size:", 0, 12, 48, 240, 18, 0, 0);
        c = mk(h, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 260, 44, 180, 120, IDR_SIZE, 0);
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"(leave unchanged)");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"32 px");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"48 px");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"64 px");
        SendMessageW(c, CB_SETCURSEL, 0, 0);
        mk(h, L"STATIC", L"Visual style (.msstyles) - your own file, e.g. C:\\windows\\Resources\\Themes\\aero\\aero.msstyles", 0, 12, 82, 520, 18, 0, 0);
        mk(h, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 12, 104, 440, 22, IDR_THEME, WS_EX_CLIENTEDGE);
        mk(h, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 460, 103, 80, 24, IDR_THEME_B, 0);
        mk(h, L"BUTTON", L"Apply to registry", BS_DEFPUSHBUTTON | WS_TABSTOP, 12, 144, 140, 28, IDR_APPLY, 0);
        mk(h, L"STATIC", L"Previous values are saved to wineskin-registry-backup.reg next to the program.", 0, 12, 182, 530, 18, 0, 0);
        apply_font(h);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDR_THEME_B) { browse_file(h, GetDlgItem(h, IDR_THEME), L"Visual styles (*.msstyles)\0*.msstyles\0All files\0*.*\0", 0); return 0; }
        if (LOWORD(wp) == IDR_APPLY) {
            RegOptions o; char *k1, *k2; wchar_t bk[MAX_PATH]; char *bku; int fails;
            reg_options(h, &o, &k1, &k2);
            if (!o.win_version && !o.icon_size && !o.theme_msstyles) { MessageBoxW(h, L"Nothing selected.", L"WineSkin", MB_ICONINFORMATION); free(k1); return 0; }
            _snwprintf(bk, MAX_PATH, L"%ls\\wineskin-registry-backup.reg", g_exedir);
            bku = w2u(bk);
            fails = regtweaks_apply(&o, bku, gui_log, NULL);
            MessageBoxW(h, fails ? L"Some values could not be written. See the log." : L"Registry updated. Restart the Wine server (or the container) to apply.", L"WineSkin", fails ? MB_ICONWARNING : MB_ICONINFORMATION);
            free(bku); free(k1);
            return 0;
        }
        break;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_reg_wnd = NULL; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void open_registry_window(void)
{
    if (g_reg_wnd) { SetForegroundWindow(g_reg_wnd); return; }
    g_reg_wnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"WineSkinReg", L"WineSkin - Registry tweaks",
        WS_CAPTION | WS_SYSMENU | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 570, 250, g_main, NULL, g_inst, NULL);
}

/* -------------------------------------------------------------- icon browser */
typedef struct { HWND edit, list, info; HIMAGELIST il; PeResSet set; int loaded; } Browser;

static HICON make_icon(const PeResSet *s, const PeItem *grp, int want)
{
    PeGroupEntry e[48]; int n = pe_group_entries(s, grp, PE_RT_ICON, e, 48), best = -1;
    if (n <= 0) return NULL;
    for (int pass = 0; pass < 2 && best < 0; pass++) {          /* pass 0: no PNG, pass 1: anything */
        int bw = -1;
        for (int i = 0; i < n; i++) {
            if (pass == 0 && e[i].is_png) continue;
            if (e[i].width <= want && (int)e[i].width > bw) { bw = e[i].width; best = i; }
        }
        if (best < 0)                                             /* everything larger than 'want' */
            for (int i = 0; i < n; i++) if (!(pass == 0 && e[i].is_png) && (best < 0 || e[i].width < e[best].width)) best = i;
    }
    if (best < 0) return NULL;
    {
        PeItem *leaf = pe_set_find(s, PE_RT_ICON, pe_name_id(e[best].id));
        if (!leaf || !leaf->size) return NULL;
        return CreateIconFromResourceEx(leaf->data, leaf->size, TRUE, 0x00030000, want, want, LR_DEFAULTCOLOR);
    }
}

static void browser_load(HWND h, Browser *b)
{
    char *path = edit_utf8(b->edit), err[200];
    uint8_t *buf; size_t n; int shown = 0;
    if (!path || !*path) { free(path); return; }
    ListView_DeleteAllItems(b->list);
    if (b->il) { ImageList_Destroy(b->il); b->il = NULL; }
    pe_set_free(&b->set);
    if (plat_read_file(path, &buf, &n)) { MessageBoxW(h, L"Cannot read that file.", L"WineSkin", MB_ICONERROR); free(path); return; }
    if (pe_read_resources(buf, n, &b->set, err, sizeof err)) {
        wchar_t *e = u2w(err); wchar_t m[300];
        _snwprintf(m, 300, L"Not a valid PE file: %ls", e ? e : L"");
        MessageBoxW(h, m, L"WineSkin", MB_ICONERROR); free(e); free(buf); free(path); return;
    }
    free(buf); free(path);
    b->il = ImageList_Create(48, 48, ILC_COLOR32 | ILC_MASK, 64, 64);
    ListView_SetImageList(b->list, b->il, LVSIL_NORMAL);
    for (size_t i = 0; i < b->set.count; i++) {
        PeItem *it = &b->set.items[i];
        PeName nm; char label[96]; wchar_t *wl; HICON ic; LVITEMW lv; int img = -1;
        if (it->type_str || it->type != PE_RT_GROUP_ICON) continue;
        nm.id = it->name; nm.str = it->name_str;
        pe_name_to_ascii(nm, label, sizeof label);
        ic = make_icon(&b->set, it, 48);
        if (ic) { img = ImageList_AddIcon(b->il, ic); DestroyIcon(ic); }
        wl = u2w(label);
        memset(&lv, 0, sizeof lv);
        lv.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM; lv.iItem = shown; lv.pszText = wl ? wl : L"?";
        lv.iImage = img; lv.lParam = (LPARAM)i;
        SendMessageW(b->list, LVM_INSERTITEMW, 0, (LPARAM)&lv);
        free(wl); shown++;
    }
    {
        wchar_t m[128]; _snwprintf(m, 128, L"%d icon groups. Double-click an icon to copy its id; use it in a profile as 'icon <wine id> = <this id>'.", shown);
        SetWindowTextW(b->info, m);
    }
    b->loaded = 1;
}

static LRESULT CALLBACK browser_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    Browser *b = (Browser *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_CREATE: {
        wchar_t def[MAX_PATH];
        b = calloc(1, sizeof *b);
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)b);
        mk(h, L"STATIC", L"DLL / EXE / ICL file:", 0, 10, 12, 130, 18, 0, 0);
        b->edit = mk(h, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 140, 8, 380, 22, IDI_PATH, WS_EX_CLIENTEDGE);
        mk(h, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 528, 7, 70, 24, IDI_BROWSE, 0);
        mk(h, L"BUTTON", L"Load", BS_DEFPUSHBUTTON | WS_TABSTOP, 604, 7, 60, 24, IDI_LOAD, 0);
        b->list = mk(h, WC_LISTVIEWW, L"", LVS_ICON | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, 10, 40, 654, 380, IDI_LIST, WS_EX_CLIENTEDGE);
        b->info = mk(h, L"STATIC", L"Open a Wine DLL and a native Windows DLL side by side to compare icon ids.", 0, 10, 428, 654, 18, IDI_INFO, 0);
        GetSystemDirectoryW(def, MAX_PATH); wcscat(def, L"\\shell32.dll");
        SetWindowTextW(b->edit, def);
        apply_font(h);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDI_BROWSE) { if (browse_file(h, b->edit, L"Modules (*.dll;*.exe;*.icl;*.cpl;*.mui)\0*.dll;*.exe;*.icl;*.cpl;*.mui\0All files\0*.*\0", 0)) browser_load(h, b); return 0; }
        if (LOWORD(wp) == IDI_LOAD) { browser_load(h, b); return 0; }
        break;
    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)lp;
        if (b && nh->idFrom == IDI_LIST && nh->code == NM_DBLCLK) {
            int sel = ListView_GetNextItem(b->list, -1, LVNI_SELECTED);
            if (sel >= 0 && OpenClipboard(h)) {
                wchar_t txt[96]; LVITEMW lv; HGLOBAL g; wchar_t *p;
                memset(&lv, 0, sizeof lv); lv.mask = LVIF_TEXT; lv.iItem = sel; lv.pszText = txt; lv.cchTextMax = 96;
                SendMessageW(b->list, LVM_GETITEMW, 0, (LPARAM)&lv);
                g = GlobalAlloc(GMEM_MOVEABLE, (wcslen(txt) + 1) * sizeof(wchar_t));
                if (g) {
                    p = GlobalLock(g); wcscpy(p, txt); GlobalUnlock(g);
                    EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, g);
                }
                CloseClipboard();
                {   wchar_t m2[128]; _snwprintf(m2, 128, L"Copied id \"%ls\" to the clipboard.", txt); SetWindowTextW(b->info, m2); }
            }
        }
        break;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        if (b) { if (b->il) ImageList_Destroy(b->il); pe_set_free(&b->set); free(b); SetWindowLongPtrW(h, GWLP_USERDATA, 0); }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void open_browser(void)
{
    CreateWindowExW(0, L"WineSkinIcons", L"WineSkin - Icon browser", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE,
                    CW_USEDEFAULT, CW_USEDEFAULT, 690, 500, NULL, NULL, g_inst, NULL);
}

/* ------------------------------------------------------------- main window */
static void add_path_row(HWND h, const wchar_t *label, int y, int id, int bid, HWND *out)
{
    mk(h, L"STATIC", label, 0, 10, y + 3, 190, 18, 0, 0);
    *out = mk(h, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 205, y, 360, 22, id, WS_EX_CLIENTEDGE);
    mk(h, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 573, y - 1, 90, 24, bid, 0);
}

static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE: {
        wchar_t p[MAX_PATH]; LVCOLUMNW col; int y = 10;
        g_main = h;
        mk(h, L"STATIC", L"Windows style (profile):", 0, 10, y + 3, 190, 18, 0, 0);
        g_style = mk(h, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 205, y, 458, 200, IDC_STYLE, 0);
        y += 32; add_path_row(h, L"Your native Windows DLL folder:", y, IDC_NATIVE, IDC_NATIVE_B, &g_native);
        y += 28; add_path_row(h, L"Wine system32 (64-bit DLLs):", y, IDC_SYS32, IDC_SYS32_B, &g_sys32);
        y += 28; add_path_row(h, L"Wine syswow64 (32-bit DLLs):", y, IDC_WOW, IDC_WOW_B, &g_wow);
        y += 28; add_path_row(h, L"Wine runtime lib\\wine folder (opt.):", y, IDC_RUNTIME, IDC_RUNTIME_B, &g_runtime);
        y += 30;
        g_strip = mk(h, L"BUTTON", L"Skip PNG-compressed (256 px) icon sizes - safer for Wine", BS_AUTOCHECKBOX | WS_TABSTOP, 10, y, 400, 20, IDC_STRIP, 0);
        SendMessageW(g_strip, BM_SETCHECK, BST_CHECKED, 0);
        g_dry = mk(h, L"BUTTON", L"Dry run (change nothing)", BS_AUTOCHECKBOX | WS_TABSTOP, 440, y, 220, 20, IDC_DRY, 0);
        y += 26;
        g_list = mk(h, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, 10, y, 653, 150, IDC_LIST, WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(g_list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        memset(&col, 0, sizeof col); col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = L"Wine DLL"; col.cx = 150; SendMessageW(g_list, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        col.pszText = L"Native source"; col.cx = 160; SendMessageW(g_list, LVM_INSERTCOLUMNW, 1, (LPARAM)&col);
        col.pszText = L"Status"; col.cx = 320; SendMessageW(g_list, LVM_INSERTCOLUMNW, 2, (LPARAM)&col);
        y += 158;
        mk(h, L"BUTTON", L"Select all", BS_PUSHBUTTON | WS_TABSTOP, 10, y, 80, 26, IDC_ALL, 0);
        mk(h, L"BUTTON", L"None", BS_PUSHBUTTON | WS_TABSTOP, 94, y, 60, 26, IDC_NONE, 0);
        mk(h, L"BUTTON", L"Scan", BS_PUSHBUTTON | WS_TABSTOP, 160, y, 60, 26, IDC_SCAN, 0);
        mk(h, L"BUTTON", L"Apply skin", BS_DEFPUSHBUTTON | WS_TABSTOP, 226, y, 100, 26, IDC_APPLY, 0);
        mk(h, L"BUTTON", L"Restore originals", BS_PUSHBUTTON | WS_TABSTOP, 332, y, 120, 26, IDC_RESTORE, 0);
        mk(h, L"BUTTON", L"Icon browser...", BS_PUSHBUTTON | WS_TABSTOP, 458, y, 110, 26, IDC_ICONS, 0);
        mk(h, L"BUTTON", L"Registry...", BS_PUSHBUTTON | WS_TABSTOP, 574, y, 89, 26, IDC_REG, 0);
        y += 34;
        g_log = mk(h, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 10, y, 653, 120, IDC_LOG, WS_EX_CLIENTEDGE);
        apply_font(h);
        SendMessageW(g_log, EM_SETLIMITTEXT, 0x7fffffff, 0);

        GetSystemDirectoryW(p, MAX_PATH); SetWindowTextW(g_sys32, p);
        if (GetSystemWow64DirectoryW(p, MAX_PATH)) SetWindowTextW(g_wow, p);
        scan_profiles();
        if (g_nprof) {
            SendMessageW(g_style, CB_SETCURSEL, 0, 0);
            load_profile_path(g_prof_paths[0]);
        } else gui_log(NULL, "No profiles found next to the program (profiles\\*.map). Use 'Custom .map file...'.");
        gui_log(NULL, "Tip: use your OWN legal copies of the Windows DLLs. Back-ups of every patched Wine DLL go to <folder>\\.wineskin-backup.");
        do_scan();
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == IDC_STYLE && code == CBN_SELCHANGE) {
            int sel = (int)SendMessageW(g_style, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < g_nprof) load_profile_path(g_prof_paths[sel]);
            else if (sel == g_nprof) {
                HWND tmp = CreateWindowExW(0, L"EDIT", L"", 0, 0, 0, 0, 0, h, NULL, g_inst, NULL);
                if (browse_file(h, tmp, L"WineSkin profiles (*.map)\0*.map\0All files\0*.*\0", 0)) {
                    wchar_t p[MAX_PATH]; GetWindowTextW(tmp, p, MAX_PATH); load_profile_path(p);
                }
                DestroyWindow(tmp);
            }
            do_scan();
        }
        else if (id == IDC_NATIVE_B) { browse_folder(h, g_native); do_scan(); }
        else if (id == IDC_SYS32_B) { browse_folder(h, g_sys32); do_scan(); }
        else if (id == IDC_WOW_B) { browse_folder(h, g_wow); do_scan(); }
        else if (id == IDC_RUNTIME_B) { browse_folder(h, g_runtime); do_scan(); }
        else if ((id == IDC_NATIVE || id == IDC_SYS32 || id == IDC_WOW || id == IDC_RUNTIME) && code == EN_KILLFOCUS) do_scan();
        else if (id == IDC_SCAN) do_scan();
        else if (id == IDC_APPLY) do_run(0);
        else if (id == IDC_RESTORE) do_run(1);
        else if (id == IDC_ALL || id == IDC_NONE) { for (size_t i = 0; g_have_profile && i < g_profile.ntargets; i++) ListView_SetCheckState(g_list, (int)i, id == IDC_ALL); }
        else if (id == IDC_ICONS) open_browser();
        else if (id == IDC_REG) open_registry_window();
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show)
{
    WNDCLASSEXW wc; MSG msg; INITCOMMONCONTROLSEX ic; RECT r = { 0, 0, 673, 568 };
    wchar_t *slash;
    (void)prev; (void)cmd;
    g_inst = inst;
    OleInitialize(NULL);
    ic.dwSize = sizeof ic; ic.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES; InitCommonControlsEx(&ic);
    GetModuleFileNameW(NULL, g_exedir, MAX_PATH);
    slash = wcsrchr(g_exedir, L'\\'); if (slash) *slash = 0;

    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.hInstance = inst; wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.lpszClassName = L"WineSkinMain"; wc.lpfnWndProc = main_proc;
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    RegisterClassExW(&wc);
    wc.lpszClassName = L"WineSkinReg"; wc.lpfnWndProc = reg_proc; RegisterClassExW(&wc);
    wc.lpszClassName = L"WineSkinIcons"; wc.lpfnWndProc = browser_proc; RegisterClassExW(&wc);

    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    CreateWindowExW(0, L"WineSkinMain", L"WineSkin - Wine icon & shell skinner", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE,
                    CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(g_main, show);
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(GetActiveWindow(), &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (g_have_profile) profile_free(&g_profile);
    OleUninitialize();
    return (int)msg.wParam;
}
