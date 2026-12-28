// Установщик Lo Pro Аудиоклавиатуры: окно «Далее», автозапуск, ярлыки, удаление через «Приложения» Windows.
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include "miniz/miniz.h"

#define VER L"1.7"
#define NAME L"Lo Pro Аудиоклавиатура"
static HINSTANCE hi; static HWND win, prog, stat; static HFONT fUi, fBig, fHead; static double k = 1; static int page;
static wchar_t dir[MAX_PATH]; static HICON icon;
enum { ID_DIR = 10, ID_BROWSE, ID_AUTO, ID_START, ID_DESK, ID_INST, ID_RUN, ID_DONE, ID_NOTE, ID_MDIR, ID_MBROWSE };
static wchar_t mdir[MAX_PATH], mdirDef[MAX_PATH], ini[MAX_PATH];   /* папка для моделей: пишем в настройки программы */
static HWND ctl[3][16]; static int nctl[3];
static int S(int v) { return (int)(v * k + .5); }
static HWND add(int pg, const wchar_t *cls, const wchar_t *t, DWORD st, int x, int y, int w, int h, int id, HFONT f) {
    HWND c = CreateWindowExW(0, cls, t, WS_CHILD | st | (pg == 0 ? WS_VISIBLE : 0), S(x), S(y), S(w), S(h), win, (HMENU)(INT_PTR)id, hi, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)(f ? f : fUi), 0); ctl[pg][nctl[pg]++] = c; return c;
}
static void show_page(int p) { page = p; for (int g = 0; g < 3; g++) for (int i = 0; i < nctl[g]; i++) ShowWindow(ctl[g][i], g == p ? SW_SHOW : SW_HIDE); InvalidateRect(win, 0, TRUE); }

static void unshortcut(int csidl, const wchar_t *name);
static void shortcut(int csidl, const wchar_t *exe) {
    wchar_t p[MAX_PATH], lnk[MAX_PATH]; if (SHGetFolderPathW(0, csidl, 0, 0, p)) return; swprintf(lnk, MAX_PATH, L"%ls\\" NAME L".lnk", p);
    IShellLinkW *s; IPersistFile *f;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, 0, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&s))) {
        s->lpVtbl->SetPath(s, exe); s->lpVtbl->SetWorkingDirectory(s, dir); s->lpVtbl->SetDescription(s, L"Голосовой ввод"); s->lpVtbl->SetIconLocation(s, exe, 0);
        if (SUCCEEDED(s->lpVtbl->QueryInterface(s, &IID_IPersistFile, (void **)&f))) { f->lpVtbl->Save(f, lnk, TRUE); f->lpVtbl->Release(f); }
        s->lpVtbl->Release(s); }
}
static void unshortcut(int csidl, const wchar_t *name) { wchar_t p[MAX_PATH], lnk[MAX_PATH]; if (SHGetFolderPathW(0, csidl, 0, 0, p)) return; swprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", p, name); DeleteFileW(lnk); }
static void rmtree(const wchar_t *d) { wchar_t p[MAX_PATH + 2] = { 0 }; wcsncpy(p, d, MAX_PATH); SHFILEOPSTRUCTW op = { 0, FO_DELETE, p, 0, FOF_NO_UI }; SHFileOperationW(&op); }
static void mkdirs(wchar_t *p) { for (wchar_t *q = p + 3; *q; q++) if (*q == L'\\') { *q = 0; CreateDirectoryW(p, 0); *q = L'\\'; } CreateDirectoryW(p, 0); }

static int opt_auto, opt_start, opt_desk; static wchar_t err[300];
static DWORD WINAPI install(void *u) {
    (void)u; CoInitialize(0); int ok = 0;
    // закрываем работающую программу (и старую 1.0 тоже)
    // ждём, пока процесс по-настоящему завершится: иначе файл программы занят и останется старая версия
    for (int t = 0; t < 20; t++) {
        HWND o = FindWindowW(L"DiktMain", 0); if (!o) break;
        DWORD pid = 0; GetWindowThreadProcessId(o, &pid); HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, 0, pid);
        PostMessageW(o, WM_CLOSE, 0, 0);
        if (p) { if (WaitForSingleObject(p, 6000) == WAIT_TIMEOUT) { TerminateProcess(p, 0); WaitForSingleObject(p, 3000); } CloseHandle(p); } else Sleep(300);
    }
    Sleep(200);
    HRSRC r = FindResourceW(0, MAKEINTRESOURCEW(10), (LPCWSTR)RT_RCDATA); DWORD n = SizeofResource(0, r); void *d = LockResource(LoadResource(0, r));
    mz_zip_archive z; memset(&z, 0, sizeof z);
    wchar_t tmp[MAX_PATH]; wcscpy(tmp, dir); mkdirs(tmp);
    if (GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES) { wcscpy(err, L"Не получилось создать папку. Выбери другую, например внутри своей папки пользователя."); goto done; }
    if (!mz_zip_reader_init_mem(&z, d, n, 0)) { wcscpy(err, L"Установщик повреждён. Скачай его заново."); goto done; }
    mz_uint cnt = mz_zip_reader_get_num_files(&z); unsigned long long total = 0, got = 0;
    for (mz_uint i = 0; i < cnt; i++) { mz_zip_archive_file_stat st; if (mz_zip_reader_file_stat(&z, i, &st)) total += st.m_uncomp_size; }
    ok = 1;
    for (mz_uint i = 0; i < cnt && ok; i++) {
        mz_zip_archive_file_stat st; if (!mz_zip_reader_file_stat(&z, i, &st)) { ok = 0; break; }
        wchar_t rel[MAX_PATH], path[MAX_PATH]; MultiByteToWideChar(CP_UTF8, 0, st.m_filename, -1, rel, MAX_PATH);
        if (wcsstr(rel, L"..")) continue;
        for (wchar_t *p = rel; *p; p++) if (*p == L'/') *p = L'\\';
        swprintf(path, MAX_PATH, L"%ls\\%ls", dir, rel);
        if (st.m_is_directory || path[wcslen(path) - 1] == L'\\') { mkdirs(path); continue; }
        wchar_t *sl = wcsrchr(path, L'\\'); *sl = 0; mkdirs(path); *sl = L'\\';
        size_t sz; void *buf = mz_zip_reader_extract_to_heap(&z, i, &sz, 0); if (!buf) { ok = 0; break; }
        HANDLE o = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD w = 0;
        if (o == INVALID_HANDLE_VALUE) {   // файл занят: занятый файл можно переименовать, а на его место положить новый
            wchar_t old[MAX_PATH + 8]; swprintf(old, MAX_PATH + 8, L"%ls.old", path); DeleteFileW(old);
            if (MoveFileExW(path, old, MOVEFILE_REPLACE_EXISTING)) { MoveFileExW(old, 0, MOVEFILE_DELAY_UNTIL_REBOOT); o = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); } }
        if (o == INVALID_HANDLE_VALUE) { mz_free(buf); swprintf(err, 300, L"Не получилось записать файл %ls. Закрой Аудиоклавиатуру и попробуй ещё раз.", rel); ok = 0; break; }
        WriteFile(o, buf, (DWORD)sz, &w, 0); CloseHandle(o); mz_free(buf); if (w != sz) { wcscpy(err, L"Не хватило места на диске."); ok = 0; break; }
        got += sz; PostMessageW(prog, PBM_SETPOS, (WPARAM)(total ? got * 100 / total : 0), 0);
    }
    mz_zip_reader_end(&z);
    if (!ok) { if (!err[0]) wcscpy(err, L"Не получилось распаковать файлы."); goto done; }
    {
        wchar_t exe[MAX_PATH], v[MAX_PATH * 2]; swprintf(exe, MAX_PATH, L"%ls\\Diktovka.exe", dir);
        HKEY h;
        if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_WRITE, &h)) {
            if (opt_auto) { swprintf(v, MAX_PATH * 2, L"\"%ls\" --tray", exe); RegSetValueExW(h, L"Diktovka", 0, REG_SZ, (BYTE *)v, (DWORD)(wcslen(v) + 1) * 2); }
            else RegDeleteValueW(h, L"Diktovka");
            RegCloseKey(h); }
        if (!RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Diktovka", 0, 0, 0, KEY_WRITE, 0, &h, 0)) {
#define SZ(name, val) RegSetValueExW(h, name, 0, REG_SZ, (BYTE *)(val), (DWORD)(wcslen(val) + 1) * 2)
            SZ(L"DisplayName", NAME); SZ(L"DisplayVersion", VER); SZ(L"Publisher", L"Lo Pro"); SZ(L"DisplayIcon", exe); SZ(L"InstallLocation", dir);
            swprintf(v, MAX_PATH * 2, L"\"%ls\" --uninstall", exe); SZ(L"UninstallString", v);
            DWORD one = 1, size = (DWORD)(total / 1024); RegSetValueExW(h, L"NoModify", 0, REG_DWORD, (BYTE *)&one, 4); RegSetValueExW(h, L"NoRepair", 0, REG_DWORD, (BYTE *)&one, 4);
            RegSetValueExW(h, L"EstimatedSize", 0, REG_DWORD, (BYTE *)&size, 4); RegCloseKey(h); }
        unshortcut(CSIDL_PROGRAMS, L"Диктовка"); unshortcut(CSIDL_DESKTOPDIRECTORY, L"Диктовка");   // ярлыки со старым названием
        if (opt_start) shortcut(CSIDL_PROGRAMS, exe); else unshortcut(CSIDL_PROGRAMS, NAME);
        if (opt_desk) shortcut(CSIDL_DESKTOPDIRECTORY, exe); else unshortcut(CSIDL_DESKTOPDIRECTORY, NAME);
        // убираем версию 1.0, которая запускалась без установки
        wchar_t la[MAX_PATH], old[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH); swprintf(old, MAX_PATH, L"%ls\\Diktovka\\Diktovka", la);
        if (_wcsicmp(old, dir) && GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES) rmtree(old);
    }
done:
    CoUninitialize(); PostMessageW(win, WM_APP, ok, 0); return 0;
}

static LRESULT CALLBACK wp(HWND w, UINT m, WPARAM a, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT r; GetClientRect(w, &r); RECT top = { 0, 0, r.right, S(84) };
        {   // шапка в цветах значка: градиент от бирюзового к голубому
            TRIVERTEX v[2] = { { top.left, top.top, 0x0F00, 0x7600, 0x6E00, 0 }, { top.right, top.bottom, 0x2200, 0xD300, 0xEE00, 0 } };
            GRADIENT_RECT gr = { 0, 1 }; GradientFill(dc, v, 2, &gr, 1, GRADIENT_FILL_RECT_H); }
        DrawIconEx(dc, S(22), S(14), icon, S(56), S(56), 0, 0, DI_NORMAL);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255)); SelectObject(dc, fHead);
        RECT t = { S(92), S(14), r.right - S(16), S(48) }; DrawTextW(dc, page == 2 ? L"Аудиоклавиатура установлена" : L"Установка Аудиоклавиатуры " VER, -1, &t, DT_SINGLELINE | DT_VCENTER);
        SelectObject(dc, fUi); SetTextColor(dc, RGB(225, 250, 250)); RECT t2 = { S(92), S(46), r.right - S(16), S(72) };
        DrawTextW(dc, L"Говоришь, и текст печатается в любое окно", -1, &t2, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        EndPaint(w, &ps); return 0; }
    case WM_CTLCOLORSTATIC: { SetBkMode((HDC)a, TRANSPARENT); if (GetDlgCtrlID((HWND)l) == ID_NOTE) SetTextColor((HDC)a, GetSysColor(COLOR_GRAYTEXT)); return (LRESULT)GetSysColorBrush(COLOR_WINDOW); }
    case WM_COMMAND:
        if (LOWORD(a) == ID_BROWSE) {
            BROWSEINFOW bi = { w, 0, 0, L"Где установить Аудиоклавиатуру?", BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE }; PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
            if (id) { wchar_t p[MAX_PATH]; if (SHGetPathFromIDListW(id, p)) { size_t L = wcslen(p); if (L && p[L - 1] == L'\\') p[--L] = 0;
                    if (L < 9 || _wcsicmp(p + L - 9, L"\\Diktovka")) swprintf(dir, MAX_PATH, L"%ls\\Diktovka", p); else wcscpy(dir, p); SetDlgItemTextW(w, ID_DIR, dir); }
                CoTaskMemFree(id); }
            return 0; }
        if (LOWORD(a) == ID_MBROWSE) {
            BROWSEINFOW bi = { w, 0, 0, L"Где хранить модели распознавания? Каждая занимает 0,2–2 ГБ.", BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE }; PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
            if (id) { wchar_t p[MAX_PATH]; if (SHGetPathFromIDListW(id, p) && p[0]) { size_t L = wcslen(p); while (L > 3 && p[L - 1] == L'\\') p[--L] = 0; wcscpy(mdir, p); SetDlgItemTextW(w, ID_MDIR, mdir); }
                CoTaskMemFree(id); }
            return 0; }
        if (LOWORD(a) == ID_INST || (LOWORD(a) == IDOK && page == 0)) {
            { wchar_t d[MAX_PATH]; swprintf(d, MAX_PATH, L"%ls", ini); *wcsrchr(d, L'\\') = 0; CreateDirectoryW(d, 0);
              WritePrivateProfileStringW(L"main", L"modelsDir", _wcsicmp(mdir, mdirDef) ? mdir : L"", ini); }
            opt_auto = IsDlgButtonChecked(w, ID_AUTO); opt_start = IsDlgButtonChecked(w, ID_START); opt_desk = IsDlgButtonChecked(w, ID_DESK);
            show_page(1); CloseHandle(CreateThread(0, 0, install, 0, 0, 0)); return 0; }
        if (LOWORD(a) == ID_DONE || (LOWORD(a) == IDOK && page == 2)) {
            if (IsDlgButtonChecked(w, ID_RUN)) { wchar_t exe[MAX_PATH]; swprintf(exe, MAX_PATH, L"%ls\\Diktovka.exe", dir);
                STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; if (CreateProcessW(exe, 0, 0, 0, 0, 0, 0, dir, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } }
            DestroyWindow(w); return 0; }
        if (LOWORD(a) == IDCANCEL) { if (page != 1) DestroyWindow(w); return 0; }
        break;
    case WM_APP:
        if (!a) { MessageBoxW(w, err, NAME, MB_ICONERROR); show_page(0); return 0; }
        show_page(2); SetFocus(GetDlgItem(w, ID_DONE)); return 0;
    case WM_CLOSE: if (page != 1) DestroyWindow(w); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, l);
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE p, LPWSTR c, int s) {
    (void)p; (void)c; (void)s; hi = h; SetProcessDPIAware(); CoInitialize(0);
    HDC dc = GetDC(0); k = GetDeviceCaps(dc, LOGPIXELSY) / 96.0; ReleaseDC(0, dc);
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS }; InitCommonControlsEx(&icc);
    fUi = CreateFontW(-S(14), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fBig = CreateFontW(-S(16), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fHead = CreateFontW(-S(24), 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    icon = (HICON)LoadImageW(h, MAKEINTRESOURCEW(1), IMAGE_ICON, S(56), S(56), 0);
    wchar_t la[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH); swprintf(dir, MAX_PATH, L"%ls\\Programs\\Diktovka", la);
    { wchar_t ad[MAX_PATH]; GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH); swprintf(ini, MAX_PATH, L"%ls\\Diktovka\\settings.ini", ad);
      swprintf(mdirDef, MAX_PATH, L"%ls\\Diktovka\\models", la); GetPrivateProfileStringW(L"main", L"modelsDir", L"", mdir, MAX_PATH, ini); if (!mdir[0]) wcscpy(mdir, mdirDef); }
    // уже установлена? ставим туда же
    HKEY k0; if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Diktovka", 0, KEY_READ, &k0)) {
        DWORD n = sizeof dir; wchar_t d[MAX_PATH]; n = sizeof d; if (!RegQueryValueExW(k0, L"InstallLocation", 0, 0, (BYTE *)d, &n) && d[0]) wcscpy(dir, d); RegCloseKey(k0); }
    WNDCLASSW wc = { 0, wp, 0, 0, h, LoadIconW(h, MAKEINTRESOURCEW(1)), LoadCursorW(0, IDC_ARROW), GetSysColorBrush(COLOR_WINDOW), 0, L"DiktSetup" }; RegisterClassW(&wc);
    RECT r = { 0, 0, S(560), S(440) }; DWORD st = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; AdjustWindowRect(&r, st, 0);
    int W = r.right - r.left, H = r.bottom - r.top;
    win = CreateWindowExW(WS_EX_CONTROLPARENT, L"DiktSetup", L"Установка: " NAME, st, (GetSystemMetrics(SM_CXSCREEN) - W) / 2, (GetSystemMetrics(SM_CYSCREEN) - H) / 2, W, H, 0, 0, h, 0);
    /* страница 1 */
    add(0, L"STATIC", L"Куда установить", 0, 24, 104, 300, 20, -1, 0);
    add(0, L"EDIT", dir, WS_BORDER | ES_AUTOHSCROLL | ES_READONLY, 24, 128, 404, 26, ID_DIR, 0);
    add(0, L"BUTTON", L"Изменить…", WS_TABSTOP, 436, 127, 100, 28, ID_BROWSE, 0);
    add(0, L"STATIC", L"Где хранить модели распознавания (0,2–2 ГБ каждая)", 0, 24, 166, 512, 20, -1, 0);
    add(0, L"EDIT", mdir, WS_BORDER | ES_AUTOHSCROLL | ES_READONLY, 24, 190, 404, 26, ID_MDIR, 0);
    add(0, L"BUTTON", L"Изменить…", WS_TABSTOP, 436, 189, 100, 28, ID_MBROWSE, 0);
    add(0, L"BUTTON", L"Запускать вместе с Windows", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 236, 500, 24, ID_AUTO, 0);
    add(0, L"BUTTON", L"Ярлык в меню «Пуск»", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 264, 500, 24, ID_START, 0);
    add(0, L"BUTTON", L"Ярлык на рабочем столе", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 292, 500, 24, ID_DESK, 0);
    add(0, L"STATIC", L"Нужно около 160 МБ. Права администратора не нужны. Удалить можно в «Параметры → Приложения».", 0, 24, 330, 512, 44, ID_NOTE, 0);
    add(0, L"BUTTON", L"Установить", BS_DEFPUSHBUTTON | WS_TABSTOP, 320, 384, 120, 34, ID_INST, 0);
    add(0, L"BUTTON", L"Отмена", WS_TABSTOP, 448, 384, 88, 34, IDCANCEL, 0);
    CheckDlgButton(win, ID_AUTO, 1); CheckDlgButton(win, ID_START, 1);
    /* страница 2 */
    stat = add(1, L"STATIC", L"Устанавливаю… Это несколько секунд.", 0, 24, 140, 512, 24, -1, fBig);
    prog = add(1, PROGRESS_CLASSW, L"", 0, 24, 176, 512, 22, -1, 0);
    /* страница 3 */
    add(2, L"STATIC", L"Всё готово.\n\nВключай диктовку сочетанием Alt + Ё (клавиша Ё под Esc, слева от 1), говори, и текст появится там, где стоит курсор. Если так неудобно, сразу смени сочетание в настройках. "
        L"Значок с микрофоном живёт возле часов: там настройки, другая горячая клавиша и онлайн-сервисы.\n\n"
        L"Совет: в настройках, на вкладке «Распознавание», выбери качество «Лучшее: GigaAM v4». Она скачается один раз (167 МБ), сама расставит знаки и будет понимать тебя намного лучше, без интернета.",
        0, 24, 100, 512, 220, -1, 0);
    add(2, L"BUTTON", L"Запустить Аудиоклавиатуру", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 346, 300, 24, ID_RUN, 0); CheckDlgButton(win, ID_RUN, 1);
    add(2, L"BUTTON", L"Готово", BS_DEFPUSHBUTTON | WS_TABSTOP, 416, 384, 120, 34, ID_DONE, 0);
    show_page(0); ShowWindow(win, SW_SHOW); SetFocus(GetDlgItem(win, ID_INST));
    MSG msg; while (GetMessageW(&msg, 0, 0, 0)) { if (IsDialogMessageW(win, &msg)) continue; TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
