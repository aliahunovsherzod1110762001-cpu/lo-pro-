// Lo Pro Аудиоклавиатура (раньше называлась «Диктовка») — голосовой ввод для Windows.
// Микрофон слушает только пока ты диктуешь. Офлайн (Vosk) или через выбранный онлайн-сервис. Учится на исправлениях.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <wininet.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "text.h"
#include "online.h"
#include "giga.h"
#include "tiny.h"
#define TIER_TEST 4   /* тестовые модели (TinyASR): в списке качества только при включённой галочке */
#include "untar.h"
#include <commdlg.h>
#include <wtsapi32.h>
#include "miniz/miniz.h"

#define APPNAME L"Lo Pro Аудиоклавиатура"
#define SHORTNAME L"Аудиоклавиатура"
#define VERSION L"1.7"
#define WM_PARTIAL (WM_APP+1)
#define WM_FINAL   (WM_APP+2)
#define WM_STATE   (WM_APP+3)
#define WM_LEVEL   (WM_APP+4)
#define WM_TRAY    (WM_APP+5)
#define WM_DLPROG  (WM_APP+6)
#define WM_SHOWSET (WM_APP+7)
#define WM_ONERR   (WM_APP+8)
#define WM_TESTED  (WM_APP+9)
#define WM_QUITAPP (WM_APP+20)
enum { ST_IDLE, ST_LOAD, ST_LISTEN, ST_ERROR };
enum { HK_MAIN = 1, HK_FIX = 2, HK_TR = 3, HK_TRSEL = 4 };
enum { TM_TYPE = 1, TM_HOLD, TM_ANIM, TM_TIP, TM_IDLE, TM_ECO, TM_SEL, TM_SEL2, TM_SELRST, TM_WAV = 99 };

/* ---------- настройки ---------- */
typedef struct {
    int hotMod, hotVk, fixMod, fixVk, hold, autostop, mic, button, showTip, beep;
    int lang, engine, q[8], testModels, capStart, digits, spaceBefore, voiceCmds, enginePunct, unload;
    int btnX, btnY, welcomed;
} Cfg;
static Cfg cfg;
static wchar_t keys[8][300], region[64], srvUrl[512], models[8][96];
/* перевод фраз (тестовый режим): включён, куда, чем, ключи и модели по сервисам */
static int trOn, trTo, trSvc, trHotMod, trHotVk, trSelMod, trSelVk; static volatile LONG trSession;   /* trSession: эту диктовку начали сочетанием для перевода */
static int holdVk; static wchar_t trKeys[8][300], trModels[8][96];
static const int STOPS[] = { 3, 5, 10, 0 };
static const int UNLOADS[] = { 5, 10, 30, 0 };
static const wchar_t *LANGS[] = { L"Русский", L"English", L"O‘zbekcha", L"Қазақша", L"Беларуская", L"Кыргызча", L"Türkmençe", L"Тоҷикӣ" };
#define NLANG 8
static wchar_t dirExe[MAX_PATH], dirData[MAX_PATH], dirLocal[MAX_PATH], iniPath[MAX_PATH], dictPath[MAX_PATH];
static wchar_t modelsDir[MAX_PATH];   /* своя папка для моделей; пусто — %LOCALAPPDATA%\\Diktovka\\models */

static int ini_get(const wchar_t *k, int d) { return GetPrivateProfileIntW(L"main", k, d, iniPath); }
static void ini_set(const wchar_t *k, int v) { wchar_t b[16]; swprintf(b, 16, L"%d", v); WritePrivateProfileStringW(L"main", k, b, iniPath); }
static void ini_gets(const wchar_t *k, wchar_t *v, int n) { GetPrivateProfileStringW(L"main", k, L"", v, n, iniPath); }
static void ini_sets(const wchar_t *k, const wchar_t *v) { WritePrivateProfileStringW(L"main", k, v, iniPath); }
static void cfg_defaults(void) {
    cfg = (Cfg){ MOD_ALT, VK_OEM_3, MOD_CONTROL | MOD_ALT, 'Z', 0, 1, -1, 0, 1, 1,
                 0, 0, { 0, 0, 0, 0 }, 1, 1, 0, 1, 1, 1, -100000, -100000, 0 };
}
static void cfg_load(void) {
    cfg_defaults();
    cfg.hotMod = ini_get(L"hotMod", cfg.hotMod); cfg.hotVk = ini_get(L"hotVk", cfg.hotVk);
    cfg.fixMod = ini_get(L"fixMod", cfg.fixMod); cfg.fixVk = ini_get(L"fixVk", cfg.fixVk);
    cfg.hold = ini_get(L"hold", 0); cfg.autostop = ini_get(L"autostop", 1); cfg.mic = ini_get(L"mic", -1);
    cfg.button = ini_get(L"button2", 0); cfg.showTip = ini_get(L"showTip", 1); cfg.beep = ini_get(L"beep", 1);
    cfg.lang = ini_get(L"lang", 0); cfg.engine = ini_get(L"engine", 0);
    for (int i = 0; i < NLANG; i++) { wchar_t k[8]; swprintf(k, 8, L"q%d", i); cfg.q[i] = ini_get(k, i == 0 ? ini_get(L"model", 0) : i >= 4 ? 3 : 0); if (cfg.q[i] < 0 || cfg.q[i] > TIER_TEST) cfg.q[i] = 0; }
    cfg.testModels = ini_get(L"testModels", 0); if (!cfg.testModels) for (int i = 0; i < NLANG; i++) if (cfg.q[i] == TIER_TEST) cfg.q[i] = 0;
    cfg.capStart = ini_get(L"capStart", 1); cfg.digits = ini_get(L"digits", 1); cfg.spaceBefore = ini_get(L"spaceBefore", 0);
    cfg.voiceCmds = ini_get(L"voiceCmds", 1); cfg.enginePunct = ini_get(L"enginePunct", 1); cfg.unload = ini_get(L"unload", 1);
    cfg.btnX = ini_get(L"btnX", -100000); cfg.btnY = ini_get(L"btnY", -100000); cfg.welcomed = ini_get(L"welcomed2", 0);
    if (cfg.autostop < 0 || cfg.autostop > 3) cfg.autostop = 1; if (cfg.unload < 0 || cfg.unload > 3) cfg.unload = 1;
    if (cfg.lang < 0 || cfg.lang >= NLANG) cfg.lang = 0; if (cfg.engine < 0 || cfg.engine >= ONLINE_N) cfg.engine = 0;
    for (int e = 1; e < ONLINE_N; e++) { wchar_t k[16], h[1200]; swprintf(k, 16, L"key%d", e); ini_gets(k, h, 1200); key_decrypt(h, keys[e], 300);
        swprintf(k, 16, L"modelName%d", e); ini_gets(k, models[e], 96); }
    ini_gets(L"region", region, 64); ini_gets(L"server", srvUrl, 512);
    trOn = ini_get(L"trOn", 0); trTo = ini_get(L"trTo", 0); trSvc = ini_get(L"trSvc", 5);
    trHotMod = ini_get(L"trHotMod", MOD_CONTROL | MOD_ALT); trHotVk = ini_get(L"trHotVk", VK_OEM_3);   /* по умолчанию Ctrl + Alt + Ё */
    trSelMod = ini_get(L"trSelMod", MOD_CONTROL | MOD_ALT); trSelVk = ini_get(L"trSelVk", 'T');       /* перевести выделенное: Ctrl + Alt + T */
    if (trTo < 0 || trTo >= TR_LANGS_N) trTo = 0; if (trSvc < 0 || trSvc >= TR_SERVICES_N) trSvc = 0;
    for (int e = 0; e < TR_SERVICES_N; e++) { wchar_t k[16], h[1200]; swprintf(k, 16, L"trKey%d", e); ini_gets(k, h, 1200); key_decrypt(h, trKeys[e], 300);
        swprintf(k, 16, L"trModel%d", e); ini_gets(k, trModels[e], 96); }
    ini_gets(L"modelsDir", modelsDir, MAX_PATH); { size_t L = wcslen(modelsDir); while (L > 3 && modelsDir[L - 1] == L'\\') modelsDir[--L] = 0; }
}
static void cfg_save(void) {
    ini_set(L"hotMod", cfg.hotMod); ini_set(L"hotVk", cfg.hotVk); ini_set(L"fixMod", cfg.fixMod); ini_set(L"fixVk", cfg.fixVk);
    ini_set(L"hold", cfg.hold); ini_set(L"autostop", cfg.autostop); ini_set(L"mic", cfg.mic); ini_set(L"button2", cfg.button);
    ini_set(L"showTip", cfg.showTip); ini_set(L"beep", cfg.beep); ini_set(L"lang", cfg.lang); ini_set(L"engine", cfg.engine);
    for (int i = 0; i < NLANG; i++) { wchar_t k[8]; swprintf(k, 8, L"q%d", i); ini_set(k, cfg.q[i]); } ini_set(L"capStart", cfg.capStart); ini_set(L"digits", cfg.digits); ini_set(L"spaceBefore", cfg.spaceBefore);
    ini_set(L"testModels", cfg.testModels); ini_set(L"voiceCmds", cfg.voiceCmds); ini_set(L"enginePunct", cfg.enginePunct); ini_set(L"unload", cfg.unload);
    ini_set(L"btnX", cfg.btnX); ini_set(L"btnY", cfg.btnY); ini_set(L"welcomed2", cfg.welcomed);
}
static void keys_save(void) {
    for (int e = 1; e < ONLINE_N; e++) { wchar_t k[16], h[1200]; swprintf(k, 16, L"key%d", e); key_encrypt(keys[e], h, 1200); ini_sets(k, h);
        swprintf(k, 16, L"modelName%d", e); ini_sets(k, models[e]); }
    ini_sets(L"region", region); ini_sets(L"server", srvUrl);
    ini_set(L"trOn", trOn); ini_set(L"trTo", trTo); ini_set(L"trSvc", trSvc); ini_set(L"trHotMod", trHotMod); ini_set(L"trHotVk", trHotVk); ini_set(L"trSelMod", trSelMod); ini_set(L"trSelVk", trSelVk);
    for (int e = 0; e < TR_SERVICES_N; e++) { wchar_t k[16], h[1200]; swprintf(k, 16, L"trKey%d", e); key_encrypt(trKeys[e], h, 1200); ini_sets(k, h);
        swprintf(k, 16, L"trModel%d", e); ini_sets(k, trModels[e]); }
}
/* ---------- Microsoft Store (MSIX) ----------
   Из магазина программа стоит в пакете: папка программы только для чтения, а автозапуск включает Windows по задаче
   LoProAutostart из манифеста пакета (запись в Run из пакета не работает). Обычная установка этим не затрагивается. */
static int packaged;
static wchar_t pkgFamily[256];
static void pkg_detect(void) {
    LONG (WINAPI *f)(UINT32 *, PWSTR) = (void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentPackageFamilyName");
    UINT32 n = 256; if (f && f(&n, pkgFamily) == 0) packaged = 1;
    if (!packaged && GetEnvironmentVariableW(L"DIKT_FAKE_PKG", pkgFamily, 256)) packaged = 1;   /* для проверки без пакета */
}
/* Запущена в первые минуты после входа в Windows: значит, это автозапуск, и окно настроек не открываем. */
static int just_logged_on(void) {
    WTSINFOW *wi = 0; DWORD n = 0; int r = 0;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfo, (LPWSTR *)&wi, &n) && wi) {
        FILETIME now; GetSystemTimeAsFileTime(&now); ULARGE_INTEGER u; u.LowPart = now.dwLowDateTime; u.HighPart = now.dwHighDateTime;
        r = wi->LogonTime.QuadPart > 0 && u.QuadPart >= (ULONGLONG)wi->LogonTime.QuadPart && u.QuadPart - (ULONGLONG)wi->LogonTime.QuadPart < 3ULL * 60 * 10000000;
        WTSFreeMemory(wi);
    }
    return r;
}
/* Задача автозапуска пакета (Windows.ApplicationModel.StartupTask) через WinRT, без лишних библиотек.
   op: 0 — узнать, 1 — включить, 2 — выключить. Ответ: состояние задачи (0 выкл., 1 выкл. пользователем, 2 вкл.,
   3 выкл. политикой, 4 вкл. политикой) или -1, если не получилось. */
#define VT(o, i) (((void **)*(void **)(o))[i])
static void com_release(void *o) { if (o) ((ULONG (WINAPI *)(void *))VT(o, 2))(o); }
static int st_op, st_res;
static int st_wait(void *op) {   /* ждём асинхронную операцию WinRT: IAsyncInfo.Status == Completed */
    static const GUID IID_AsyncInfo = { 0x00000036, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
    void *info = 0; int ok = 0;
    if (((HRESULT (WINAPI *)(void *, REFIID, void **))VT(op, 0))(op, &IID_AsyncInfo, &info) || !info) return 0;
    for (int i = 0; i < 250; i++) { int st = 0; if (((HRESULT (WINAPI *)(void *, int *))VT(info, 7))(info, &st)) break;
        if (st == 1) { ok = 1; break; } if (st != 0) break; Sleep(20); }
    com_release(info); return ok;
}
static DWORD WINAPI st_thread(LPVOID unused) {
    (void)unused; st_res = -1;
    HMODULE cb = LoadLibraryW(L"combase.dll"); if (!cb) return 0;
    HRESULT (WINAPI *roInit)(int) = (void *)GetProcAddress(cb, "RoInitialize");
    void (WINAPI *roUninit)(void) = (void *)GetProcAddress(cb, "RoUninitialize");
    HRESULT (WINAPI *factory)(void *, REFIID, void **) = (void *)GetProcAddress(cb, "RoGetActivationFactory");
    HRESULT (WINAPI *mkStr)(LPCWSTR, UINT32, void **) = (void *)GetProcAddress(cb, "WindowsCreateString");
    HRESULT (WINAPI *delStr)(void *) = (void *)GetProcAddress(cb, "WindowsDeleteString");
    if (!roInit || !roUninit || !factory || !mkStr || !delStr) return 0;
    static const GUID IID_Statics = { 0xee5b60bd, 0xa148, 0x41a7, { 0xb2, 0x6e, 0xe8, 0xb8, 0x8a, 0x1e, 0x62, 0xf8 } };
    const wchar_t *cn = L"Windows.ApplicationModel.StartupTask", *tid = L"LoProAutostart";
    HRESULT hi = roInit(1); void *cls = 0, *id = 0, *st = 0, *op = 0, *task = 0; int state = -1;
    if (mkStr(cn, (UINT32)wcslen(cn), &cls) || mkStr(tid, (UINT32)wcslen(tid), &id)) goto out;
    if (factory(cls, &IID_Statics, &st) || !st) goto out;
    if (((HRESULT (WINAPI *)(void *, void *, void **))VT(st, 7))(st, id, &op) || !op || !st_wait(op)) goto out;     /* GetAsync */
    if (((HRESULT (WINAPI *)(void *, void **))VT(op, 8))(op, &task) || !task) goto out;                              /* GetResults */
    com_release(op); op = 0;
    if (st_op == 1) {
        if (((HRESULT (WINAPI *)(void *, void **))VT(task, 6))(task, &op) || !op || !st_wait(op)) goto out;          /* RequestEnableAsync */
        if (((HRESULT (WINAPI *)(void *, int *))VT(op, 8))(op, &state)) { state = -1; goto out; }
    } else {
        if (st_op == 2) ((HRESULT (WINAPI *)(void *))VT(task, 7))(task);                                               /* Disable */
        if (((HRESULT (WINAPI *)(void *, int *))VT(task, 8))(task, &state)) { state = -1; goto out; }                 /* State */
    }
out:
    st_res = state; com_release(op); com_release(task); com_release(st);
    if (id) delStr(id); if (cls) delStr(cls); if (SUCCEEDED(hi)) roUninit();
    return 0;
}
static int startup_task(int op) {
    st_op = op; st_res = -1; HANDLE t = CreateThread(0, 0, st_thread, 0, 0, 0); if (!t) return -1;
    DWORD r = WaitForSingleObject(t, 6000); CloseHandle(t); return r == WAIT_OBJECT_0 ? st_res : -1;
}
/* Где лежат настройки на самом деле: из пакета новые файлы в AppData Windows кладёт в личную папку пакета. */
static void data_folder(wchar_t *o) {
    wcscpy(o, dirData); if (!packaged) return;
    wchar_t la[MAX_PATH], p[MAX_PATH * 2]; GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
    swprintf(p, MAX_PATH * 2, L"%ls\\Packages\\%ls\\LocalCache\\Roaming\\Diktovka", la, pkgFamily);
    if (wcslen(p) < MAX_PATH && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) wcscpy(o, p);
}

#define RUNKEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
static int autostart_get_run(void) { HKEY k; int r = 0; if (!RegOpenKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, KEY_READ, &k)) { r = !RegQueryValueExW(k, L"Diktovka", 0, 0, 0, 0); RegCloseKey(k); } return r; }
static int autostart_get(void) { if (!packaged) return autostart_get_run(); int s = startup_task(0); return s == 2 || s == 4; }
static void autostart_set_run(int on);
static void autostart_set(int on) {
    if (!packaged) { autostart_set_run(on); return; }
    int s = startup_task(on ? 1 : 2);
    if (on && s != 2 && s != 4) {
        MessageBoxW(0, L"Windows не дала включить автозапуск отсюда: скорее всего, он выключен в Параметрах Windows. "
                       L"Сейчас откроются Параметры → Приложения → Автозагрузка, включите там «" APPNAME L"».", APPNAME, MB_ICONINFORMATION);
        ShellExecuteW(0, L"open", L"ms-settings:startupapps", 0, 0, SW_SHOWNORMAL);
    }
}
static void autostart_set_run(int on) {
    HKEY k; if (RegOpenKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, KEY_WRITE, &k)) return;
    if (on) { wchar_t p[MAX_PATH + 20], e[MAX_PATH]; GetModuleFileNameW(0, e, MAX_PATH); swprintf(p, MAX_PATH + 20, L"\"%ls\" --tray", e);
        RegSetValueExW(k, L"Diktovka", 0, REG_SZ, (BYTE *)p, (DWORD)(wcslen(p) + 1) * 2); }
    else RegDeleteValueW(k, L"Diktovka");
    RegCloseKey(k);
}
static void hk_name(int mod, int vk, wchar_t *o, int n) {
    o[0] = 0; if (!vk) { wcscpy(o, L"нет"); return; }
    if (mod & MOD_CONTROL) wcscat(o, L"Ctrl + "); if (mod & MOD_ALT) wcscat(o, L"Alt + "); if (mod & MOD_SHIFT) wcscat(o, L"Shift + "); if (mod & MOD_WIN) wcscat(o, L"Win + ");
    wchar_t k[64] = L""; UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    int ext = vk == VK_PAUSE || (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_DIVIDE || vk == VK_NUMLOCK;
    if (vk == VK_SPACE) wcscpy(k, L"Пробел"); else if (vk == VK_OEM_3) wcscpy(k, L"Ё"); else if (vk == VK_PAUSE) wcscpy(k, L"Pause");
    else if (!GetKeyNameTextW((LONG)(sc << 16 | (ext ? 1 << 24 : 0)), k, 64)) swprintf(k, 64, L"клавиша %d", vk);
    wcsncat(o, k, n - wcslen(o) - 1);
}

/* ---------- файлы ---------- */
static wchar_t *read_utf8(const wchar_t *path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFileSize(f, 0), r = 0; char *b = malloc(n + 1); ReadFile(f, b, n, &r, 0); CloseHandle(f); b[r] = 0;
    char *s = b; if (r >= 3 && (BYTE)s[0] == 0xEF && (BYTE)s[1] == 0xBB && (BYTE)s[2] == 0xBF) s += 3;
    int m = MultiByteToWideChar(CP_UTF8, 0, s, -1, 0, 0); wchar_t *w = malloc(m * 2); MultiByteToWideChar(CP_UTF8, 0, s, -1, w, m); free(b);
    for (wchar_t *p = w, *q = w;; p++) { if (*p != L'\r') *q++ = *p; if (!*p) break; }
    return w;
}
static void write_utf8(const wchar_t *path, const wchar_t *text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, 0, 0, 0, 0); char *b = malloc(n * 2 + 1), *o = b;
    WideCharToMultiByte(CP_UTF8, 0, text, -1, b + n, n, 0, 0);
    for (char *p = b + n; *p; p++) { if (*p == '\n') *o++ = '\r'; *o++ = *p; }
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (f != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(f, b, (DWORD)(o - b), &w, 0); CloseHandle(f); }
    free(b);
}
static const wchar_t *DICT_HEAD =
    L"# Личный словарь Аудиоклавиатуры.\n"
    L"# Каждая строка: что программа слышит = что написать.\n"
    L"# Например:  лол про = Lo Pro\n"
    L"# Новые строки сюда добавляются сами, когда ты исправляешь текст (Ctrl + Alt + Z).\n"
    L"# Пустая правая часть: слово будет пропускаться.\n\n";
static void dict_load(void) {
    wchar_t *t = read_utf8(dictPath);
    if (!t) { write_utf8(dictPath, DICT_HEAD); t = read_utf8(dictPath); }
    tx_rules_load(t ? t : L""); free(t);
}
static void dict_save(void) { static wchar_t b[1 << 18]; tx_rules_save(b, 1 << 18); write_utf8(dictPath, b); }
static void rmtree(const wchar_t *dir) {
    wchar_t p[MAX_PATH + 2] = { 0 }; wcsncpy(p, dir, MAX_PATH); p[wcslen(p) + 1] = 0;
    SHFILEOPSTRUCTW op = { 0, FO_DELETE, p, 0, FOF_NO_UI };
    SHFileOperationW(&op);
}

/* ---------- модели Vosk ---------- */
enum { MK_VOSK, MK_CTC, MK_TDT, MK_TINY };   /* MK_TINY: TinyASR (тестовый режим) */   // Vosk; GigaAM (CTC); Parakeet (TDT, сам ставит знаки)
typedef struct { int lang, tier, kind; const wchar_t *dir, *url, *size, *name; int rich; const wchar_t *files, *page, *tlang; } ModelInfo;   /* tlang: язык для TinyASR */
#define TIER_TEST 4   /* files: качаем по одному, без архива */
#define AC L"https://alphacephei.com/vosk/models/"
#define SO L"https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/"
/* GigaAM Multilingual v2 (Сбер, MIT, 21 язык): одна модель на узбекский и казахский, сама ставит знаки и заглавные */
#define ML2DIR L"sherpa-onnx-gigaam-multilingual-v2-e2e"
#define ML2URL L"https://huggingface.co/Gramjr/GigaAM-Multilingual-v2-sherpa-onnx/resolve/6e65549410d0638bb58e03bdb19a282a0f5de644/"
#define ML2FILES L"encoder.int8.onnx|decoder.onnx|joiner.onnx|tokens.txt"
#define ML2PAGE L"https://huggingface.co/Gramjr/GigaAM-Multilingual-v2-sherpa-onnx/tree/main"
/* TinyASR (Telegram, Apache-2.0): модель ~35 МБ на группу языков; файлы .tzf.gz + общий silero_vad.onnx.gz */
#define TA L"https://raw.githubusercontent.com/dkaraush/tinyasr/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models/"
#define TAPAGE L"https://github.com/dkaraush/tinyasr"
static const ModelInfo MODELS[] = {
    { 0, 0, MK_VOSK, L"vosk-model-small-ru-0.22", AC L"vosk-model-small-ru-0.22.zip", L"45 МБ", L"Быстрое (встроено)" },
    { 0, 1, MK_VOSK, L"vosk-model-ru-0.42", AC L"vosk-model-ru-0.42.zip", L"1,8 ГБ", L"Точное: Vosk (1,8 ГБ)" },
    { 1, 0, MK_VOSK, L"vosk-model-small-en-us-0.15", AC L"vosk-model-small-en-us-0.15.zip", L"40 МБ", L"Быстрое: Vosk (40 МБ)" },
    { 2, 0, MK_VOSK, L"vosk-model-small-uz-0.22", AC L"vosk-model-small-uz-0.22.zip", L"49 МБ", L"Быстрое: Vosk (49 МБ)" },
    { 0, 9, MK_CTC, L"sherpa-onnx-nemo-ctc-giga-am-v2-russian-2025-04-19", SO L"sherpa-onnx-nemo-ctc-giga-am-v2-russian-2025-04-19.tar.bz2", L"170 МБ", L"Очень хорошее: GigaAM v2 (170 МБ)" },
    { 1, 1, MK_VOSK, L"vosk-model-en-us-0.22-lgraph", AC L"vosk-model-en-us-0.22-lgraph.zip", L"128 МБ", L"Точное: Vosk (128 МБ)" },
    { 1, 2, MK_CTC, L"sherpa-onnx-nemo-parakeet_tdt_ctc_110m-en-36000-int8", SO L"sherpa-onnx-nemo-parakeet_tdt_ctc_110m-en-36000-int8.tar.bz2", L"105 МБ", L"Очень хорошее: Parakeet (105 МБ)", 1 },
    { 3, 0, MK_VOSK, L"vosk-model-small-kz-0.15", AC L"vosk-model-small-kz-0.15.zip", L"42 МБ", L"Быстрое: Vosk (42 МБ)" },
    { 2, 2, MK_CTC, L"sherpa-onnx-gigaam-uzbek-600m", L"https://huggingface.co/Alex13/sherpa-onnx-gigaam-uzbek-600m/resolve/b53434a0b06418831dbc1cec73d6b851054f593d/",
      L"590 МБ", L"Очень хорошее: GigaAM Uzbek (590 МБ)", 1, L"model.int8.onnx|tokens.txt", L"https://huggingface.co/Alex13/sherpa-onnx-gigaam-uzbek-600m/tree/main" },
    { 3, 1, MK_VOSK, L"vosk-model-kz-0.15", AC L"vosk-model-kz-0.15.zip", L"378 МБ", L"Точное: Vosk (378 МБ)" },
    { 0, 8, MK_CTC, L"sherpa-onnx-nemo-ctc-punct-giga-am-v3-russian-2025-12-16", SO L"sherpa-onnx-nemo-ctc-punct-giga-am-v3-russian-2025-12-16.tar.bz2", L"163 МБ",
      L"GigaAM v3, знаки ставит сама (163 МБ)", 1 },
    { 0, 2, MK_CTC, L"sherpa-onnx-nemo-ctc-giga-am-v3-russian-2025-12-16", SO L"sherpa-onnx-nemo-ctc-giga-am-v3-russian-2025-12-16.tar.bz2", L"163 МБ",
      L"Очень хорошее: GigaAM v3, знаки голосом (163 МБ)" },
    { 0, 3, MK_TDT, L"sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28", SO L"sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28.tar.bz2", L"167 МБ",
      L"Лучшее: GigaAM v4, знаки ставит сама (167 МБ)", 1 },
    { 1, 3, MK_TDT, L"sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28", SO L"sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28.tar.bz2", L"167 МБ",
      L"Лучшее: GigaAM v4 (167 МБ) — советую", 1 },
    { 2, 3, MK_TDT, ML2DIR, ML2URL, L"790 МБ", L"Лучшее: GigaAM Multilingual v2 (790 МБ)", 1, ML2FILES, ML2PAGE },
    { 3, 3, MK_TDT, ML2DIR, ML2URL, L"790 МБ", L"Лучшее: GigaAM Multilingual v2 (790 МБ) — советую", 1, ML2FILES, ML2PAGE },
    { 5, 0, MK_VOSK, L"vosk-model-small-ky-0.42", AC L"vosk-model-small-ky-0.42.zip", L"49 МБ", L"Быстрое: Vosk (49 МБ)" },
    { 5, 1, MK_VOSK, L"vosk-model-ky-0.42", AC L"vosk-model-ky-0.42.zip", L"1,1 ГБ", L"Точное: Vosk (1,1 ГБ)" },
    { 7, 0, MK_VOSK, L"vosk-model-small-tg-0.22", AC L"vosk-model-small-tg-0.22.zip", L"50 МБ", L"Быстрое: Vosk (50 МБ)" },
    { 7, 1, MK_VOSK, L"vosk-model-tg-0.22", AC L"vosk-model-tg-0.22.zip", L"327 МБ", L"Точное: Vosk (327 МБ)" },
    { 4, 3, MK_TDT, ML2DIR, ML2URL, L"790 МБ", L"Лучшее: GigaAM Multilingual v2 (790 МБ)", 1, ML2FILES, ML2PAGE },
    { 5, 3, MK_TDT, ML2DIR, ML2URL, L"790 МБ", L"Лучшее: GigaAM Multilingual v2 (790 МБ) — советую", 1, ML2FILES, ML2PAGE },
    { 6, 3, MK_TDT, ML2DIR, ML2URL, L"790 МБ", L"Лучшее: GigaAM Multilingual v2 (790 МБ)", 1, ML2FILES, ML2PAGE },
    { 7, 3, MK_TDT, ML2DIR, ML2URL, L"790 МБ", L"Лучшее: GigaAM Multilingual v2 (790 МБ) — советую", 1, ML2FILES, ML2PAGE },
    { 0, TIER_TEST, MK_TINY, L"tinyasr-en-ru-uk", TA L"en-ru-uk.tzf.gz", L"34 МБ", L"Тест: TinyASR от Telegram (34 МБ)", 1, NULL, TAPAGE, L"ru" },
    { 1, TIER_TEST, MK_TINY, L"tinyasr-en-ru-uk", TA L"en-ru-uk.tzf.gz", L"34 МБ", L"Тест: TinyASR от Telegram (34 МБ)", 1, NULL, TAPAGE, L"en" },
    { 2, TIER_TEST, MK_TINY, L"tinyasr-uz", TA L"uz.tzf.gz", L"35 МБ", L"Тест: TinyASR от Telegram (35 МБ)", 1, NULL, TAPAGE, L"uz-Latin-Russian" },
    { 3, TIER_TEST, MK_TINY, L"tinyasr-kk-ky", TA L"kk-ky.tzf.gz", L"38 МБ", L"Тест: TinyASR от Telegram (38 МБ)", 1, NULL, TAPAGE, L"kk" },
    { 4, TIER_TEST, MK_TINY, L"tinyasr-be", TA L"be.tzf.gz", L"37 МБ", L"Тест: TinyASR от Telegram (37 МБ)", 1, NULL, TAPAGE, L"be" },
    { 5, TIER_TEST, MK_TINY, L"tinyasr-kk-ky", TA L"kk-ky.tzf.gz", L"38 МБ", L"Тест: TinyASR от Telegram (38 МБ)", 1, NULL, TAPAGE, L"ky" },
    { 6, TIER_TEST, MK_TINY, L"tinyasr-tk", TA L"tk.tzf.gz", L"37 МБ", L"Тест: TinyASR от Telegram (37 МБ)", 1, NULL, TAPAGE, L"tk" },
    { 7, TIER_TEST, MK_TINY, L"tinyasr-tg", TA L"tg.tzf.gz", L"37 МБ", L"Тест: TinyASR от Telegram (37 МБ)", 1, NULL, TAPAGE, L"tg" },
};
#define M_GIGA2 4    /* GigaAM v2: больше не предлагаем, но если уже скачана, работает вместо v3 без знаков, пока та не скачана */
#define M_GIGA3 11
#define M_GIGA3P 10   /* GigaAM v3 со знаками: работает вместо v4, пока та не скачана */
#define M_GIGA4 12
#define M_UZ600 8     /* GigaAM Uzbek: работает вместо Multilingual v2, пока та не скачана */
#define M_ML2UZ 14
#define NMODELS (int)(sizeof MODELS / sizeof *MODELS)
static void models_root(wchar_t *out) { if (modelsDir[0]) wcscpy(out, modelsDir); else swprintf(out, MAX_PATH, L"%ls\\models", dirLocal); }
static int model_files_in(int i, const wchar_t *d) {
    wchar_t f[MAX_PATH];
    if (MODELS[i].kind == MK_TINY) { swprintf(f, MAX_PATH, L"%ls\\silero_vad.onnx", d); if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) return 0; swprintf(f, MAX_PATH, L"%ls\\model.tzf", d); return GetFileAttributesW(f) != INVALID_FILE_ATTRIBUTES; }
    swprintf(f, MAX_PATH, MODELS[i].kind == MK_CTC ? L"%ls\\model.int8.onnx" : MODELS[i].kind == MK_TDT ? L"%ls\\encoder.int8.onnx" : L"%ls\\am\\final.mdl", d);
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) return 0;
    if (MODELS[i].files) {   // модель из отдельных файлов: нужны все (без tokens.txt она не запустится)
        wchar_t list[256]; wcsncpy(list, MODELS[i].files, 255); list[255] = 0;
        for (wchar_t *x = list, *nx; x && *x; x = nx) { nx = wcschr(x, L'|'); if (nx) *nx++ = 0;
            swprintf(f, MAX_PATH, L"%ls\\%ls", d, x); if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) return 0; } }
    return 1;
}
static void model_dir(int i, wchar_t *out) {
    if (i == 0) { swprintf(out, MAX_PATH, L"%ls\\model-small", dirExe); wchar_t f[MAX_PATH]; swprintf(f, MAX_PATH, L"%ls\\am\\final.mdl", out);
        if (GetFileAttributesW(f) != INVALID_FILE_ATTRIBUTES) return; }
    wchar_t r[MAX_PATH]; models_root(r); swprintf(out, MAX_PATH, L"%ls\\%ls", r, MODELS[i].dir);
    if (modelsDir[0] && !model_files_in(i, out)) {   // уже скачанная в прежнюю папку тоже годится
        wchar_t o[MAX_PATH]; swprintf(o, MAX_PATH, L"%ls\\models\\%ls", dirLocal, MODELS[i].dir); if (model_files_in(i, o)) wcscpy(out, o); }
}
static int model_ok(int i) { if (i < 0) return 0; wchar_t d[MAX_PATH]; model_dir(i, d); return model_files_in(i, d); }
static int model_find(int lang, int tier) { for (int i = 0; i < NMODELS; i++) if (MODELS[i].lang == lang && MODELS[i].tier == tier) return i; return -1; }
static int model_for_lang(int lang, int q) { int i = model_find(lang, q); for (int t = 0; t < 4 && i < 0; t++) i = model_find(lang, t); return i; }   /* у белорусского и туркменского нет быстрой модели */
static int cur_model(void) { return model_for_lang(cfg.lang, cfg.q[cfg.lang]); }

/* ---------- распознавание ---------- */
typedef void *(*fModelNew)(const char *); typedef void (*fFree)(void *);
typedef void *(*fRecNew)(void *, float); typedef int (*fAccept)(void *, const char *, int);
typedef const char *(*fRes)(void *); typedef void (*fLog)(int);
static fModelNew vModelNew; static fFree vModelFree, vRecFree; static fRecNew vRecNew; static fAccept vAccept;
static fRes vResult, vPartial, vFinal; static fLog vLog;
static void *model; static int modelIdx = -1; static DWORD lastUse;
/* Вернуть Windows память, которая больше не нужна (после выгрузки модели). На скорость не влияет. */
static void mem_trim(void) { HeapCompact(GetProcessHeap(), 0); _heapmin(); SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1); }
static int unloadTestSec;   // только для проверки: DIKT_UNLOAD_SEC
/* Пока программа ждёт, Windows может считать её фоновой: «режим эффективности» и низкий приоритет памяти.
   Как только нажата горячая клавиша, всё возвращается к обычной скорости. */
static void eco(int on) {
    static int cur = -1; if (cur == on) return; cur = on;
    typedef BOOL (WINAPI *F)(HANDLE, int, void *, DWORD); static F f; if (!f) f = (F)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation"); if (!f) return;
    struct { ULONG ver, mask, state; } pt = { 1, 1, on ? 1u : 0u }; f(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &pt, sizeof pt);
    ULONG mp = on ? 4 : 5; f(GetCurrentProcess(), 0 /* ProcessMemoryPriority */, &mp, sizeof mp);
}
static volatile LONG wantListen, engineBusy, pending; static HANDLE evWake; static HWND hMain;
static const wchar_t *wavTest; static FILE *dbg;
static void logf_(const char *f, ...) { if (!dbg) return; va_list a; va_start(a, f); vfprintf(dbg, f, a); va_end(a); fputc('\n', dbg); fflush(dbg); }

static int vosk_load(void) {
    wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\libvosk.dll", dirExe);
    SetDllDirectoryW(dirExe);
    HMODULE m = LoadLibraryExW(p, 0, LOAD_WITH_ALTERED_SEARCH_PATH); if (!m) return 0;
    vModelNew = (fModelNew)GetProcAddress(m, "vosk_model_new"); vModelFree = (fFree)GetProcAddress(m, "vosk_model_free");
    vRecNew = (fRecNew)GetProcAddress(m, "vosk_recognizer_new"); vRecFree = (fFree)GetProcAddress(m, "vosk_recognizer_free");
    vAccept = (fAccept)GetProcAddress(m, "vosk_recognizer_accept_waveform"); vResult = (fRes)GetProcAddress(m, "vosk_recognizer_result");
    vPartial = (fRes)GetProcAddress(m, "vosk_recognizer_partial_result"); vFinal = (fRes)GetProcAddress(m, "vosk_recognizer_final_result");
    vLog = (fLog)GetProcAddress(m, "vosk_set_log_level");
    if (!vModelNew || !vRecNew || !vAccept || !vFinal) return 0;
    if (vLog) vLog(-1);
    return 1;
}
static char *ansi_path(const wchar_t *p) {
    wchar_t s[MAX_PATH]; if (!GetShortPathNameW(p, s, MAX_PATH)) wcscpy(s, p);
    static char a[MAX_PATH * 2]; WideCharToMultiByte(CP_ACP, 0, s, -1, a, sizeof a, 0, 0); return a;
}
static wchar_t *json_text(const char *js, const char *key) {
    char k[32]; snprintf(k, 32, "\"%s\"", key); const char *p = js ? strstr(js, k) : 0; if (!p) return NULL;
    p = strchr(p + strlen(k), '"'); if (!p) return NULL; p++;
    char b[4096]; int n = 0;
    while (*p && *p != '"' && n < 4000) { if (*p == '\\' && p[1]) p++; b[n++] = *p++; }
    b[n] = 0; while (n && b[n - 1] == ' ') b[--n] = 0;
    int m = MultiByteToWideChar(CP_UTF8, 0, b, -1, 0, 0); wchar_t *w = malloc(m * 2); MultiByteToWideChar(CP_UTF8, 0, b, -1, w, m); return w;
}
static void post_text(UINT msg, WPARAM wp, wchar_t *w) { if (w && *w) PostMessageW(hMain, msg, wp, (LPARAM)w); else free(w); }
static void post_err(const wchar_t *s) { PostMessageW(hMain, WM_STATE, ST_ERROR, (LPARAM)_wcsdup(s)); }

/* очередь фраз для онлайн-сервиса: по одной, чтобы текст шёл по порядку */
typedef struct Job { short *pcm; int n; wchar_t *fallback; int session, engine, midx; struct Job *next; } Job;
static Job *jobHead, *jobTail; static CRITICAL_SECTION jobLock; static HANDLE evJob; static volatile LONG session, errShown;
static int jobModel = -1;
static void job_add(short *pcm, int n, wchar_t *fallback, int engine) {
    Job *j = calloc(1, sizeof *j); j->pcm = malloc(n * 2); memcpy(j->pcm, pcm, n * 2); j->n = n; j->fallback = fallback; j->session = session; j->engine = engine; j->midx = jobModel;
    EnterCriticalSection(&jobLock); if (jobTail) jobTail->next = j; else jobHead = j; jobTail = j; LeaveCriticalSection(&jobLock);
    InterlockedIncrement(&pending); SetEvent(evJob);
}
static void *giga; static DWORD gigaUse; static int gigaIdx = -1, gigaTiny;   /* giga: открытая модель sherpa-onnx или TinyASR (gigaTiny) */
static void eng_close(void) { if (!giga) return; if (gigaTiny) tiny_close(giga); else giga_close(giga); giga = NULL; gigaIdx = -1; }
static volatile LONG dropModels;   /* просьба выгрузить модели: их папку переносят */
/* Сколько потоков дать модели: все ядра, но не больше 6 (поток распознавания идёт с пониженным приоритетом,
   поэтому остальным программам это почти не мешает, а фраза распознаётся заметно быстрее) */
static int eng_threads(void) {
    SYSTEM_INFO si; GetSystemInfo(&si); int nc = (int)si.dwNumberOfProcessors, th = nc <= 4 ? nc : nc - 2;
    if (th < 1) th = 1; if (th > 6) th = 6; { wchar_t e[8]; if (GetEnvironmentVariableW(L"DIKT_THREADS", e, 8)) th = _wtoi(e); }
    return th;
}
static void eng_open(int midx) {
    wchar_t d[MAX_PATH]; model_dir(midx, d); int th = eng_threads();
    DWORD t0 = GetTickCount(); gigaTiny = MODELS[midx].kind == MK_TINY; wchar_t te[300] = L"";
    giga = gigaTiny ? tiny_open(d, MODELS[midx].tlang, th, te, 300) : giga_lib(dirExe) ? giga_open(d, th, MODELS[midx].kind == MK_TDT) : NULL;
    gigaIdx = midx; gigaUse = GetTickCount(); if (te[0]) logf_("tinyasr: %ls", te); logf_("local open %d %p %lu ms (%d потоков)", midx, giga, GetTickCount() - t0, th);
}
static volatile LONG warmIdx = -1;   /* модель, которую надо загрузить заранее: пока ты говоришь первую фразу */
static DWORD WINAPI online_worker(void *u) {
    (void)u; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        DWORD wr = WaitForSingleObject(evJob, 60000);
        if (dropModels && giga) eng_close();
        { LONG w = InterlockedExchange(&warmIdx, -1); if (w >= 0 && !dropModels && (!giga || gigaIdx != w)) { if (giga) eng_close(); eng_open(w); } }
        if (wr == WAIT_TIMEOUT) {   // GigaAM выгружаем из памяти, если долго не нужен
            int mins = UNLOADS[cfg.unload]; DWORD lim = unloadTestSec ? (DWORD)unloadTestSec * 1000 : (DWORD)mins * 60000; if (giga && mins && GetTickCount() - gigaUse > lim) { eng_close(); if (!model) mem_trim(); }
            continue; }
        for (;;) {
            EnterCriticalSection(&jobLock); Job *j = jobHead; if (j) { jobHead = j->next; if (!jobHead) jobTail = NULL; } LeaveCriticalSection(&jobLock);
            if (!j) break;
            int e = j->engine; wchar_t *text = NULL, err[400] = L"";
            if (e < 0) {
                if (giga && gigaIdx != j->midx) eng_close();
                if (!giga) eng_open(j->midx);
                if (giga) { DWORD t0 = GetTickCount(); text = gigaTiny ? tiny_run(giga, j->pcm, j->n) : giga_run(giga, j->pcm, j->n); logf_("giga %d samples in %lu ms", j->n, GetTickCount() - t0); gigaUse = GetTickCount(); }
                if (text) { post_text(WM_FINAL, MODELS[j->midx].rich, text);   /* английский Parakeet сам ставит знаки */ free(j->fallback); }
                else { if (!InterlockedExchange(&errShown, 1)) PostMessageW(hMain, WM_ONERR, 1, (LPARAM)_wcsdup(L"Модель не запустилась: скачай её ещё раз в настройках")); post_text(WM_FINAL, 0, j->fallback); }
            } else {
                OnlineCfg oc = { keys[e], region, srvUrl, models[e], cfg.lang };
                if (online_recognize(e, j->pcm, j->n, &oc, &text, err, 400)) { post_text(WM_FINAL, 1, text); free(j->fallback); }
                else {
                    if (!InterlockedExchange(&errShown, 1)) PostMessageW(hMain, WM_ONERR, 0, (LPARAM)_wcsdup(err));
                    post_text(WM_FINAL, 0, j->fallback);   // нет связи: пишем то, что услышали на компьютере
                }
            }
            free(j->pcm); free(j);
            if (!InterlockedDecrement(&pending)) PostMessageW(hMain, WM_STATE, ST_IDLE, 1);
        }
    }
    return 0;
}

#define NBUF 80
#define BUFB 3200
#define PHMAX (16000 * 58)
static void listen_session(void) {
    HWAVEIN wi = 0; static WAVEHDR h[NBUF]; static char data[NBUF][BUFB]; HANDLE ev = CreateEventW(0, 0, 0, 0);
    static short ph[PHMAX]; int phn = 0;
    int online = cfg.engine > 0, jobEngine = cfg.engine, fast = model_find(cfg.lang, 0), want = cur_model();
    if (!model_ok(want)) want = want == M_GIGA3 && model_ok(M_GIGA2) ? M_GIGA2 : want == M_GIGA4 && model_ok(M_GIGA3P) ? M_GIGA3P : want == M_ML2UZ && model_ok(M_UZ600) ? M_UZ600 : fast;   // выбранная ещё не скачана: пока GigaAM v2 или быстрая
    if (want < 0 || !model_ok(want)) {   // у языка нет быстрой модели, а выбранная ещё не скачана
        if (!online) { post_err(L"Для этого языка нужно скачать модель: Настройки → Распознавание → «Скачать». Или выбери онлайн-сервис."); wantListen = 0; CloseHandle(ev); return; }
        want = 0; }
    if (online) want = model_ok(fast) ? fast : 0;                           // онлайн: Vosk только слушает, где кончаются фразы
    else if (MODELS[want].kind != MK_VOSK) {                                // GigaAM / Parakeet пишут фразы, Vosk слушает паузы
        if (MODELS[want].kind == MK_TINY || giga_lib(dirExe)) { online = 1; jobEngine = -1; jobModel = want;
            if (!giga || gigaIdx != want) { InterlockedExchange(&warmIdx, want); SetEvent(evJob); } }   /* грузим модель, пока ты говоришь */ want = model_ok(fast) ? fast : 0; }
    if (!model_ok(want)) {
        if (!online) { post_err(L"Для этого языка нужно скачать модель: Настройки → Распознавание → «Скачать». Или выбери онлайн-сервис."); wantListen = 0; CloseHandle(ev); return; }
        want = 0;   // онлайн: русская модель нужна только чтобы понять, где кончилась фраза
    }
    int sameLang = MODELS[want].lang == cfg.lang;
    if (!online && !sameLang) { post_err(L"Для этого языка нужно скачать модель: Настройки → Распознавание → «Скачать»."); wantListen = 0; CloseHandle(ev); return; }
    int limit = cfg.engine == 4 ? 16000 * 29 : cfg.engine == 3 ? 16000 * 55 : PHMAX;
    HANDLE wav = INVALID_HANDLE_VALUE;
    if (wavTest) { wav = CreateFileW(wavTest, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); SetFilePointer(wav, 44, 0, FILE_BEGIN); }
    else {
        WAVEFORMATEX f = { WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0 };
        UINT dev = cfg.mic < 0 || cfg.mic >= (int)waveInGetNumDevs() ? WAVE_MAPPER : (UINT)cfg.mic;
        if (waveInOpen(&wi, dev, &f, (DWORD_PTR)ev, 0, CALLBACK_EVENT)) {
            post_err(L"Микрофон не найден или занят. Проверь, что он подключён и что в параметрах Windows (Конфиденциальность → Микрофон) разрешён доступ классическим приложениям.");
            wantListen = 0; CloseHandle(ev); return;
        }
        for (int i = 0; i < NBUF; i++) { h[i] = (WAVEHDR){ data[i], BUFB }; waveInPrepareHeader(wi, &h[i], sizeof h[i]); waveInAddBuffer(wi, &h[i], sizeof h[i]); }
        waveInStart(wi);
    }
    if (!model || modelIdx != want) {
        PostMessageW(hMain, WM_STATE, ST_LOAD, 0);
        if (model) { vModelFree(model); model = 0; }
        wchar_t d[MAX_PATH]; model_dir(want, d);
        DWORD t0 = GetTickCount(); model = vModelNew(ansi_path(d)); modelIdx = model ? want : -1;
        logf_("model %d %p in %lu ms", want, model, GetTickCount() - t0);
        if (!model) post_err(L"Не получилось загрузить модель речи. Переустанови Аудиоклавиатуру.");
    }
    void *rec = model ? vRecNew(model, 16000.0f) : 0;
    if (rec) PostMessageW(hMain, WM_STATE, ST_LISTEN, 0); else wantListen = 0;
    DWORD start = GetTickCount(), lastSpeech = start; int idx = 0; char *lastP = NULL;
#define PHRASE(t) do { wchar_t *_t = (t); if (online) { if (_t && *_t && phn > 4800) job_add(ph, phn, sameLang ? _t : (free(_t), (wchar_t *)NULL), jobEngine); else free(_t); phn = 0; } \
                       else post_text(WM_FINAL, 0, _t); } while (0)
    while (wantListen) {
        int len = 0; char *buf = data[0];
        if (wav != INVALID_HANDLE_VALUE) { DWORD r = 0; ReadFile(wav, data[0], BUFB, &r, 0); len = r; Sleep(100); if (!r) { if (GetTickCount() - lastSpeech > 1500) { wantListen = 0; break; } continue; } }
        else {
            if (!(h[idx].dwFlags & WHDR_DONE)) { WaitForSingleObject(ev, 200); if (!(h[idx].dwFlags & WHDR_DONE)) goto check; }
            buf = h[idx].lpData; len = h[idx].dwBytesRecorded;
        }
        {
            double e = 0; short *s = (short *)buf; for (int i = 0; i < len / 2; i++) e += (double)s[i] * s[i];
            int lv = len ? (int)fmin(100, sqrt(e / (len / 2)) / 32768.0 * 600) : 0; PostMessageW(hMain, WM_LEVEL, lv, 0);
            if (online && phn + len / 2 <= PHMAX) { memcpy(ph + phn, buf, len); phn += len / 2; }
            if (vAccept(rec, buf, len)) { wchar_t *t = json_text(vResult(rec), "text"); if (t && *t) lastSpeech = GetTickCount(); PHRASE(t); free(lastP); lastP = NULL; }
            else {
                const char *p = vPartial(rec);
                if (!lastP || strcmp(p, lastP)) { free(lastP); lastP = _strdup(p); wchar_t *t = json_text(p, "partial"); if (t && *t) lastSpeech = GetTickCount();
                    if (sameLang) post_text(WM_PARTIAL, 0, t); else { free(t); PostMessageW(hMain, WM_PARTIAL, 0, (LPARAM)_wcsdup(L"Слушаю…")); } }
                if (online && phn >= limit) { PHRASE(json_text(vFinal(rec), "text")); free(lastP); lastP = NULL; }   // длинная фраза: отправляем кусок
            }
        }
        if (wav == INVALID_HANDLE_VALUE) { waveInAddBuffer(wi, &h[idx], sizeof h[idx]); idx = (idx + 1) % NBUF; }
    check:
        if (STOPS[cfg.autostop] && !cfg.hold && GetTickCount() - lastSpeech > (DWORD)STOPS[cfg.autostop] * 1000 + (lastSpeech == start ? 4000 : 0)) wantListen = 0;
    }
    if (wi) {
        waveInStop(wi); waveInReset(wi);
        for (int k = 0; k < NBUF; k++) { WAVEHDR *x = &h[(idx + k) % NBUF]; if (rec && (x->dwFlags & WHDR_DONE) && x->dwBytesRecorded) {
            vAccept(rec, x->lpData, x->dwBytesRecorded); if (online && phn + (int)x->dwBytesRecorded / 2 <= PHMAX) { memcpy(ph + phn, x->lpData, x->dwBytesRecorded); phn += x->dwBytesRecorded / 2; } } }
        for (int i = 0; i < NBUF; i++) waveInUnprepareHeader(wi, &h[i], sizeof h[i]);
        waveInClose(wi);
    }
    if (wav != INVALID_HANDLE_VALUE) CloseHandle(wav);
    if (rec) { PHRASE(json_text(vFinal(rec), "text")); vRecFree(rec); }
    free(lastP); CloseHandle(ev); lastUse = GetTickCount();
    PostMessageW(hMain, WM_STATE, ST_IDLE, 0);
}
static DWORD WINAPI engine(void *u) {
    (void)u; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);   // процесс и так ниже обычного
    for (;;) {
        static int trimmed;
        WaitForSingleObject(evWake, unloadTestSec ? 1000 : 60000);
        if (dropModels && model && !wantListen) { vModelFree(model); model = 0; modelIdx = -1; }
        if (wantListen) { engineBusy = 1; trimmed = 0; listen_session(); engineBusy = 0; continue; }
        int mins = UNLOADS[cfg.unload]; if (modelIdx == 1 && mins && mins < 30) mins = 30;   // большую модель грузить долго
        DWORD lim = unloadTestSec ? (DWORD)unloadTestSec * 1000 : (DWORD)mins * 60000;
        if (model && !wantListen && mins && GetTickCount() - lastUse > lim) { vModelFree(model); model = 0; modelIdx = -1; logf_("model unloaded"); }
        if (!model && !giga && !trimmed) { mem_trim(); trimmed = 1; logf_("trim"); }
    }
    return 0;
}

/* ---------- печать в чужое окно ---------- */
static wchar_t queue[1 << 14]; static int qn; static DWORD qSince;
static HWND lastTarget; static DWORD lastTypeTick; static wchar_t lastTyped[4096], lastShown[4096]; static int lastLen;
static TxState tst;
static int mods_down(void) { int v[] = { VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN }; for (int i = 0; i < 5; i++) if (GetAsyncKeyState(v[i]) & 0x8000) return 1; return 0; }
static void key(INPUT *in, int *n, WORD vk, int up) { in[*n] = (INPUT){ INPUT_KEYBOARD }; in[*n].ki.wVk = vk; in[*n].ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; (*n)++; }
static void send_text(const wchar_t *s, int len) {
    static INPUT in[4096]; int n = 0;
    for (int i = 0; i < len; i++) {
        wchar_t c = s[i];
        if (n > 4080) { SendInput(n, in, sizeof(INPUT)); n = 0; }
        if (c == L'\n') { key(in, &n, VK_SHIFT, 0); key(in, &n, VK_RETURN, 0); key(in, &n, VK_RETURN, 1); key(in, &n, VK_SHIFT, 1); }
        else if (c == K_ENTER) { key(in, &n, VK_RETURN, 0); key(in, &n, VK_RETURN, 1); }
        else if (c == K_BACK) { key(in, &n, VK_BACK, 0); key(in, &n, VK_BACK, 1); }
        else if (c == K_DELWORD) { key(in, &n, VK_CONTROL, 0); key(in, &n, VK_SHIFT, 0); key(in, &n, VK_LEFT, 0); key(in, &n, VK_LEFT, 1);
            key(in, &n, VK_SHIFT, 1); key(in, &n, VK_CONTROL, 1); key(in, &n, VK_BACK, 0); key(in, &n, VK_BACK, 1); }
        else for (int u = 0; u < 2; u++) { in[n] = (INPUT){ INPUT_KEYBOARD }; in[n].ki.wScan = c; in[n].ki.dwFlags = KEYEVENTF_UNICODE | (u ? KEYEVENTF_KEYUP : 0); n++; }
    }
    if (n) { UINT r = SendInput(n, in, sizeof(INPUT)); logf_("SendInput %u/%d", r, n); }
}
static int is_elevated(HANDLE proc) {
    HANDLE t; TOKEN_ELEVATION e; DWORD n; int r = 0;
    if (!OpenProcessToken(proc, TOKEN_QUERY, &t)) return -1;
    if (GetTokenInformation(t, TokenElevation, &e, sizeof e, &n)) r = e.TokenIsElevated; CloseHandle(t); return r;
}
static int target_blocked(HWND w) {
    if (is_elevated(GetCurrentProcess()) == 1) return 0;
    DWORD pid; GetWindowThreadProcessId(w, &pid); HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, 0, pid); if (!p) return 1;
    int r = is_elevated(p); CloseHandle(p); return r != 0;
}
static void clip_set(const wchar_t *s) {
    if (!OpenClipboard(hMain)) return; EmptyClipboard(); size_t n = (wcslen(s) + 1) * 2; HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n);
    memcpy(GlobalLock(g), s, n); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); CloseClipboard();
}

/* ---------- звуковой сигнал ---------- */
static char *toneOn, *toneOff;
static char *make_tone(float f0, float f1) {
    int n = 16000 * 12 / 100; char *w = malloc(44 + n * 2); int hd[] = { 0x46464952, 36 + n * 2, 0x45564157, 0x20746d66, 16, 0x00010001, 16000, 32000, 0x00100002, 0x61746164, n * 2 };
    memcpy(w, hd, 44); short *s = (short *)(w + 44); double ph = 0;
    for (int i = 0; i < n; i++) { double t = (double)i / n, f = f0 + (f1 - f0) * t, a = sin(3.14159 * t); ph += 2 * 3.14159 * f / 16000; s[i] = (short)(a * a * 5000 * sin(ph)); }
    return w;
}
static void beep(int on) { if (cfg.beep && !wavTest) PlaySoundW((LPCWSTR)(on ? toneOn : toneOff), 0, SND_MEMORY | SND_ASYNC | SND_NODEFAULT); }

/* ---------- окна ---------- */
static HINSTANCE hInst; static HWND hBtn, hTip, hSet, hDict, hFix; static double dpi = 1; static HFONT fUi, fTip, fHead;
static int state = ST_IDLE, level, holdStart; static float glow; static DWORD stateTick;
static wchar_t tipText[2048]; static DWORD tipUntil; static NOTIFYICONDATAW nid; static UINT msgTaskbar;
static HICON icoIdle, icoRec, icoLoad;
static void tip(const wchar_t *s, int ms);
static int S(int v) { return (int)(v * dpi + .5); }

static float sd_capsule(float x, float y, float ax, float ay, float bx, float by, float r) {
    float px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay; float t = (px * dx + py * dy) / (dx * dx + dy * dy); if (t < 0) t = 0; if (t > 1) t = 1;
    return hypotf(px - dx * t, py - dy * t) - r;
}
static float cov(float d) { d = .5f - d; return d < 0 ? 0 : d > 1 ? 1 : d; }
static void render_mic(DWORD *px, int W, int H, float cx, float cy, float R, int st, float lv, int ring) {
    DWORD bg = st == ST_LISTEN ? 0xE5394F : st == ST_LOAD ? 0xD08A1C : st == ST_ERROR ? 0x6C6878 : 0x138E9A;   // фирменные цвета значка
    float br = (bg >> 16 & 255) / 255.f, bgc = (bg >> 8 & 255) / 255.f, bb = (bg & 255) / 255.f;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float fx = x + .5f, fy = y + .5f, d = hypotf(fx - cx, fy - cy);
        float a = 0, r = 0, g = 0, b = 0;
        if (ring) {
            float rr = R + 2 + lv * R * .45f, ca = cov(fabsf(d - rr) - 1.6f) * (.35f + .5f * lv) * (st == ST_LISTEN);
            float sh = cov(d - R - 1.5f) * .35f;
            a = ca + sh * (1 - ca); r = ca * .96f; g = ca * .35f; b = ca * .42f;
        }
        float c = cov(d - R) * .96f;
        r = r * (1 - c) + br * c; g = g * (1 - c) + bgc * c; b = b * (1 - c) + bb * c; a = a * (1 - c) + c;
        float s = R / 24.f, ux = fx - cx, uy = fy - cy;
        float m = sd_capsule(ux, uy, 0, -8 * s, 0, 1 * s, 5.2f * s);
        float arc = fabsf(hypotf(ux, uy + 1.5f * s) - 9.5f * s) - 1.25f * s; if (uy + 1.5f * s < 0) arc = 99;
        float stem = sd_capsule(ux, uy, 0, 8 * s, 0, 12.5f * s, 1.25f * s), base = sd_capsule(ux, uy, -5 * s, 12.8f * s, 5 * s, 12.8f * s, 1.25f * s);
        float ic = fmaxf(fmaxf(cov(m), cov(arc)), fmaxf(cov(stem), cov(base))) * c;
        r = r * (1 - ic) + ic; g = g * (1 - ic) + ic; b = b * (1 - ic) + ic;
        px[y * W + x] = (DWORD)(a * 255) << 24 | (DWORD)(r * 255) << 16 | (DWORD)(g * 255) << 8 | (DWORD)(b * 255);
    }
}
static HICON make_icon(int size, int st) {
    BITMAPV5HEADER bh = { sizeof bh, size, -size, 1, 32, BI_BITFIELDS }; bh.bV5RedMask = 0xFF0000; bh.bV5GreenMask = 0xFF00; bh.bV5BlueMask = 0xFF; bh.bV5AlphaMask = 0xFF000000;
    void *bits; HDC dc = GetDC(0); HBITMAP col = CreateDIBSection(dc, (BITMAPINFO *)&bh, DIB_RGB_COLORS, &bits, 0, 0); ReleaseDC(0, dc);
    render_mic(bits, size, size, size / 2.f, size / 2.f, size / 2.f - .5f, st, 0, 0);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, 0); ICONINFO ii = { TRUE, 0, 0, mask, col }; HICON h = CreateIconIndirect(&ii);
    DeleteObject(col); DeleteObject(mask); return h;
}
static int BTN() { return S(76); }
static void btn_draw(void) {
    if (!hBtn || !IsWindowVisible(hBtn)) return;
    int W = BTN(); BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -W, 1, 32 } }; void *bits;
    HDC sc = GetDC(0), dc = CreateCompatibleDC(sc); HBITMAP bm = CreateDIBSection(sc, &bi, DIB_RGB_COLORS, &bits, 0, 0); HGDIOBJ old = SelectObject(dc, bm);
    render_mic(bits, W, W, W / 2.f, W / 2.f, S(24), state, glow, 1);
    BYTE *p = bits; for (int i = 0; i < W * W; i++, p += 4) { p[0] = p[0] * p[3] / 255; p[1] = p[1] * p[3] / 255; p[2] = p[2] * p[3] / 255; }
    RECT r; GetWindowRect(hBtn, &r); POINT pt = { r.left, r.top }, z = { 0 }; SIZE sz = { W, W }; BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(hBtn, sc, &pt, &sz, dc, &z, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old); DeleteObject(bm); DeleteDC(dc); ReleaseDC(0, sc);
}
static void btn_show(void) { if (cfg.button) { ShowWindow(hBtn, SW_SHOWNOACTIVATE); btn_draw(); } else ShowWindow(hBtn, SW_HIDE); }
static void tray_update(void) {
    if (!nid.cbSize) return;
    nid.hIcon = state == ST_LISTEN ? icoRec : state == ST_LOAD ? icoLoad : icoIdle; wchar_t hk[64]; hk_name(cfg.hotMod, cfg.hotVk, hk, 64);
    swprintf(nid.szTip, 128, SHORTNAME L": %ls (%ls)", state == ST_LISTEN ? L"слушаю" : state == ST_LOAD ? L"готовлюсь" : L"ждёт", hk);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}
static void set_state(int s) { logf_("state %d", s); state = s; stateTick = GetTickCount(); tray_update(); btn_draw(); if (s == ST_LISTEN || s == ST_LOAD) SetTimer(hMain, TM_ANIM, 33, 0); }

static void start_listen(void) {
    if (wantListen) return;
    HWND fg = GetForegroundWindow();
    if (fg != lastTarget || GetTickCount() - lastTypeTick > 120000) { tst.needSpace = cfg.spaceBefore; tst.capNext = cfg.capStart; }
    InterlockedIncrement(&session); errShown = 0;
    eco(0); KillTimer(hMain, TM_ECO);
    wantListen = 1; SetEvent(evWake); set_state(engineBusy ? ST_LISTEN : ST_LOAD); beep(1);
    if (cfg.testModels && (trOn || trSession)) { online_warm(trSvc); wchar_t t[120]; swprintf(t, 120, L"Говори — переведу: %ls", TR_LANGS[trTo].name); tip(t, 0); }
    else tip(L"Говори…", 0);
}
static void stop_listen(void) { if (!wantListen) return; wantListen = 0; SetEvent(evWake); beep(0); }
static void toggle(void) { if (wantListen) stop_listen(); else start_listen(); }

/* ---------- перевод фраз (тестовый режим): фразы идут в сервис по очереди, порядок сохраняется ---------- */
typedef struct TrJob { struct TrJob *next; wchar_t *text; HWND fg; int space; } TrJob;
static TrJob *trHead, *trTail; static CRITICAL_SECTION trLock; static HANDLE evTr; static volatile LONG trErrShown;
#define WM_TRDONE (WM_APP + 40)
static void type_out(HWND fg, wchar_t *out, int n, int cmd);
static void tr_add(const wchar_t *out, int n, HWND fg) {
    TrJob *j = calloc(1, sizeof *j); int sp = n && out[0] == L' '; j->space = sp; j->fg = fg;
    j->text = malloc((n + 1) * 2); memcpy(j->text, out + sp, (n - sp) * 2); j->text[n - sp] = 0;
    EnterCriticalSection(&trLock); if (trTail) trTail->next = j; else trHead = j; trTail = j; LeaveCriticalSection(&trLock);
    InterlockedIncrement(&pending); SetEvent(evTr);
}
static DWORD WINAPI tr_worker(void *u) {
    (void)u;
    for (;;) {
        WaitForSingleObject(evTr, INFINITE);
        for (;;) {
            EnterCriticalSection(&trLock); TrJob *j = trHead; if (j) { trHead = j->next; if (!trHead) trTail = NULL; } LeaveCriticalSection(&trLock);
            if (!j) break;
            wchar_t *res = NULL, err[400]; DWORD t0 = GetTickCount();
            int ok = online_translate(trSvc, trKeys[trSvc], trModels[trSvc], j->text, cfg.lang, trTo, &res, err, 400);
            logf_("перевод %lu ms ok=%d", GetTickCount() - t0, ok);
            if (!ok) { if (!InterlockedExchange(&trErrShown, 1)) { wchar_t *m = malloc(600 * 2); swprintf(m, 600, L"Перевод (%ls): %ls. Пишу без перевода.", TR_SERVICES[trSvc].name, err); PostMessageW(hMain, WM_ONERR, 2, (LPARAM)m); } }
            else trErrShown = 0;
            const wchar_t *t = ok ? res : j->text; size_t L = wcslen(t);
            wchar_t *o = malloc((L + 2) * 2); int k = 0; if (j->space) o[k++] = L' '; memcpy(o + k, t, L * 2); o[k + L] = 0;
            PostMessageW(hMain, WM_TRDONE, (WPARAM)j->fg, (LPARAM)o);
            free(res); free(j->text); free(j);
        }
    }
    return 0;
}
/* ---------- перевод выделенного текста: копируем, переводим, вставляем перевод на место ---------- */
#define WM_SELDONE (WM_APP + 42)
static void show_settings(int page);
static int selBusy; static DWORD selTick, selSeq; static HWND selFg; static wchar_t *selOld;
static DWORD WINAPI sel_thread(void *u) {
    wchar_t *text = u, *res = NULL, err[400]; DWORD t0 = GetTickCount();
    int ok = online_translate(trSvc, trKeys[trSvc], trModels[trSvc], text, -1, trTo, &res, err, 400);
    logf_("перевод выделенного %lu ms ok=%d", GetTickCount() - t0, ok);
    if (!ok) { res = malloc(500 * 2); swprintf(res, 500, L"Не перевёл (%ls): %ls", TR_SERVICES[trSvc].name, err); }
    free(text); PostMessageW(hMain, WM_SELDONE, ok, (LPARAM)res); return 0;
}
static void keys_send(WORD mod, WORD vk) {
    INPUT k[4] = {0}; for (int i = 0; i < 4; i++) k[i].type = INPUT_KEYBOARD;
    k[0].ki.wVk = mod; k[1].ki.wVk = vk; k[2].ki.wVk = vk; k[2].ki.dwFlags = KEYEVENTF_KEYUP; k[3].ki.wVk = mod; k[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, k, sizeof(INPUT));
}
static wchar_t *clip_get(void) {
    wchar_t *r = NULL; if (!OpenClipboard(hMain)) return NULL;
    HANDLE h = GetClipboardData(CF_UNICODETEXT); if (h) { const wchar_t *p = GlobalLock(h); if (p) { r = _wcsdup(p); GlobalUnlock(h); } }
    CloseClipboard(); return r;
}
static void sel_start(void) {
    if (selBusy) return;
    if (TR_SERVICES[trSvc].llm < 2 && !trKeys[trSvc][0]) { tip(L"Для перевода выбери сервис в настройках (вкладка «Перевод»)", 3000); show_settings(4); return; }
    selBusy = 1; selFg = GetForegroundWindow(); selTick = GetTickCount(); SetTimer(hMain, TM_SEL, 25, 0);   // ждём, пока отпустят Ctrl/Alt
}
static void sel_timer(int id) {
    if (id == TM_SEL) {
        int held = 0; int keys[] = { VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN, trSelVk };
        for (int i = 0; i < 6; i++) if (GetAsyncKeyState(keys[i]) & 0x8000) held = 1;
        if (held && GetTickCount() - selTick < 2000) return;
        KillTimer(hMain, TM_SEL); free(selOld); selOld = clip_get(); selSeq = GetClipboardSequenceNumber();
        keys_send(VK_CONTROL, 'C'); selTick = GetTickCount(); SetTimer(hMain, TM_SEL2, 25, 0);
    } else if (id == TM_SEL2) {
        if (GetClipboardSequenceNumber() == selSeq) {
            if (GetTickCount() - selTick < 800) return;
            KillTimer(hMain, TM_SEL2); selBusy = 0; tip(L"Выдели текст, который перевести, и нажми сочетание ещё раз", 2500); return; }
        KillTimer(hMain, TM_SEL2);
        wchar_t *t = clip_get(); int empty = 1; if (t) for (wchar_t *q = t; *q; q++) if (!iswspace(*q)) { empty = 0; break; }
        if (empty) { free(t); if (selOld) clip_set(selOld); selBusy = 0; tip(L"Выдели текст, который перевести, и нажми сочетание ещё раз", 2500); return; }
        if (wcslen(t) > 5000) t[5000] = 0;
        wchar_t m[120]; swprintf(m, 120, L"Перевожу на %ls…", TR_LANGS[trTo].name); tip(m, 0);
        HANDLE th = CreateThread(0, 0, sel_thread, t, 0, 0); if (th) CloseHandle(th); else { free(t); selBusy = 0; }
    } else if (id == TM_SELRST) {
        KillTimer(hMain, TM_SELRST); if (selOld) clip_set(selOld); free(selOld); selOld = NULL; selBusy = 0;
    }
}
static void sel_done(int ok, wchar_t *res) {
    if (!ok) { tip(res, 4000); free(res); if (selOld) clip_set(selOld); free(selOld); selOld = NULL; selBusy = 0; return; }
    if (GetForegroundWindow() != selFg) {   // пользователь ушёл в другое окно — вставлять туда нельзя, оставим перевод в буфере
        clip_set(res); free(res); free(selOld); selOld = NULL; selBusy = 0; tip(L"Перевод скопирован — вставь его через Ctrl + V", 3000); return; }
    clip_set(res); free(res); keys_send(VK_CONTROL, 'V');
    SetTimer(hMain, TM_SELRST, 500, 0); tip(L"Перевёл", 1200);   // буфер обмена вернём, когда программа вставит текст
}

static void on_final(wchar_t *raw, int rich) {
    static wchar_t out[8192]; int cmd;
    if (dbg) { char u[4096]; WideCharToMultiByte(CP_UTF8, 0, raw, -1, u, 4096, 0, 0); logf_("final(%d): %s", rich, u); }
    HWND fg = GetForegroundWindow(); DWORD pid; GetWindowThreadProcessId(fg, &pid);
    int ours = pid == GetCurrentProcessId() && fg != hFix;
    TxOpt o = { cfg.lang, rich, cfg.digits, cfg.voiceCmds, cfg.enginePunct };
    int n = tx_process(raw, out, 8192, &tst, &o, &cmd);
    if (cmd == CMD_STOP) { stop_listen(); tip(L"Остановил", 1200); return; }
    if (ours) { tip(L"Переключись в окно, куда писать, и диктуй там", 3000); return; }
    if (cmd == CMD_ENTER) { out[0] = K_ENTER; n = 1; tip(L"Отправил (Enter)", 1500); }
    else if (cmd == CMD_DELWORD) { out[0] = K_DELWORD; n = 1; tip(L"Стёр слово", 1500); }
    else if (cmd == CMD_UNDO) { if (fg != lastTarget || !lastLen) { tip(L"Нечего отменять", 1500); return; }
        n = lastLen; for (int i = 0; i < n; i++) out[i] = K_BACK; tip(L"Стёр последнюю фразу", 1500); lastLen = 0; tst.needSpace = lastTyped[0] == L' '; }
    if (!n) return;
    if (!cmd && cfg.testModels && (trOn || trSession)) { tr_add(out, n, fg); return; }   // перевод: напечатаем, когда придёт ответ сервиса
    type_out(fg, out, n, cmd);
}
static void type_out(HWND fg, wchar_t *out, int n, int cmd) {
    if (target_blocked(fg)) {
        out[n] = 0; clip_set(out[0] == L' ' ? out + 1 : out);
        tip(L"Это окно запущено от имени администратора, туда Windows не даёт печатать. Текст в буфере: нажми Ctrl+V.", 5000); return;
    }
    if (qn + n < (int)(sizeof queue / 2) - 1) { memcpy(queue + qn, out, n * 2); qn += n; }
    if (!cmd) { memcpy(lastTyped, out, n * 2); lastTyped[n] = 0; lastLen = n; const wchar_t *s = lastTyped; while (*s == L' ') s++; wcscpy(lastShown, s);
        if (cfg.showTip && !wantListen) tip(lastShown, 1800); }
    lastTarget = fg; lastTypeTick = GetTickCount(); qSince = GetTickCount(); SetTimer(hMain, TM_TYPE, 20, 0);
}
static void flush_queue(void) {
    if (!qn) { KillTimer(hMain, TM_TYPE); return; }
    if (mods_down() && GetTickCount() - qSince < 15000) return;   // ждём, пока отпустишь Alt/Ctrl: иначе буквы станут командами меню
    if (dbg) { char u[8192]; int k = WideCharToMultiByte(CP_UTF8, 0, queue, qn, u, 8190, 0, 0); u[k] = 0; logf_("type: [%s]", u); }
    send_text(queue, qn); qn = 0; KillTimer(hMain, TM_TYPE);
}

/* ---------- подсказка ---------- */
static void tip_place(void) {
    HDC dc = GetDC(hTip); HGDIOBJ o = SelectObject(dc, fTip); RECT r = { 0, 0, S(420), 0 };
    DrawTextW(dc, tipText, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, o); ReleaseDC(hTip, dc);
    int w = r.right + S(28), h = r.bottom + S(18); if (h > S(130)) h = S(130);
    int x, y; HMONITOR mon; RECT br; int btn = hBtn && IsWindowVisible(hBtn);
    if (btn) { GetWindowRect(hBtn, &br); mon = MonitorFromRect(&br, MONITOR_DEFAULTTONEAREST); }
    else mon = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(mon, &mi); RECT wa = mi.rcWork;
    if (btn) { x = (br.left + br.right) / 2 - w / 2; y = br.top - h + S(6); if (y < wa.top) y = br.bottom - S(6); }
    else { x = (wa.left + wa.right) / 2 - w / 2; y = wa.bottom - h - S(60); }
    if (x < wa.left + 4) x = wa.left + 4; if (x + w > wa.right - 4) x = wa.right - 4 - w;
    SetWindowPos(hTip, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    HRGN rg = CreateRoundRectRgn(0, 0, w + 1, h + 1, S(16), S(16)); SetWindowRgn(hTip, rg, TRUE);
    InvalidateRect(hTip, 0, TRUE);
}
static void tip(const wchar_t *s, int ms) {
    if (!cfg.showTip && ms > 0 && ms < 2000) return;   // короткие подсказки можно выключить; ошибки показываем всегда
    wchar_t *d = tipText;
    if (wantListen && (state == ST_LISTEN || state == ST_LOAD)) { wcscpy(tipText, L"● "); d = tipText + 2; }
    if (!cfg.showTip && wantListen && ms == 0) s = L"Слушаю…";
    wcsncpy(d, s, 2000); d[2000] = 0;
    size_t n = wcslen(tipText); if (n > 220) { memmove(tipText + 1, tipText + n - 219, 220 * 2); tipText[0] = 0x2026; }
    tipUntil = ms ? GetTickCount() + ms : 0; tip_place(); SetTimer(hMain, TM_TIP, 250, 0);
}
static LRESULT CALLBACK tip_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT r; GetClientRect(w, &r);
        HBRUSH b = CreateSolidBrush(RGB(30, 25, 44)); FillRect(dc, &r, b); DeleteObject(b);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(246, 240, 255)); HGDIOBJ o = SelectObject(dc, fTip);
        InflateRect(&r, -S(14), -S(9));
        if (tipText[0] == L'●') { SetTextColor(dc, RGB(255, 90, 110)); DrawTextW(dc, L"●", 1, &r, DT_NOPREFIX); SetTextColor(dc, RGB(246, 240, 255)); }
        DrawTextW(dc, tipText[0] == L'●' ? tipText + 2 : tipText, -1, &(RECT){ r.left + (tipText[0] == L'●' ? S(18) : 0), r.top, r.right, r.bottom }, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, o); EndPaint(w, &ps); return 0;
    }
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(w, m, wp, lp);
}

/* ---------- меню ---------- */
static void show_settings(int page); static void show_dict(void); static void show_fix(void);
static void menu(HWND owner) {
    HMENU m = CreatePopupMenu(); wchar_t a[128], hk[64], fk[64]; hk_name(cfg.hotMod, cfg.hotVk, hk, 64); hk_name(cfg.fixMod, cfg.fixVk, fk, 64);
    swprintf(a, 128, L"%ls\t%ls", wantListen ? L"Остановить диктовку" : L"Начать диктовку", hk);
    AppendMenuW(m, 0, 1, a); swprintf(a, 128, L"Исправить последнее\t%ls", fk); AppendMenuW(m, lastLen ? 0 : MF_GRAYED, 2, a);
    AppendMenuW(m, MF_SEPARATOR, 0, 0);
    swprintf(a, 128, L"Распознавание: %ls", cfg.engine ? ONLINE[cfg.engine].name : L"на компьютере"); AppendMenuW(m, 0, 7, a);
    { int b = -1; for (int t = 3; t > 0 && b < 0; t--) b = model_find(cfg.lang, t); if (!cfg.engine && b >= 0 && cfg.q[cfg.lang] < MODELS[b].tier) AppendMenuW(m, 0, 7, L"Распознавать лучше…"); }
    if (cfg.testModels) {
        HMENU sm = CreatePopupMenu(); wchar_t tk[64], sk[64]; hk_name(trHotMod, trHotVk, tk, 64); hk_name(trSelMod, trSelVk, sk, 64);
        swprintf(a, 128, L"Диктовка с переводом\t%ls", tk); AppendMenuW(sm, 0, 9, a);
        swprintf(a, 128, L"Перевести выделенный текст\t%ls", sk); AppendMenuW(sm, 0, 10, a);
        AppendMenuW(sm, trOn ? MF_CHECKED : 0, 8, L"Переводить всегда"); AppendMenuW(sm, MF_SEPARATOR, 0, 0);
        for (int i = 0; i < TR_LANGS_N; i++) AppendMenuW(sm, i == trTo ? MF_CHECKED : 0, 300 + i, TR_LANGS[i].name);
        swprintf(a, 128, L"Перевод на %ls (тест)", TR_LANGS[trTo].name); AppendMenuW(m, MF_POPUP, (UINT_PTR)sm, a); }
    AppendMenuW(m, 0, 3, L"Словарь и обучение…"); AppendMenuW(m, 0, 4, L"Настройки…");
    AppendMenuW(m, cfg.button ? MF_CHECKED : 0, 5, L"Кнопка микрофона на экране");
    AppendMenuW(m, MF_SEPARATOR, 0, 0); AppendMenuW(m, 0, 6, L"Выход");
    SetMenuDefaultItem(m, 4, FALSE);
    POINT p; GetCursorPos(&p); SetForegroundWindow(owner);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, owner, 0); DestroyMenu(m); PostMessageW(owner, WM_NULL, 0, 0);
    if (c == 1) toggle(); else if (c == 2) show_fix(); else if (c == 3) show_dict(); else if (c == 4) show_settings(0); else if (c == 7) show_settings(1);
    else if (c == 8) { trOn = !trOn; keys_save(); if (hSet) CheckDlgButton(hSet, 230 /* ID_TRON */, trOn ? BST_CHECKED : BST_UNCHECKED);
        if (trOn && !trKeys[trSvc][0] && TR_SERVICES[trSvc].llm < 2) show_settings(4); else tip(trOn ? L"Перевод включён" : L"Перевод выключен", 1200); }
    else if (c == 9) { if (!wantListen) { InterlockedExchange(&trSession, 1); holdVk = 0; start_listen(); } else stop_listen(); }
    else if (c == 10) tip(L"Выдели текст в любом окне и нажми сочетание — перевод встанет на место выделенного", 3500);
    else if (c >= 300 && c < 300 + TR_LANGS_N) { trTo = c - 300; keys_save(); if (hSet) SendDlgItemMessageW(hSet, 231 /* ID_TRTO */, CB_SETCURSEL, trTo, 0);
        wchar_t t[80]; swprintf(t, 80, L"Перевод на: %ls", TR_LANGS[trTo].name); tip(t, 1200); }
    else if (c == 5) { cfg.button = !cfg.button; cfg_save(); btn_show(); if (hSet) CheckDlgButton(hSet, 110, cfg.button); }
    else if (c == 6) DestroyWindow(hMain);
}

/* ---------- кнопка (по желанию) ---------- */
static LRESULT CALLBACK btn_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    static POINT down; static RECT start; static int drag, pressed;
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONDOWN: GetCursorPos(&down); GetWindowRect(w, &start); drag = 0; pressed = 1; SetCapture(w); return 0;
    case WM_MOUSEMOVE: if (pressed) { POINT p; GetCursorPos(&p); if (abs(p.x - down.x) + abs(p.y - down.y) > S(5)) drag = 1;
            if (drag) SetWindowPos(w, 0, start.left + p.x - down.x, start.top + p.y - down.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); } return 0;
    case WM_LBUTTONUP: if (!pressed) return 0; pressed = 0; ReleaseCapture();
        if (drag) { RECT r; GetWindowRect(w, &r); cfg.btnX = r.left; cfg.btnY = r.top; cfg_save(); if (IsWindowVisible(hTip)) tip_place(); }
        else toggle();
        return 0;
    case WM_RBUTTONUP: menu(hMain); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static void btn_place(void) {
    int W = BTN(); RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = cfg.btnX, y = cfg.btnY; POINT c = { x + W / 2, y + W / 2 };
    if (x == -100000 || !MonitorFromPoint(c, MONITOR_DEFAULTTONULL)) { x = wa.right - W - S(24); y = wa.bottom - W - S(90); }
    SetWindowPos(hBtn, HWND_TOPMOST, x, y, W, W, SWP_NOACTIVATE);
}

/* ---------- горячие клавиши ---------- */
static int hk_main_ok = 1, hk_fix_ok = 1, hk_tr_ok = 1, hk_sel_ok = 1;
static void hotkeys_register(void) {
    UnregisterHotKey(hMain, HK_MAIN); UnregisterHotKey(hMain, HK_FIX); UnregisterHotKey(hMain, HK_TR); UnregisterHotKey(hMain, HK_TRSEL);
    hk_sel_ok = cfg.testModels && trSelVk ? RegisterHotKey(hMain, HK_TRSEL, trSelMod | MOD_NOREPEAT, trSelVk) : 1;
    hk_tr_ok = cfg.testModels && trHotVk ? RegisterHotKey(hMain, HK_TR, trHotMod | MOD_NOREPEAT, trHotVk) : 1;
    hk_main_ok = cfg.hotVk ? RegisterHotKey(hMain, HK_MAIN, cfg.hotMod | MOD_NOREPEAT, cfg.hotVk) : 0;
    hk_fix_ok = cfg.fixVk ? RegisterHotKey(hMain, HK_FIX, cfg.fixMod | MOD_NOREPEAT, cfg.fixVk) : 1;
}
static int hk_bare_bad(int mod, int vk) {   // одна обычная клавиша без Ctrl/Alt сломает набор текста
    if (mod & (MOD_CONTROL | MOD_ALT | MOD_WIN)) return 0;
    return !((vk >= VK_F1 && vk <= VK_F24) || vk == VK_PAUSE || vk == VK_SCROLL || vk == VK_INSERT || vk == VK_APPS);
}

/* ---------- скачивание моделей ---------- */
static volatile LONG dlRun, dlCancel, dlIdx; static wchar_t dlErr[400], dlFile[MAX_PATH];
static void dl_log(const wchar_t *f, ...) {
    wchar_t p[MAX_PATH], b[600]; va_list a; va_start(a, f); vswprintf(b, 600, f, a); va_end(a);
    swprintf(p, MAX_PATH, L"%ls\\download.log", dirData); FILE *o = _wfopen(p, L"a, ccs=UTF-8"); if (o) { SYSTEMTIME t; GetLocalTime(&t); fwprintf(o, L"%02d.%02d %02d:%02d  %ls\n", t.wDay, t.wMonth, t.wHour, t.wMinute, b); fclose(o); }
}
static void unpack_prog(int p) { PostMessageW(hMain, WM_DLPROG, 101, p); }
static int dl_http(const wchar_t *src, const wchar_t *part, long long minB) {   // докачивает, если файл уже частично есть; minB — меньше этого быть не может
    HANDLE f = CreateFileW(part, GENERIC_WRITE, 0, 0, OPEN_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE) { wchar_t r[MAX_PATH]; models_root(r); swprintf(dlErr, 400, L"Не получилось создать файл в %ls (ошибка %lu).", r, GetLastError()); return 0; }
    LARGE_INTEGER have = { 0 }; GetFileSizeEx(f, &have);
    HINTERNET net = InternetOpenW(L"Diktovka/1.1", INTERNET_OPEN_TYPE_PRECONFIG, 0, 0, 0), url = 0; int ok = 0;
    DWORD to = 30000; if (net) { InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, 4); InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &to, 4); }
    wchar_t hdr[80] = L""; if (have.QuadPart) swprintf(hdr, 80, L"Range: bytes=%lld-\r\n", have.QuadPart);
    if (net) url = InternetOpenUrlW(net, src, hdr[0] ? hdr : NULL, hdr[0] ? (DWORD)-1 : 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (!url) { DWORD e = GetLastError();
        swprintf(dlErr, 400, L"Нет связи с сервером модели (ошибка %lu%ls). Проверь интернет или скачай файл в браузере кнопкой «Ссылка».", e,
            e == 12007 ? L": адрес не найден" : e == 12029 ? L": не удалось подключиться" : e == 12002 ? L": долго нет ответа" : e == 12157 || e == 12175 ? L": ошибка защищённого соединения" : L"");
        if (net) InternetCloseHandle(net); CloseHandle(f); return 0; }
    DWORD st = 0, sl = 4; HttpQueryInfoW(url, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &st, &sl, 0);
    wchar_t ctype[100] = L""; DWORD cl = sizeof ctype; HttpQueryInfoW(url, HTTP_QUERY_CONTENT_TYPE, ctype, &cl, 0);
    if (st < 300 && wcsstr(ctype, L"html")) { wcscpy(dlErr, L"Вместо модели пришла веб-страница. Возможно, сеть на работе блокирует такие загрузки: скачай файл в браузере кнопкой «Ссылка»."); goto out; }
    wchar_t lenS[32]; DWORD ls = sizeof lenS; long long clen = 0; if (HttpQueryInfoW(url, HTTP_QUERY_CONTENT_LENGTH, lenS, &ls, 0)) clen = _wtoi64(lenS);
    dl_log(L"%ls: ответ %lu, есть %lld, длина %lld", src, st, have.QuadPart, clen);
    long long total = 0, got = 0;
    if (st == 206) { total = have.QuadPart + clen; got = have.QuadPart; SetFilePointer(f, 0, 0, FILE_END); }
    else if (st == 200) { total = clen; SetFilePointer(f, 0, 0, FILE_BEGIN); SetEndOfFile(f); }
    else if (st == 416 && have.QuadPart >= minB) { ok = 1; goto out; }
    else { swprintf(dlErr, 400, L"Сервер ответил ошибкой %lu. Попробуй позже или скачай файл в браузере кнопкой «Ссылка».", st); goto out; }
    { static char b[1 << 16]; DWORD r, w, tick = 0; BOOL rd;
      while (!dlCancel && (rd = InternetReadFile(url, b, sizeof b, &r)) && r) {
          if (!WriteFile(f, b, r, &w, 0) || w != r) { wcscpy(dlErr, L"Не хватило места на диске с моделями."); goto out; }
          got += r; if (GetTickCount() - tick > 400) { tick = GetTickCount(); PostMessageW(hMain, WM_DLPROG, total ? (WPARAM)(got * 100 / total) : 0, (LPARAM)(got >> 20)); } }
      if (dlCancel) goto out;
      if (total && got < total) { swprintf(dlErr, 400, L"Связь оборвалась на %lld МБ из %lld. Нажми «Ещё раз»: докачаю с того же места.", got >> 20, total >> 20); goto out; }
      ok = got >= minB && got > 0; if (!ok) wcscpy(dlErr, L"Скачался пустой файл. Возможно, сеть на работе блокирует такие загрузки: скачай файл в браузере кнопкой «Ссылка»."); }
out:
    InternetCloseHandle(url); InternetCloseHandle(net); CloseHandle(f); return ok;
}
/* распаковка .gz (заголовок gzip + deflate) через miniz */
static int gunzip_file(const wchar_t *src, const wchar_t *dst, volatile LONG *cancel) {
    FILE *in = _wfopen(src, L"rb"); if (!in) return 0;
    FILE *out = _wfopen(dst, L"wb"); if (!out) { fclose(in); return 0; }
    unsigned char h[10]; int ok = fread(h, 1, 10, in) == 10 && h[0] == 0x1f && h[1] == 0x8b && h[2] == 8;
    if (ok && (h[3] & 4)) { int a = fgetc(in), b = fgetc(in); fseek(in, a | (b << 8), SEEK_CUR); }   // FEXTRA
    if (ok && (h[3] & 8)) { int c; while ((c = fgetc(in)) > 0) ; }                                   // FNAME
    if (ok && (h[3] & 16)) { int c; while ((c = fgetc(in)) > 0) ; }                                  // FCOMMENT
    if (ok && (h[3] & 2)) { fgetc(in); fgetc(in); }                                                   // FHCRC
    mz_stream z; memset(&z, 0, sizeof z);
    if (ok) ok = mz_inflateInit2(&z, -MZ_DEFAULT_WINDOW_BITS) == MZ_OK;
    static unsigned char ib[1 << 16], ob[1 << 18]; int r = MZ_OK;
    while (ok && r != MZ_STREAM_END && !(cancel && *cancel)) {
        if (!z.avail_in) { z.avail_in = (unsigned)fread(ib, 1, sizeof ib, in); z.next_in = ib; if (!z.avail_in) { ok = 0; break; } }
        z.next_out = ob; z.avail_out = sizeof ob;
        r = mz_inflate(&z, MZ_NO_FLUSH); if (r != MZ_OK && r != MZ_STREAM_END) { ok = 0; break; }
        size_t got = sizeof ob - z.avail_out; if (got && fwrite(ob, 1, got, out) != got) ok = 0;
    }
    if (cancel && *cancel) ok = 0;
    mz_inflateEnd(&z); fclose(in); if (fclose(out)) ok = 0;
    if (!ok) DeleteFileW(dst);
    return ok && r == MZ_STREAM_END;
}
static DWORD WINAPI download(void *u) {
    int i = (int)(INT_PTR)u; wchar_t md[MAX_PATH], part[MAX_PATH], src[MAX_PATH]; dlErr[0] = 0;
    models_root(md); SHCreateDirectoryExW(0, md, 0);
    int bz = wcsstr(MODELS[i].url, L".tar.bz2") != NULL, ok, fromFile = dlFile[0] != 0;
    swprintf(part, MAX_PATH, L"%ls\\%ls.%ls.part", md, MODELS[i].dir, bz ? L"tar.bz2" : L"zip");
    if (MODELS[i].kind == MK_TINY) {   // TinyASR: модель .tzf.gz и общий silero_vad.onnx.gz, распаковываем gzip
        wchar_t d[MAX_PATH]; swprintf(d, MAX_PATH, L"%ls\\%ls", md, MODELS[i].dir); CreateDirectoryW(d, 0); ok = 1;
        static const wchar_t *NAMES[2] = { L"model.tzf", L"silero_vad.onnx" };
        for (int k = 0; k < 2 && ok && !dlCancel; k++) {
            wchar_t dst[MAX_PATH], gz[MAX_PATH], url[1024]; swprintf(dst, MAX_PATH, L"%ls\\%ls", d, NAMES[k]);
            if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES) continue;
            swprintf(gz, MAX_PATH, L"%ls.gz.part", dst);
            if (k == 0 && fromFile) { wcscpy(gz, dlFile); dlFile[0] = 0; }
            else { if (k == 0) wcscpy(url, MODELS[i].url); else swprintf(url, 1024, L"%lssilero_vad.onnx.gz", TA); ok = dl_http(url, gz, k ? 100000 : 1000000); }
            if (ok) { PostMessageW(hMain, WM_DLPROG, 101, 0); wchar_t tmp[MAX_PATH]; swprintf(tmp, MAX_PATH, L"%ls.tmp", dst);
                ok = gunzip_file(gz, tmp, &dlCancel) && MoveFileExW(tmp, dst, MOVEFILE_REPLACE_EXISTING); DeleteFileW(tmp);
                if (!ok && !dlCancel) wcscpy(dlErr, L"Не получилось распаковать модель: файл повреждён или на диске мало места. Нажми «Ещё раз».");
                if (ok && !fromFile) DeleteFileW(gz); else if (ok && k) DeleteFileW(gz); }
        }
        if (ok && !model_ok(i)) { ok = 0; if (!dlErr[0]) wcscpy(dlErr, L"Файлы скачались, но модель не найдена. Нажми «Ещё раз»."); }
        dl_log(L"%ls: %ls %ls", MODELS[i].dir, ok ? L"готово" : L"ошибка", dlErr);
        dlRun = 0; PostMessageW(hMain, WM_DLPROG, ok ? 200 : dlCancel ? 202 : 201, 0); return 0;
    }
    if (MODELS[i].files) {   // модель из отдельных файлов: качаем каждый прямо в папку модели
        wchar_t d[MAX_PATH], list[256], *ctx = NULL; swprintf(d, MAX_PATH, L"%ls\\%ls", md, MODELS[i].dir); CreateDirectoryW(d, 0);
        wcsncpy(list, MODELS[i].files, 255); list[255] = 0; ok = 1;
        wchar_t from[MAX_PATH] = L""; if (fromFile) { wcscpy(from, dlFile); dlFile[0] = 0; wchar_t *sl = wcsrchr(from, L'\\'); if (sl) *sl = 0; }
        (void)ctx; for (wchar_t *f = list, *nx; f && *f && ok && !dlCancel; f = nx) { nx = wcschr(f, L'|'); if (nx) *nx++ = 0;
            wchar_t dst[MAX_PATH], tmp[MAX_PATH], url[1024]; swprintf(dst, MAX_PATH, L"%ls\\%ls", d, f);
            if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES) continue;
            if (fromFile) { wchar_t s2[MAX_PATH]; swprintf(s2, MAX_PATH, L"%ls\\%ls", from, f);
                if (!CopyFileW(s2, dst, FALSE)) { swprintf(dlErr, 400, L"Рядом с выбранным файлом нет %ls. Положи model.int8.onnx и tokens.txt в одну папку.", f); ok = 0; } continue; }
            swprintf(tmp, MAX_PATH, L"%ls.part", dst); swprintf(url, 1024, L"%ls%ls", MODELS[i].url, f);
            int big = wcsstr(f, L".onnx") != NULL;   // tokens.txt весит меньше килобайта — прежняя проверка «не меньше 1 МБ» его браковала
            if (!big) DeleteFileW(tmp);   // маленький файл проще скачать заново, чем докачивать
            ok = dl_http(url, tmp, big ? 1000000 : 1); if (ok) { DeleteFileW(dst); ok = MoveFileW(tmp, dst); }
        }
        if (ok && !model_ok(i)) { ok = 0; wcscpy(dlErr, L"Файлы скачались, но модель не найдена. Нажми «Ещё раз»."); }
        dl_log(L"%ls: %ls %ls", MODELS[i].dir, ok ? L"готово" : L"ошибка", dlErr);
        dlRun = 0; PostMessageW(hMain, WM_DLPROG, ok ? 200 : dlCancel ? 202 : 201, 0); return 0;
    }
    if (fromFile) { wcscpy(src, dlFile); dlFile[0] = 0; bz = !_wcsicmp(src + (wcslen(src) > 4 ? wcslen(src) - 4 : 0), L".bz2"); ok = 1; }
    else { ok = dl_http(MODELS[i].url, part, 1000000); wcscpy(src, part); }
    if (ok) {
        PostMessageW(hMain, WM_DLPROG, 101, 0);
        if (bz) { ok = untar_bz2(src, md, &dlCancel, unpack_prog); if (!ok && !dlCancel) wcscpy(dlErr, L"Не получилось распаковать: файл повреждён или на диске мало места. Нажми «Ещё раз»."); }
        else {
            FILE *zf = _wfopen(src, L"rb"); mz_zip_archive z; memset(&z, 0, sizeof z); ok = 0;
            if (zf) { _fseeki64(zf, 0, SEEK_END); long long sz = _ftelli64(zf); _fseeki64(zf, 0, SEEK_SET);
                if (mz_zip_reader_init_cfile(&z, zf, sz, 0)) { ok = 1; mz_uint cnt = mz_zip_reader_get_num_files(&z);
                    for (mz_uint k = 0; k < cnt && !dlCancel; k++) {
                        mz_zip_archive_file_stat st; if (!mz_zip_reader_file_stat(&z, k, &st)) { ok = 0; break; }
                        wchar_t rel[MAX_PATH], p[MAX_PATH]; MultiByteToWideChar(CP_UTF8, 0, st.m_filename, -1, rel, MAX_PATH); if (wcsstr(rel, L"..")) continue;
                        for (wchar_t *q = rel; *q; q++) if (*q == L'/') *q = L'\\';
                        swprintf(p, MAX_PATH, L"%ls\\%ls", md, rel);
                        for (wchar_t *q = p + wcslen(md) + 1; *q; q++) if (*q == L'\\') { *q = 0; CreateDirectoryW(p, 0); *q = L'\\'; }
                        if (st.m_is_directory || p[wcslen(p) - 1] == L'\\') continue;
                        FILE *o = _wfopen(p, L"wb"); if (!o || !mz_zip_reader_extract_to_cfile(&z, k, o, 0)) ok = 0; if (o) fclose(o); if (!ok) break;
                        unpack_prog((int)(k * 100 / (cnt ? cnt : 1)));
                    }
                    mz_zip_reader_end(&z); }
                fclose(zf); }
            if (!ok && !dlCancel) wcscpy(dlErr, L"Не получилось распаковать архив: файл повреждён или на диске мало места.");
        }
        if (ok && !model_ok(i)) { ok = 0; wcscpy(dlErr, fromFile ? L"В этом файле нет нужной модели. Выбери файл, скачанный по кнопке «Ссылка»." : L"Распаковалось, но модели внутри нет. Напиши об этом разработчику."); }
        if (ok && !fromFile) DeleteFileW(part);
        if (!ok && bz && !fromFile && !dlCancel) DeleteFileW(part);   // повреждённый архив: в следующий раз скачаем заново
    }
    dl_log(L"%ls: %ls %ls", MODELS[i].dir, ok ? L"готово" : L"ошибка", dlErr);
    dlRun = 0; PostMessageW(hMain, WM_DLPROG, ok ? 200 : dlCancel ? 202 : 201, 0); return 0;
}
static void dl_start(int i) { if (dlRun) return; dlRun = 1; dlCancel = 0; dlIdx = i; CloseHandle(CreateThread(0, 0, download, (void *)(INT_PTR)i, 0, 0)); }

/* ---------- настройки (вкладки) ---------- */
enum { ID_TAB = 100, ID_HK, ID_FIXHK, ID_HKERR, ID_MODE, ID_STOP, ID_MIC, ID_AUTO, ID_BTN = 110, ID_TIPS, ID_BEEP,
       ID_LANG = 120, ID_ENG, ID_QUAL, ID_MSTAT, ID_DL, ID_KEY, ID_KEYL, ID_EXTRA, ID_EXTRAL, ID_MODEL, ID_MODELL, ID_TEST, ID_HELP, ID_PRIV, ID_QUALL,
       ID_CAP = 140, ID_DIG, ID_SPC, ID_VCMD, ID_EPUN, ID_DICT, ID_CMDS,
       ID_DLFILE = 150, ID_DLLINK, ID_GH = 170, ID_TG, ID_UNL = 160, ID_FOLDER, ID_RESET, ID_UNINST, ID_ABOUT, ID_MDIR, ID_MDIRL, ID_TESTM, ID_TEXT = 201, ID_LEARN,
       ID_TRON = 230, ID_TRTO, ID_TRSVC, ID_TRKEY, ID_TRKEYL, ID_TRMODEL, ID_TRMODELL, ID_TRTEST, ID_TRSTAT, ID_TRNOTE, ID_TRHK, ID_TRHKERR, ID_TRSELHK };
typedef struct { HWND h; int page, cond; } Ctl;
static Ctl ctls[120]; static int nctl, curPage, testing;
enum { C_ALL, C_OFF, C_ON, C_KEY, C_EXTRA, C_MODEL };
static HWND ctl(HWND p, int page, int cond, const wchar_t *cls, const wchar_t *t, DWORD st, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, t, WS_CHILD | st, S(x), S(y), S(w), S(h), p, (HMENU)(INT_PTR)id, hInst, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)fUi, 0); ctls[nctl++] = (Ctl){ c, page, cond }; return c;
}
static HWND label(HWND p, int page, int cond, const wchar_t *t, int x, int y, int w, int h, int id) { return ctl(p, page, cond, L"STATIC", t, 0, x, y, w, h, id); }
/* Подогнать высоту надписи под текст: на разных Windows шрифт выходит разного размера. Возвращает высоту в единицах разметки. */
static int fit_h(HWND c) {
    static wchar_t t[4096]; GetWindowTextW(c, t, 4096); RECT r; GetClientRect(c, &r); HDC dc = GetDC(c); HGDIOBJ o = SelectObject(dc, fUi);
    RECT m = { 0, 0, r.right, 0 }; DrawTextW(dc, t, -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS); SelectObject(dc, o); ReleaseDC(c, dc);
    SetWindowPos(c, 0, 0, 0, r.right, m.bottom + S(2), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); return (int)((m.bottom + S(2)) / dpi + .5);
}
static HWND combo(HWND p, int page, int cond, int x, int y, int w, int id) { return ctl(p, page, cond, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x, y, w, 300, id); }
static HWND check(HWND p, int page, const wchar_t *t, int y, int id, int on) { HWND c = ctl(p, page, C_ALL, L"BUTTON", t, BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 470, 22, id); CheckDlgButton(p, id, on); return c; }
static void cb_add(HWND p, int id, const wchar_t *s) { SendDlgItemMessageW(p, id, CB_ADDSTRING, 0, (LPARAM)s); }
/* вкладка «Перевод (тест)» есть только при включённых тестовых моделях */
static void tr_tab(HWND tab) {
    int n = (int)SendMessageW(tab, TCM_GETITEMCOUNT, 0, 0);
    if (cfg.testModels && n < 5) { TCITEMW it = { TCIF_TEXT }; it.pszText = L"Перевод (тест)"; SendMessageW(tab, TCM_INSERTITEMW, 4, (LPARAM)&it); }
    if (!cfg.testModels && n >= 5) { if (curPage == 4) { curPage = 0; TabCtrl_SetCurSel(tab, 0); } SendMessageW(tab, TCM_DELETEITEM, 4, 0); }
}
static void tr_fields(void) {
    if (!hSet) return; const TrService *sv = &TR_SERVICES[trSvc];
    SetDlgItemTextW(hSet, ID_TRKEY, trKeys[trSvc]);
    SetDlgItemTextW(hSet, ID_TRMODEL, trModels[trSvc][0] ? trModels[trSvc] : sv->model);
    EnableWindow(GetDlgItem(hSet, ID_TRMODEL), sv->llm == 1); EnableWindow(GetDlgItem(hSet, ID_TRMODELL), sv->llm == 1);
    if (sv->llm != 1) SetDlgItemTextW(hSet, ID_TRMODEL, L"");
    SetDlgItemTextW(hSet, ID_TRKEYL, sv->llm == 2 ? L"Почта (необязательно)" : L"Ключ API");
    SendDlgItemMessageW(hSet, ID_TRKEY, EM_SETPASSWORDCHAR, sv->llm == 2 ? 0 : L'•', 0); InvalidateRect(GetDlgItem(hSet, ID_TRKEY), 0, 1);
    EnableWindow(GetDlgItem(hSet, ID_TRKEY), sv->llm != 3); EnableWindow(GetDlgItem(hSet, ID_TRKEYL), sv->llm != 3);
}
static void tr_read(void) {
    if (!hSet) return;
    GetDlgItemTextW(hSet, ID_TRKEY, trKeys[trSvc], 300); for (wchar_t *p = trKeys[trSvc]; *p; p++) if (*p == L' ' || *p == L'\t') { memmove(p, p + 1, wcslen(p) * 2); p--; }
    if (TR_SERVICES[trSvc].llm == 1) { GetDlgItemTextW(hSet, ID_TRMODEL, trModels[trSvc], 96); if (!wcscmp(trModels[trSvc], TR_SERVICES[trSvc].model)) trModels[trSvc][0] = 0; }
    keys_save();
}
#define WM_TRTESTED (WM_APP + 41)
static volatile LONG trTesting;
static DWORD WINAPI tr_test_thread(void *u) {
    (void)u; wchar_t *res = NULL, err[400]; DWORD t0 = GetTickCount();
    int ok = online_translate(trSvc, trKeys[trSvc], trModels[trSvc], trTo == 1 ? L"Hello! This is a translation test: how fast does it work?" : L"Привет! Это проверка перевода: как быстро он работает?", trTo == 1 ? 1 : 0, trTo, &res, err, 400);
    DWORD ms = GetTickCount() - t0; wchar_t *m = malloc(1200 * 2);
    if (ok) swprintf(m, 1200, L"Работает, перевод занял %.1f с:\n%.900ls", ms / 1000.0, res); else swprintf(m, 1200, L"Не получилось: %ls", err);
    free(res); PostMessageW(hMain, WM_TRTESTED, 0, (LPARAM)m); return 0;
}
static void set_vis(void) {
    if (!hSet) return; int e = cfg.engine;
    for (int i = 0; i < nctl; i++) {
        int c = ctls[i].cond, v = ctls[i].page < 0 || ctls[i].page == curPage;
        if (c == C_OFF) v = v && !e; if (c == C_ON) v = v && e; if (c == C_KEY) v = v && e && (ONLINE[e].needKey || e == 6);
        if (c == C_EXTRA) v = v && e && ONLINE[e].extra; if (c == C_MODEL) v = v && e && ONLINE[e].hasModel;
        int id = GetDlgCtrlID(ctls[i].h);
        if (id == ID_DL) v = v && (e || dlRun || !model_ok(cur_model()));
        if (id == ID_DLFILE || id == ID_DLLINK) v = v && !dlRun && !model_ok(cur_model());
        ShowWindow(ctls[i].h, v ? SW_SHOW : SW_HIDE);
    }
    RedrawWindow(hSet, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
static void hk_to_ctl(HWND c, int mod, int vk) {
    int f = (mod & MOD_SHIFT ? HOTKEYF_SHIFT : 0) | (mod & MOD_CONTROL ? HOTKEYF_CONTROL : 0) | (mod & MOD_ALT ? HOTKEYF_ALT : 0);
    SendMessageW(c, HKM_SETHOTKEY, MAKEWORD(vk, f), 0);
}
static void hk_from_ctl(HWND c, int *mod, int *vk) {
    WORD v = (WORD)SendMessageW(c, HKM_GETHOTKEY, 0, 0); int f = HIBYTE(v); *vk = LOBYTE(v);
    *mod = (f & HOTKEYF_SHIFT ? MOD_SHIFT : 0) | (f & HOTKEYF_CONTROL ? MOD_CONTROL : 0) | (f & HOTKEYF_ALT ? MOD_ALT : 0);
}
static void model_status(void);
/* Новая папка для моделей: выбираем, выгружаем модели из памяти и по желанию переносим уже скачанные. */
static void models_move(HWND w) {
    if (dlRun) { MessageBoxW(w, L"Сейчас скачивается модель. Дождись конца или отмени скачивание.", APPNAME, MB_ICONINFORMATION); return; }
    if (wantListen) { MessageBoxW(w, L"Сначала закончи диктовку.", APPNAME, MB_ICONINFORMATION); return; }
    BROWSEINFOW bi = { w, 0, 0, L"Где хранить модели распознавания? Нужно 0,2–2 ГБ на модель.", BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE };
    wchar_t nw[MAX_PATH], old[MAX_PATH], def[MAX_PATH]; int got;
    if (GetEnvironmentVariableW(L"DIKT_TEST_MDIR", nw, MAX_PATH)) got = 1;   // только для проверки
    else { PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi); if (!id) return; got = SHGetPathFromIDListW(id, nw); CoTaskMemFree(id); }
    if (!got || !nw[0]) return;
    { size_t L = wcslen(nw); while (L > 3 && nw[L - 1] == L'\\') nw[--L] = 0; }
    models_root(old); swprintf(def, MAX_PATH, L"%ls\\models", dirLocal);
    if (!_wcsicmp(nw, old)) return;
    { wchar_t t[MAX_PATH + 8]; swprintf(t, MAX_PATH + 8, L"%ls\\.lopro", nw); HANDLE h = CreateFileW(t, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, 0);
      if (h == INVALID_HANDLE_VALUE) { MessageBoxW(w, L"В эту папку нельзя записывать. Выбери другую.", APPNAME, MB_ICONWARNING); return; } CloseHandle(h); }
    // какие модели уже скачаны в старую папку
    wchar_t list[8192] = L""; int n = 0; size_t o = 0;
    for (int i = 1; i < NMODELS; i++) { wchar_t d[MAX_PATH]; swprintf(d, MAX_PATH, L"%ls\\%ls", old, MODELS[i].dir);
        if (!model_files_in(i, d) || wcsstr(list, d)) continue; n++; o += swprintf(list + o, 8190 - o, L"%ls", d) + 1; if (o > 7600) break; }
    int move = 0;
    if (n) { wchar_t q[300]; swprintf(q, 300, L"Перенести уже скачанные модели (%d) в новую папку?\n\nЕсли нет, их придётся скачать заново.", n);
        int r = MessageBoxW(w, q, APPNAME, MB_YESNOCANCEL | MB_ICONQUESTION); if (r == IDCANCEL) return; move = r == IDYES; }
    if (move) {
        dropModels = 1; SetEvent(evJob); SetEvent(evWake);
        for (int t = 0; t < 60 && (giga || model); t++) Sleep(50);
        list[o] = 0; SHCreateDirectoryExW(0, nw, 0);
        SHFILEOPSTRUCTW op = { w, FO_MOVE, list, nw, FOF_NOCONFIRMMKDIR | FOF_NOCONFIRMATION, 0, 0, L"Переношу модели" };
        int r = SHFileOperationW(&op); dropModels = 0;
        if (r || op.fAnyOperationsAborted) { MessageBoxW(w, L"Перенести не получилось, модели остались на старом месте. Папка не изменена.", APPNAME, MB_ICONWARNING); return; }
    }
    if (!_wcsicmp(nw, def)) modelsDir[0] = 0; else wcscpy(modelsDir, nw);
    ini_sets(L"modelsDir", modelsDir); modelIdx = -1;
    { wchar_t r[MAX_PATH]; models_root(r); SetDlgItemTextW(w, ID_MDIRL, r); }
    model_status(); set_vis();
}
static void qual_fill(void) {
    HWND c = GetDlgItem(hSet, ID_QUAL); SendMessageW(c, CB_RESETCONTENT, 0, 0); int sel = 0;
    for (int t = 0; t <= TIER_TEST; t++) { int i = model_find(cfg.lang, t); if (i < 0 || (t == TIER_TEST && !cfg.testModels)) continue;
        int k = (int)SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)MODELS[i].name); SendMessageW(c, CB_SETITEMDATA, k, t); if (t == cfg.q[cfg.lang]) sel = k; }
    SendMessageW(c, CB_SETCURSEL, sel, 0); SendMessageW(c, CB_SETDROPPEDWIDTH, S(400), 0);
}
static void model_status(void) {
    if (!hSet || dlRun) { if (hSet && dlRun) SetDlgItemTextW(hSet, ID_DL, L"Отменить"); return; } wchar_t s[400]; int i = cur_model(), ok = model_ok(i);
    static const wchar_t *ABOUT[] = { [0] = L"Быстрая модель встроена: работает без интернета и почти не нагружает компьютер.",
        [1] = L"Точная модель Vosk: пишет лучше быстрой, но занимает 3–4 ГБ памяти, пока ты диктуешь.",
        [2] = L"Быстрая модель для английского. Без интернета.", [3] = L"Быстрая модель для узбекского, без интернета. Пишет слабо: лучше скачай GigaAM.",
        [4] = L"GigaAM v2 от Сбера: очень хорошо распознаёт русский без интернета. Знаки ставь голосом. Ещё лучше — GigaAM v4.",
        [5] = L"Точная модель Vosk для английского. Без интернета.", [6] = L"Parakeet от NVIDIA: хорошо распознаёт английский без интернета, сам ставит знаки и заглавные. Ещё лучше — GigaAM v4.",
        [7] = L"Быстрая модель для казахского. Без интернета.",
        [8] = L"GigaAM Uzbek: дообучена на 1600 часах узбекской речи, в том числе разговорной; сама ставит знаки. Попробуй и её, и Multilingual v2: какая лучше понимает твою речь. Только для личного и некоммерческого использования (лицензия автора модели).", [9] = L"Точная модель Vosk для казахского. Без интернета, около 1 ГБ памяти во время диктовки.",
        [10] = L"GigaAM v3 со знаками: работает, пока не скачана GigaAM v4. Скачай v4 — она точнее и быстрее.",
        [11] = L"GigaAM v3 от Сбера: отлично распознаёт русский без интернета. Знаки ставь голосом: «запятая», «точка», «новая строка».",
        [12] = L"GigaAM v4 от Сбера (ноябрь 2026): лучшее распознавание русского без интернета, точнее и быстрее v3. Сама ставит запятые, точки, заглавные и пишет числа цифрами. "
               L"Знаки голосом («запятая», «новая строка») тоже работают. Понимает и английский.",
        [13] = L"GigaAM v4 от Сбера (ноябрь 2026): лучшее распознавание английского без интернета, сама ставит знаки и заглавные. Та же модель понимает и русский.",
        [14] = L"GigaAM Multilingual v2 от Сбера (ноябрь 2026, свободная лицензия MIT): самая точная открытая модель для узбекского по замерам авторов. "
               L"Сама ставит знаки, заглавные и цифры. Если твою разговорную речь лучше понимает GigaAM Uzbek, выбери её.",
        [15] = L"GigaAM Multilingual v2 от Сбера (ноябрь 2026, свободная лицензия MIT): самая точная открытая модель для казахского. Сама ставит знаки, заглавные и цифры.",
        [16] = L"Быстрая модель для кыргызского, без интернета. Пишет заметно хуже, чем GigaAM Multilingual v2.",
        [17] = L"Точная модель Vosk для кыргызского. Без интернета, занимает несколько гигабайт памяти во время диктовки.",
        [18] = L"Быстрая модель для таджикского, без интернета. Пишет заметно хуже, чем GigaAM Multilingual v2.",
        [19] = L"Точная модель Vosk для таджикского. Без интернета, около 1 ГБ памяти во время диктовки.",
        [20] = L"GigaAM Multilingual v2 от Сбера (свободная лицензия MIT): распознаёт белорусский без интернета, сама ставит знаки, заглавные и цифры. "
               L"Если она уже скачана для другого языка, второй раз качать не нужно.",
        [21] = L"GigaAM Multilingual v2 от Сбера (свободная лицензия MIT): лучшее открытое распознавание кыргызского, сама ставит знаки, заглавные и цифры. "
               L"Если она уже скачана для другого языка, второй раз качать не нужно.",
        [22] = L"GigaAM Multilingual v2 от Сбера (свободная лицензия MIT): распознаёт туркменский без интернета, сама ставит знаки, заглавные и цифры. "
               L"Если она уже скачана для другого языка, второй раз качать не нужно.",
        [23] = L"GigaAM Multilingual v2 от Сбера (свободная лицензия MIT): лучшее открытое распознавание таджикского, сама ставит знаки, заглавные и цифры. "
               L"Если она уже скачана для другого языка, второй раз качать не нужно." };
    if (cfg.engine) wcscpy(s, ONLINE[cfg.engine].help);
    else if (!ok) swprintf(s, 400, L"Эту модель (%ls) нужно скачать один раз.%ls Если не скачивается: «Ссылка» откроет её в браузере, потом нажми «Из файла…».", MODELS[i].size,
        i == M_GIGA3 && model_ok(M_GIGA2) ? L" Пока работает GigaAM v2, она уже скачана." : i == M_GIGA4 && model_ok(M_GIGA3P) ? L" Пока работает GigaAM v3, она уже скачана." : i == M_ML2UZ && model_ok(M_UZ600) ? L" Пока работает GigaAM Uzbek, она уже скачана." : MODELS[i].tier && model_ok(model_find(cfg.lang, 0)) ? L" Пока будет работать быстрая." : L"");
    else if (MODELS[i].kind == MK_TINY) wcscpy(s, L"Тестовая модель TinyASR от Telegram (лицензия Apache 2.0): маленькая и быстрая, сама ставит знаки и заглавные. "
        L"Без интернета. Пока проверяем, насколько хорошо она пишет: сравни с другими моделями.");
    else wcscpy(s, ABOUT[i]);
    SetDlgItemTextW(hSet, ID_MSTAT, s);
    SetDlgItemTextW(hSet, ID_DL, cfg.engine ? L"Проверить" : L"Скачать"); (void)ok;
}
static void online_fields(void) {
    if (!hSet) return; int e = cfg.engine;
    SetDlgItemTextW(hSet, ID_KEY, e ? keys[e] : L"");
    SetDlgItemTextW(hSet, ID_EXTRAL, ONLINE[e].extra == 1 ? L"Регион" : L"Адрес сервера");
    SetDlgItemTextW(hSet, ID_EXTRA, ONLINE[e].extra == 1 ? region : srvUrl);
    SetDlgItemTextW(hSet, ID_MODEL, e && models[e][0] ? models[e] : e && ONLINE[e].model ? ONLINE[e].model : L"");
    SetDlgItemTextW(hSet, ID_KEYL, e == 6 ? L"Ключ (если нужен)" : L"Ключ API");

    // ряды онлайн-полей идут друг за другом без дыр
    int y = 126; HWND hw = hSet;
#define MV(id, yy) SetWindowPos(GetDlgItem(hw, id), 0, S(id == ID_KEYL || id == ID_EXTRAL || id == ID_MODELL ? 24 : 230), S(yy), 0, 0, SWP_NOSIZE | SWP_NOZORDER)
    if (e) { MV(ID_KEYL, y + 3); MV(ID_KEY, y); if (ONLINE[e].needKey || e == 6) y += 36;
             if (ONLINE[e].extra) { MV(ID_EXTRAL, y + 3); MV(ID_EXTRA, y); y += 36; }
             if (ONLINE[e].hasModel) { MV(ID_MODELL, y + 3); MV(ID_MODEL, y); y += 36; } }
    else y += 40;
    y += 6; SetWindowPos(GetDlgItem(hw, ID_MSTAT), 0, S(24), S(y), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    SetWindowPos(GetDlgItem(hw, ID_DL), 0, S(410), S(y), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    SetWindowPos(GetDlgItem(hw, ID_DLFILE), 0, S(410), S(y + 36), 0, 0, SWP_NOSIZE | SWP_NOZORDER); SetWindowPos(GetDlgItem(hw, ID_DLLINK), 0, S(410), S(y + 72), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    SetWindowPos(GetDlgItem(hw, ID_PRIV), 0, S(24), S(y + 76), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    model_status(); set_vis();
}
static DWORD WINAPI test_thread(void *u) {
    (void)u; static short sil[16000]; for (int i = 0; i < 16000; i++) sil[i] = (short)(sin(i * .2) * 30);
    int e = cfg.engine; wchar_t *t = NULL, err[400]; OnlineCfg oc = { keys[e], region, srvUrl, models[e], cfg.lang };
    int ok = online_recognize(e, sil, 16000, &oc, &t, err, 400); free(t);
    PostMessageW(hMain, WM_TESTED, ok, (LPARAM)_wcsdup(ok ? L"Работает: сервис ответил." : err)); return 0;
}
static void read_online_fields(void) {
    int e = cfg.engine; if (!hSet || !e) return;
    GetDlgItemTextW(hSet, ID_KEY, keys[e], 300); for (wchar_t *p = keys[e]; *p; p++) if (*p == L' ' || *p == L'\t') { memmove(p, p + 1, wcslen(p) * 2); p--; }
    if (ONLINE[e].extra == 1) GetDlgItemTextW(hSet, ID_EXTRA, region, 64); else if (ONLINE[e].extra == 2) GetDlgItemTextW(hSet, ID_EXTRA, srvUrl, 512);
    if (ONLINE[e].hasModel) { GetDlgItemTextW(hSet, ID_MODEL, models[e], 96); if (ONLINE[e].model && !wcscmp(models[e], ONLINE[e].model)) models[e][0] = 0; }
    keys_save();
}
static void hk_error(void) {
    if (!hSet) return; wchar_t s[200] = L"";
    wcscpy(s, L"Нажми в поле и зажми нужное сочетание, например Alt + Ё.");
    if (!hk_main_ok) wcscpy(s, L"Это сочетание занято другой программой или не подходит. Нажми другое.");
    else if (!hk_fix_ok) wcscpy(s, L"Сочетание для исправления занято. Выбери другое.");
    SetDlgItemTextW(hSet, ID_HKERR, s);
}
static void hk_changed(int id) {
    int mod, vk; hk_from_ctl(GetDlgItem(hSet, id), &mod, &vk);
    if (vk && hk_bare_bad(mod, vk)) { SetDlgItemTextW(hSet, ID_HKERR, L"Добавь Ctrl или Alt: одна буква без них помешает печатать. Без них можно только F1–F12, Pause, Scroll Lock."); return; }
    if (id == ID_HK) { if (!vk) return; int om = cfg.hotMod, ov = cfg.hotVk; cfg.hotMod = mod; cfg.hotVk = vk; hotkeys_register();
        if (!hk_main_ok) { cfg.hotMod = om; cfg.hotVk = ov; hotkeys_register(); hk_main_ok = 0; } }
    else { int om = cfg.fixMod, ov = cfg.fixVk; cfg.fixMod = mod; cfg.fixVk = vk; hotkeys_register(); if (!hk_fix_ok) { cfg.fixMod = om; cfg.fixVk = ov; hotkeys_register(); hk_fix_ok = 0; } }
    cfg_save(); tray_update(); hk_error(); if (hk_main_ok && hk_fix_ok) SetDlgItemTextW(hSet, ID_HKERR, L"Готово, новое сочетание работает.");
}
static void tr_hk_changed(int id) {
    int mod, vk; hk_from_ctl(GetDlgItem(hSet, id), &mod, &vk); const wchar_t *msg; int sel = id == ID_TRSELHK;
    int *pm = sel ? &trSelMod : &trHotMod, *pv = sel ? &trSelVk : &trHotVk, om2 = sel ? trHotMod : trSelMod, ov2 = sel ? trHotVk : trSelVk;
    if (vk && hk_bare_bad(mod, vk)) msg = L"Добавь Ctrl или Alt: одна буква без них помешает печатать.";
    else if (vk && mod == cfg.hotMod && vk == cfg.hotVk) msg = L"Это сочетание уже для обычной диктовки. Выбери другое.";
    else if (vk && mod == cfg.fixMod && vk == cfg.fixVk) msg = L"Это сочетание уже для исправления фразы. Выбери другое.";
    else if (vk && mod == om2 && vk == ov2) msg = L"Это сочетание уже занято другим переводом. Выбери другое.";
    else { int om = *pm, ov = *pv; *pm = mod; *pv = vk; hotkeys_register();
        if (!(sel ? hk_sel_ok : hk_tr_ok)) { *pm = om; *pv = ov; hotkeys_register(); msg = L"Это сочетание занято другой программой. Нажми другое."; }
        else { keys_save(); msg = vk ? L"Готово, сочетание работает." : L"Сочетание выключено."; } }
    SetDlgItemTextW(hSet, ID_TRHKERR, msg);
}
static void uninstall_run(void) {
    wchar_t e[MAX_PATH]; GetModuleFileNameW(0, e, MAX_PATH); ShellExecuteW(0, 0, e, L"--uninstall", dirExe, SW_SHOWNORMAL);
}
static LRESULT CALLBACK set_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == DM_GETDEFID) return MAKELONG(IDOK, DC_HASDEFID);
    switch (m) {
    case WM_CREATE: {
        hSet = w; nctl = 0;
        HWND tab = ctl(w, -1, C_ALL, WC_TABCONTROLW, L"", WS_CLIPSIBLINGS | WS_TABSTOP, 12, 10, 516, 512, ID_TAB);
        const wchar_t *names[] = { L"Основное", L"Распознавание", L"Текст", L"О программе" };
        SetWindowPos(tab, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        for (int i = 0; i < 4; i++) { TCITEMW it = { TCIF_TEXT }; it.pszText = (wchar_t *)names[i]; SendMessageW(tab, TCM_INSERTITEMW, i, (LPARAM)&it); }
        tr_tab(tab); if (curPage == 4 && !cfg.testModels) curPage = 0;
        int y = 50;
        /* Основное */
        label(w, 0, 0, L"Включить и выключить диктовку", 24, y + 3, 250, 20, -1); ctl(w, 0, 0, HOTKEY_CLASSW, L"", WS_BORDER | WS_TABSTOP, 280, y, 230, 26, ID_HK); y += 34;
        label(w, 0, 0, L"Исправить последнюю фразу", 24, y + 3, 250, 20, -1); ctl(w, 0, 0, HOTKEY_CLASSW, L"", WS_BORDER | WS_TABSTOP, 280, y, 230, 26, ID_FIXHK); y += 30;
        label(w, 0, 0, L"Нажми в поле и зажми нужное сочетание, например Alt + Ё.", 24, y, 470, 34, ID_HKERR); y += 40;
        label(w, 0, 0, L"Как слушать", 24, y + 3, 250, 20, -1); combo(w, 0, 0, 280, y, 230, ID_MODE); y += 34;
        label(w, 0, 0, L"Остановиться, если молчу", 24, y + 3, 250, 20, -1); combo(w, 0, 0, 280, y, 230, ID_STOP); y += 34;
        label(w, 0, 0, L"Микрофон", 24, y + 3, 250, 20, -1); combo(w, 0, 0, 280, y, 230, ID_MIC); y += 44;
        check(w, 0, L"Запускать вместе с Windows", y, ID_AUTO, autostart_get()); y += 28;
        check(w, 0, L"Показывать, что слышу (подсказка внизу экрана)", y, ID_TIPS, cfg.showTip); y += 28;
        check(w, 0, L"Звуковой сигнал при включении и выключении", y, ID_BEEP, cfg.beep); y += 28;
        check(w, 0, L"Кнопка микрофона на экране", y, ID_BTN, cfg.button);
        /* Распознавание */
        y = 50;
        label(w, 1, 0, L"Язык", 24, y + 3, 200, 20, -1); combo(w, 1, 0, 230, y, 280, ID_LANG); y += 36;
        label(w, 1, 0, L"Где распознавать", 24, y + 3, 200, 20, -1); combo(w, 1, 0, 230, y, 280, ID_ENG); y += 40;
        label(w, 1, C_OFF, L"Качество", 24, y + 3, 200, 20, ID_QUALL); combo(w, 1, C_OFF, 230, y, 280, ID_QUAL);
        label(w, 1, C_KEY, L"Ключ API", 24, y + 3, 200, 20, ID_KEYL); ctl(w, 1, C_KEY, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | ES_PASSWORD | WS_TABSTOP, 230, y, 280, 26, ID_KEY); y += 36;
        label(w, 1, C_EXTRA, L"Регион", 24, y + 3, 200, 20, ID_EXTRAL); ctl(w, 1, C_EXTRA, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 230, y, 280, 26, ID_EXTRA);
        y += 36;
        label(w, 1, C_MODEL, L"Модель", 24, y + 3, 200, 20, ID_MODELL); ctl(w, 1, C_MODEL, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 230, y, 280, 26, ID_MODEL); y += 40;
        label(w, 1, 0, L"", 24, y, 372, 120, ID_MSTAT); ctl(w, 1, C_ALL, L"BUTTON", L"Скачать", WS_TABSTOP, 410, y, 100, 30, ID_DL);
        ctl(w, 1, C_OFF, L"BUTTON", L"Из файла…", WS_TABSTOP, 410, y + 36, 100, 30, ID_DLFILE); ctl(w, 1, C_OFF, L"BUTTON", L"Ссылка", WS_TABSTOP, 410, y + 72, 100, 30, ID_DLLINK); y += 72;
        label(w, 1, C_ON, L"Онлайн: голос отправляется в выбранный сервис, ключ хранится зашифрованным на этом компьютере. "
            L"Если интернета нет, Аудиоклавиатура напишет текст офлайн.", 24, y, 470, 54, ID_PRIV);
        y = 432;
        label(w, 1, 0, L"Папка для моделей", 24, y, 372, 20, -1);
        { wchar_t r[MAX_PATH]; models_root(r); HWND pl = label(w, 1, 0, r, 24, y + 24, 372, 20, ID_MDIRL); SetWindowLongW(pl, GWL_STYLE, GetWindowLongW(pl, GWL_STYLE) | SS_PATHELLIPSIS); }
        ctl(w, 1, 0, L"BUTTON", L"Изменить…", WS_TABSTOP, 410, y + 4, 100, 30, ID_MDIR);
        check(w, 1, L"Тестовые модели (TinyASR от Telegram)", y + 60, ID_TESTM, cfg.testModels);
        /* Текст */
        y = 50;
        check(w, 2, L"Начинать с заглавной буквы", y, ID_CAP, cfg.capStart); y += 28;
        check(w, 2, L"Числа цифрами: 25, а не «двадцать пять» (офлайн, русский)", y, ID_DIG, cfg.digits); y += 28;
        check(w, 2, L"Ставить пробел перед новой диктовкой", y, ID_SPC, cfg.spaceBefore); y += 28;
        check(w, 2, L"Знаки голосом: «запятая», «точка», «новая строка»…", y, ID_VCMD, cfg.voiceCmds); y += 28;
        check(w, 2, L"Ставить знаки препинания сам (онлайн-сервисы)", y, ID_EPUN, cfg.enginePunct); y += 40;
        label(w, 2, 0, L"Русский: «запятая», «точка», «вопросительный знак», «восклицательный знак», «двоеточие», «тире», «новая строка», "
            L"«новый абзац», «открыть скобку». Отдельной фразой: «отправить» (Enter), «удали» (стереть фразу), «удали слово», «стоп».\n\n"
            L"English: comma, period, question mark, new line, send, delete, stop.\nO‘zbekcha: vergul, nuqta, so'roq belgisi, yangi qator, yubor, o'chir.\nҚазақша: үтір, нүкте, сұрақ белгісі, жаңа жол, жібер, өшір, тоқта.\n"
            L"Беларуская: коска, кропка, пытальнік, новы радок, адправіць, выдалі, стоп.\nКыргызча: үтүр, чекит, суроо белгиси, жаңы сап, жөнөт, өчүр, токто.\n"
            L"Türkmençe: otur, nokat, sorag belgisi, täze setir, iber, poz, dur.\nТоҷикӣ: вергул, нуқта, аломати савол, сатри нав, фирист, нест кун, ист.", 24, y, 470, 190, ID_CMDS);
        y += fit_h(GetDlgItem(w, ID_CMDS)) + 8;
        ctl(w, 2, 0, L"BUTTON", L"Словарь и обучение…", WS_TABSTOP, 24, y, 200, 32, ID_DICT);
        /* Перевод (тест) */
        y = 50;
        label(w, 4, 0, L"Диктовка с переводом", 24, y + 3, 200, 20, -1); ctl(w, 4, 0, HOTKEY_CLASSW, L"", WS_BORDER | WS_TABSTOP, 230, y, 280, 26, ID_TRHK); y += 30;
        label(w, 4, 0, L"Перевести выделенное", 24, y + 3, 200, 20, -1); ctl(w, 4, 0, HOTKEY_CLASSW, L"", WS_BORDER | WS_TABSTOP, 230, y, 280, 26, ID_TRSELHK); y += 30;
        label(w, 4, 0, L"Обычное сочетание печатает как есть, первое — сразу переводит речь, второе — выделенный текст.", 24, y, 486, 34, ID_TRHKERR); y += 38;
        check(w, 4, L"Переводить всегда, и обычным сочетанием тоже", y, ID_TRON, trOn); y += 32;
        label(w, 4, 0, L"Переводить на", 24, y + 3, 200, 20, -1); combo(w, 4, 0, 230, y, 280, ID_TRTO); y += 32;
        label(w, 4, 0, L"Сервис перевода", 24, y + 3, 200, 20, -1); combo(w, 4, 0, 230, y, 280, ID_TRSVC); y += 32;
        label(w, 4, 0, L"Ключ API", 24, y + 3, 200, 20, ID_TRKEYL); ctl(w, 4, 0, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | ES_PASSWORD | WS_TABSTOP, 230, y, 280, 26, ID_TRKEY); y += 32;
        label(w, 4, 0, L"Модель", 24, y + 3, 200, 20, ID_TRMODELL); ctl(w, 4, 0, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 230, y, 280, 26, ID_TRMODEL); y += 34;
        ctl(w, 4, 0, L"BUTTON", L"Проверить", WS_TABSTOP, 24, y, 140, 30, ID_TRTEST); y += 34;
        label(w, 4, 0, L"", 24, y, 470, 36, ID_TRSTAT); y += 36;
        label(w, 4, 0, L"Без ключа: MyMemory — около 5000 знаков в день (с почтой — 50 000), дальше сам переходит на Google. "
            L"Google без ключа — не официальный сервис, его могут ограничить. Нужен интернет; ключи платных сервисов хранятся зашифрованными.", 24, y, 470, 80, ID_TRNOTE);
        for (int i = 0; i < TR_LANGS_N; i++) cb_add(w, ID_TRTO, TR_LANGS[i].name);
        for (int i = 0; i < TR_SERVICES_N; i++) { cb_add(w, ID_TRSVC, TR_SERVICES[TR_ORDER[i]].name); SendDlgItemMessageW(w, ID_TRSVC, CB_SETITEMDATA, i, TR_ORDER[i]); if (TR_ORDER[i] == trSvc) SendDlgItemMessageW(w, ID_TRSVC, CB_SETCURSEL, i, 0); }
        SendDlgItemMessageW(w, ID_TRTO, CB_SETCURSEL, trTo, 0); tr_fields(); hk_to_ctl(GetDlgItem(w, ID_TRHK), trHotMod, trHotVk); hk_to_ctl(GetDlgItem(w, ID_TRSELHK), trSelMod, trSelVk);
        /* О программе */
        y = 50;
        { HWND lg = ctl(w, 3, 0, L"STATIC", 0, SS_ICON | SS_CENTERIMAGE, 24, y, 56, 56, -1);
          SendMessageW(lg, STM_SETICON, (WPARAM)LoadImageW(hInst, MAKEINTRESOURCEW(2), IMAGE_ICON, S(56), S(56), 0), 0);
          HWND hd = label(w, 3, 0, SHORTNAME, 92, y + 2, 420, 30, -1); SendMessageW(hd, WM_SETFONT, (WPARAM)fHead, 0);
          label(w, 3, 0, L"Lo Pro Program · версия " VERSION, 92, y + 34, 420, 20, -1); } y += 68;
        label(w, 3, 0, L"Мне всегда было неудобно печатать на компьютере. На телефоне я пользуюсь голосовым вводом Google-клавиатуры, "
            L"а нормального аналога для компьютера не нашёл, поэтому сделал свой. Нажимаешь горячую клавишу, говоришь, и текст печатается в любой программе. "
            L"Работает без интернета и почти не нагружает компьютер. Программа бесплатная, пользуйтесь. Код открыт: можно посмотреть, что внутри нет ничего лишнего.\n\n"
        L"По умолчанию включается сочетанием Alt + Ё (Ё — под Esc). Если неудобно, смените его на вкладке «Основное».", 24, y, 470, 200, ID_ABOUT);
        y += fit_h(GetDlgItem(w, ID_ABOUT)) + 10;
        ctl(w, 3, 0, L"BUTTON", L"GitHub", WS_TABSTOP, 24, y, 120, 30, ID_GH); ctl(w, 3, 0, L"BUTTON", L"Telegram", WS_TABSTOP, 152, y, 120, 30, ID_TG);
        label(w, 3, 0, L"t.me/loproprogram", 284, y + 6, 226, 20, -1); y += 42;
        label(w, 3, 0, L"Выгружать модель из памяти", 24, y + 3, 270, 20, -1); combo(w, 3, 0, 290, y, 220, ID_UNL); y += 38;
        ctl(w, 3, 0, L"BUTTON", L"Открыть папку с настройками и словарём", WS_TABSTOP, 24, y, 320, 32, ID_FOLDER); y += 38;
        ctl(w, 3, 0, L"BUTTON", L"Сбросить настройки", WS_TABSTOP, 24, y, 320, 32, ID_RESET); y += 38;
        if (!packaged) ctl(w, 3, 0, L"BUTTON", L"Удалить Аудиоклавиатуру с компьютера…", WS_TABSTOP, 24, y, 320, 32, ID_UNINST);
        ctl(w, -1, 0, L"BUTTON", L"Готово", BS_DEFPUSHBUTTON | WS_TABSTOP, 428, 532, 100, 32, IDOK);
        /* значения */
        hk_to_ctl(GetDlgItem(w, ID_HK), cfg.hotMod, cfg.hotVk); hk_to_ctl(GetDlgItem(w, ID_FIXHK), cfg.fixMod, cfg.fixVk);
        cb_add(w, ID_MODE, L"Нажал — говоришь"); cb_add(w, ID_MODE, L"Держишь, пока говоришь");
        cb_add(w, ID_STOP, L"через 3 секунды"); cb_add(w, ID_STOP, L"через 5 секунд"); cb_add(w, ID_STOP, L"через 10 секунд"); cb_add(w, ID_STOP, L"не останавливаться");
        cb_add(w, ID_MIC, L"Как в Windows (по умолчанию)");
        for (UINT i = 0; i < waveInGetNumDevs(); i++) { WAVEINCAPSW c; if (!waveInGetDevCapsW(i, &c, sizeof c)) cb_add(w, ID_MIC, c.szPname); }
        for (int i = 0; i < NLANG; i++) cb_add(w, ID_LANG, LANGS[i]);
        for (int i = 0; i < ONLINE_N; i++) cb_add(w, ID_ENG, ONLINE[i].name);
        cb_add(w, ID_UNL, L"через 5 минут простоя"); cb_add(w, ID_UNL, L"через 10 минут простоя"); cb_add(w, ID_UNL, L"через 30 минут простоя"); cb_add(w, ID_UNL, L"никогда");
        SendDlgItemMessageW(w, ID_MODE, CB_SETCURSEL, cfg.hold, 0); SendDlgItemMessageW(w, ID_STOP, CB_SETCURSEL, cfg.autostop, 0);
        SendDlgItemMessageW(w, ID_MIC, CB_SETCURSEL, cfg.mic + 1, 0); SendDlgItemMessageW(w, ID_LANG, CB_SETCURSEL, cfg.lang, 0);
        SendDlgItemMessageW(w, ID_ENG, CB_SETCURSEL, cfg.engine, 0); qual_fill();
        SendDlgItemMessageW(w, ID_UNL, CB_SETCURSEL, cfg.unload, 0);
        TabCtrl_SetCurSel(tab, curPage); online_fields(); hk_error();
        if (dlRun) { SetDlgItemTextW(w, ID_DL, L"Отменить"); }
        return 0; }
    case WM_NOTIFY: if (((NMHDR *)lp)->idFrom == ID_TAB && ((NMHDR *)lp)->code == TCN_SELCHANGE) { curPage = TabCtrl_GetCurSel(GetDlgItem(w, ID_TAB)); set_vis(); model_status(); } return 0;
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)lp); HDC dc = (HDC)wp; SetBkMode(dc, TRANSPARENT);
        if (id == ID_TRHKERR) { wchar_t t[8]; GetWindowTextW((HWND)lp, t, 8); SetTextColor(dc, !wcsncmp(t, L"Гото", 4) ? RGB(30, 130, 60) : !wcsncmp(t, L"Обыч", 4) || !wcsncmp(t, L"Соче", 4) ? GetSysColor(COLOR_GRAYTEXT) : RGB(200, 40, 40)); }
        if (id == ID_HKERR) { wchar_t t[8]; GetWindowTextW((HWND)lp, t, 8); SetTextColor(dc, !wcsncmp(t, L"Гото", 4) ? RGB(30, 130, 60) : !wcsncmp(t, L"Нажм", 4) ? GetSysColor(COLOR_GRAYTEXT) : RGB(200, 40, 40)); }
        if (id == ID_PRIV || id == ID_CMDS) SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW); }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if ((id == ID_HK || id == ID_FIXHK) && code == EN_CHANGE) { hk_changed(id); return 0; }
        if ((id == ID_TRHK || id == ID_TRSELHK) && code == EN_CHANGE) { tr_hk_changed(id); return 0; }
        if ((id == ID_KEY || id == ID_EXTRA || id == ID_MODEL) && code == EN_KILLFOCUS) { read_online_fields(); return 0; }
        if ((id == ID_TRKEY || id == ID_TRMODEL) && code == EN_KILLFOCUS) { tr_read(); return 0; }
        if ((id == ID_TRTO || id == ID_TRSVC) && code == CBN_SELCHANGE) { tr_read(); int v = (int)SendDlgItemMessageW(w, id, CB_GETCURSEL, 0, 0);
            if (id == ID_TRTO) trTo = v; else trSvc = (int)SendDlgItemMessageW(w, id, CB_GETITEMDATA, v, 0); keys_save(); tr_fields(); tray_update(); return 0; }
        if (id == ID_TRON && code == BN_CLICKED) { trOn = IsDlgButtonChecked(w, id); keys_save(); tray_update(); return 0; }
        if (id == ID_TRTEST && code == BN_CLICKED) { if (!trTesting) { tr_read(); trTesting = 1; SetDlgItemTextW(w, ID_TRSTAT, L"Перевожу…"); CloseHandle(CreateThread(0, 0, tr_test_thread, 0, 0, 0)); } return 0; }
        if (code == CBN_SELCHANGE) {
            int v = (int)SendDlgItemMessageW(w, id, CB_GETCURSEL, 0, 0);
            if (id == ID_MODE) cfg.hold = v; if (id == ID_STOP) cfg.autostop = v; if (id == ID_MIC) cfg.mic = v - 1; if (id == ID_UNL) cfg.unload = v;
            if (id == ID_LANG) { cfg.lang = v; qual_fill(); online_fields(); }
            if (id == ID_ENG) { read_online_fields(); cfg.engine = v; online_fields(); }
            if (id == ID_QUAL) { cfg.q[cfg.lang] = (int)SendDlgItemMessageW(w, ID_QUAL, CB_GETITEMDATA, v, 0); model_status(); set_vis(); }
            cfg_save(); tray_update(); return 0;
        }
        if (code == BN_CLICKED) {
            if (id == ID_BTN) { cfg.button = IsDlgButtonChecked(w, id); btn_place(); btn_show(); }
            if (id == ID_AUTO) { autostart_set(IsDlgButtonChecked(w, id)); if (packaged) CheckDlgButton(w, id, autostart_get() ? BST_CHECKED : BST_UNCHECKED); }
            if (id == ID_TIPS) cfg.showTip = IsDlgButtonChecked(w, id); if (id == ID_BEEP) { cfg.beep = IsDlgButtonChecked(w, id); beep(1); }
            if (id == ID_CAP) cfg.capStart = IsDlgButtonChecked(w, id); if (id == ID_DIG) cfg.digits = IsDlgButtonChecked(w, id);
            if (id == ID_SPC) cfg.spaceBefore = IsDlgButtonChecked(w, id); if (id == ID_VCMD) cfg.voiceCmds = IsDlgButtonChecked(w, id);
            if (id == ID_EPUN) cfg.enginePunct = IsDlgButtonChecked(w, id);
            if (id == ID_TESTM) { cfg.testModels = IsDlgButtonChecked(w, id); if (!cfg.testModels) for (int i = 0; i < NLANG; i++) if (cfg.q[i] == TIER_TEST) cfg.q[i] = 0;
                cfg_save(); hotkeys_register(); qual_fill(); model_status(); tr_tab(GetDlgItem(w, ID_TAB)); set_vis(); tray_update(); }
            if (id == ID_DICT) show_dict();
            if (id == ID_DL && cfg.engine) { if (!testing) { read_online_fields(); testing = 1; SetDlgItemTextW(w, ID_MSTAT, L"Проверяю…"); CloseHandle(CreateThread(0, 0, test_thread, 0, 0, 0)); } return 0; }
            if (id == ID_DL) { if (dlRun) dlCancel = 1; else { dl_start(cur_model()); SetDlgItemTextW(w, ID_DL, L"Отменить"); SetDlgItemTextW(w, ID_MSTAT, L"Подключаюсь…"); set_vis(); } }
            if (id == ID_DLLINK) ShellExecuteW(0, L"open", MODELS[cur_model()].page ? MODELS[cur_model()].page : MODELS[cur_model()].url, 0, 0, SW_SHOWNORMAL);
            if (id == ID_DLFILE && !dlRun) {
                wchar_t f[MAX_PATH] = L""; OPENFILENAMEW of = { sizeof of }; of.hwndOwner = w; of.lpstrFile = f; of.nMaxFile = MAX_PATH;
                of.lpstrFilter = L"Модель (*.tar.bz2, *.zip, model.int8.onnx)\0*.bz2;*.zip;*.onnx\0Все файлы\0*.*\0"; of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                of.lpstrTitle = L"Выбери скачанный файл модели";
                if (GetOpenFileNameW(&of)) { wcscpy(dlFile, f); dl_start(cur_model()); SetDlgItemTextW(w, ID_DL, L"Отменить"); SetDlgItemTextW(w, ID_MSTAT, L"Распаковываю…"); set_vis(); } }
            if (id == ID_GH) ShellExecuteW(0, L"open", L"https://github.com/aliahunovsherzod1110762001-cpu/lo-pro-", 0, 0, SW_SHOWNORMAL);
            if (id == ID_TG) ShellExecuteW(0, L"open", L"https://t.me/loproprogram", 0, 0, SW_SHOWNORMAL);
            if (id == ID_FOLDER) { wchar_t f[MAX_PATH]; data_folder(f); ShellExecuteW(0, L"open", f, 0, 0, SW_SHOWNORMAL); }
            if (id == ID_MDIR) models_move(w);
            if (id == ID_RESET && MessageBoxW(w, L"Вернуть все настройки как было после установки? Словарь и ключи останутся.", APPNAME, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                int wel = cfg.welcomed; cfg_defaults(); cfg.welcomed = wel; cfg_save(); hotkeys_register(); btn_show(); tray_update(); DestroyWindow(w); show_settings(0); return 0; }
            if (id == ID_UNINST) { uninstall_run(); return 0; }
            if (id == IDOK || id == IDCANCEL) { read_online_fields(); DestroyWindow(w); }
            cfg_save(); return 0;
        }
        break; }
    case WM_CLOSE: read_online_fields(); DestroyWindow(w); return 0;
    case WM_DESTROY: hSet = 0; nctl = 0; return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static HWND make_win(const wchar_t *cls, const wchar_t *title, int w, int h) {
    RECT r = { 0, 0, S(w), S(h) }; DWORD st = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; AdjustWindowRectEx(&r, st, 0, WS_EX_CONTROLPARENT);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); int W = r.right - r.left, H = r.bottom - r.top;
    HWND x = CreateWindowExW(WS_EX_CONTROLPARENT, cls, title, st, (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, 0, 0, hInst, 0);
    ShowWindow(x, SW_SHOW); SetForegroundWindow(x); return x;
}
static void show_settings(int page) {
    if (hSet) { if (page != curPage) { curPage = page; TabCtrl_SetCurSel(GetDlgItem(hSet, ID_TAB), page); set_vis(); model_status(); } ShowWindow(hSet, SW_RESTORE); SetForegroundWindow(hSet); return; }
    curPage = page; make_win(L"DiktSet", SHORTNAME L" — настройки", 540, 576);
}

static LRESULT CALLBACK dict_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == DM_GETDEFID) return MAKELONG(IDOK, DC_HASDEFID);
    switch (m) {
    case WM_CREATE: {
        wchar_t fk[64], s[400]; hk_name(cfg.fixMod, cfg.fixVk, fk, 64);
        swprintf(s, 400, L"Здесь то, чему Аудиоклавиатура научилась. Слева что она слышит, справа что писать. "
            L"Учится сама: продиктовал, увидел ошибку, нажал %ls и исправил. Можно дописывать и вручную.", fk);
        HWND l = CreateWindowExW(0, L"STATIC", s, WS_CHILD | WS_VISIBLE, S(16), S(12), S(528), S(52), w, 0, hInst, 0); SendMessageW(l, WM_SETFONT, (WPARAM)fUi, 0);
        HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP, S(16), S(68), S(528), S(300), w, (HMENU)ID_TEXT, hInst, 0);
        SendMessageW(e, WM_SETFONT, (WPARAM)fUi, 0); SendMessageW(e, EM_SETLIMITTEXT, 1 << 18, 0);
        HWND b1 = CreateWindowExW(0, L"BUTTON", L"Сохранить", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP, S(336), S(380), S(100), S(30), w, (HMENU)IDOK, hInst, 0);
        HWND b2 = CreateWindowExW(0, L"BUTTON", L"Закрыть", WS_CHILD | WS_VISIBLE | WS_TABSTOP, S(444), S(380), S(100), S(30), w, (HMENU)IDCANCEL, hInst, 0);
        SendMessageW(b1, WM_SETFONT, (WPARAM)fUi, 0); SendMessageW(b2, WM_SETFONT, (WPARAM)fUi, 0);
        static wchar_t b[1 << 18]; tx_rules_save(b, 1 << 18);
        static wchar_t c[1 << 18]; int o = 0; for (wchar_t *p = b; *p && o < (1 << 18) - 2; p++) { if (*p == L'\n') c[o++] = L'\r'; c[o++] = *p; } c[o] = 0;
        SetWindowTextW(e, c); hDict = w; return 0; }
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)wp, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { int n = GetWindowTextLengthW(GetDlgItem(w, ID_TEXT)); wchar_t *b = malloc((n + 1) * 2); GetDlgItemTextW(w, ID_TEXT, b, n + 1);
            for (wchar_t *p = b, *q = b;; p++) { if (*p != L'\r') *q++ = *p; if (!*p) break; }
            tx_rules_load(b); dict_save(); free(b); wchar_t s[64]; swprintf(s, 64, L"Сохранено. Правил: %d", tx_rules_count()); SetWindowTextW(w, s); return 0; }
        if (LOWORD(wp) == IDCANCEL) { DestroyWindow(w); return 0; }
        break;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY: hDict = 0; return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static void show_dict(void) { if (hDict) { SetForegroundWindow(hDict); return; } make_win(L"DiktDict", SHORTNAME L" — словарь и обучение", 560, 424); }

static void do_fix(HWND w, int retype) {
    int n = GetWindowTextLengthW(GetDlgItem(w, ID_TEXT)); wchar_t *fixed = malloc((n + 1) * 2), info[1024];
    GetDlgItemTextW(w, ID_TEXT, fixed, n + 1); for (wchar_t *p = fixed, *q = fixed;; p++) { if (*p != L'\r') *q++ = *p; if (!*p) break; }
    int k = tx_learn(lastShown, fixed, info, 1024); if (k) dict_save();
    DestroyWindow(w);
    if (retype && wcscmp(fixed, lastShown) && IsWindow(lastTarget) && !target_blocked(lastTarget)) {
        SetForegroundWindow(lastTarget); Sleep(120);
        static wchar_t b[8192]; int o = 0, lead = lastTyped[0] == L' ';
        for (int i = 0; i < lastLen; i++) b[o++] = K_BACK;
        if (lead) b[o++] = L' '; for (wchar_t *p = fixed; *p && o < 8000; p++) b[o++] = *p;
        send_text(b, o);
        swprintf(lastTyped, 4096, L"%ls%ls", lead ? L" " : L"", fixed); lastLen = (int)wcslen(lastTyped); wcscpy(lastShown, fixed);
        size_t L = wcslen(fixed); tst.needSpace = 1; tst.capNext = L && (fixed[L - 1] == L'.' || fixed[L - 1] == L'!' || fixed[L - 1] == L'?');
    }
    wchar_t s[1200]; if (k) swprintf(s, 1200, L"Запомнил: %ls", info); else wcscpy(s, L"Исправил. Новых слов для словаря тут нет: знаки и заглавные я ставлю по командам.");
    tip(s, 4000); free(fixed);
}
static LRESULT CALLBACK fix_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == DM_GETDEFID) return MAKELONG(IDOK, DC_HASDEFID);
    switch (m) {
    case WM_CREATE: {
        struct { const wchar_t *c, *t; DWORD st; int x, y, w, h, id; } C[] = {
            { L"STATIC", L"Исправь, как должно быть. Аудиоклавиатура заменит текст и запомнит ошибку, чтобы в следующий раз написать правильно.", 0, 16, 12, 488, 40, -1 },
            { L"EDIT", lastShown, WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, 16, 56, 488, 84, ID_TEXT },
            { L"BUTTON", L"Исправить и запомнить", BS_DEFPUSHBUTTON | WS_TABSTOP, 16, 152, 200, 30, IDOK },
            { L"BUTTON", L"Только запомнить", WS_TABSTOP, 224, 152, 150, 30, ID_LEARN },
            { L"BUTTON", L"Отмена", WS_TABSTOP, 404, 152, 100, 30, IDCANCEL } };
        for (int i = 0; i < 5; i++) { HWND c = CreateWindowExW(0, C[i].c, C[i].t, WS_CHILD | WS_VISIBLE | C[i].st, S(C[i].x), S(C[i].y), S(C[i].w), S(C[i].h), w, (HMENU)(INT_PTR)C[i].id, hInst, 0); SendMessageW(c, WM_SETFONT, (WPARAM)fUi, 0); }
        hFix = w; SetFocus(GetDlgItem(w, ID_TEXT)); SendDlgItemMessageW(w, ID_TEXT, EM_SETSEL, 0, -1); return 0; }
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)wp, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { do_fix(w, 1); return 0; }
        if (LOWORD(wp) == ID_LEARN) { do_fix(w, 0); return 0; }
        if (LOWORD(wp) == IDCANCEL) { DestroyWindow(w); if (IsWindow(lastTarget)) SetForegroundWindow(lastTarget); return 0; }
        break;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY: hFix = 0; return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static void show_fix(void) {
    if (!lastLen) { wchar_t fk[64], s[200]; hk_name(cfg.fixMod, cfg.fixVk, fk, 64); swprintf(s, 200, L"Сначала продиктуй что-нибудь, потом %ls исправит последнюю фразу.", fk); tip(s, 3000); return; }
    if (hFix) { SetForegroundWindow(hFix); return; }
    make_win(L"DiktFix", SHORTNAME L" — исправить", 520, 196);
}

/* ---------- главное окно ---------- */
static void tray_add(void) {
    nid = (NOTIFYICONDATAW){ sizeof nid }; nid.hWnd = hMain; nid.uID = 1; nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = icoIdle; Shell_NotifyIconW(NIM_ADD, &nid); tray_update();
}
static LRESULT CALLBACK main_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == msgTaskbar && m) { tray_add(); return 0; }
    switch (m) {
    case WM_HOTKEY:
        /* Alt без Ctrl: Windows после отпускания Alt открыла бы меню программы.
           Пустая клавиша между нажатием и отпусканием Alt это отменяет. */
        if ((GetAsyncKeyState(VK_MENU) & 0x8000) && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
            INPUT k[2] = {0}; k[0].type = k[1].type = INPUT_KEYBOARD; k[0].ki.wVk = k[1].ki.wVk = 0xE8; k[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, k, sizeof(INPUT)); }
        if (wp == HK_FIX) { show_fix(); return 0; }
        if ((wp == HK_TR || wp == HK_TRSEL) && !cfg.testModels) return 0;
        if (wp == HK_TRSEL) { sel_start(); return 0; }
        if (!wantListen) InterlockedExchange(&trSession, wp == HK_TR);   /* чем начали — так и работает до конца диктовки */
        holdVk = wp == HK_TR ? trHotVk : cfg.hotVk;
        if (cfg.hold) { if (!wantListen) { start_listen(); holdStart = GetTickCount(); SetTimer(w, TM_HOLD, 40, 0); } else stop_listen(); }
        else toggle();
        return 0;
    case WM_TIMER:
        if (wp == TM_TYPE) flush_queue();
        if (wp == TM_SEL || wp == TM_SEL2 || wp == TM_SELRST) { sel_timer((int)wp); return 0; }
        if (wp == TM_HOLD && !(GetAsyncKeyState(holdVk ? holdVk : cfg.hotVk) & 0x8000) && GetTickCount() - holdStart > 250) { KillTimer(w, TM_HOLD); stop_listen(); }
        if (wp == TM_ANIM) { float t = state == ST_LISTEN ? level / 100.f : state == ST_LOAD ? .25f + .2f * sinf(GetTickCount() / 150.f) : 0;
            glow += (t - glow) * .35f; btn_draw(); if (state != ST_LISTEN && state != ST_LOAD && glow < .01f) { glow = 0; btn_draw(); KillTimer(w, TM_ANIM); } }
        if (wp == TM_TIP && tipUntil && GetTickCount() > tipUntil) { ShowWindow(hTip, SW_HIDE); KillTimer(w, TM_TIP); }
        if (wp == TM_IDLE && state == ST_ERROR && GetTickCount() - stateTick > 6000) { KillTimer(w, TM_IDLE); set_state(ST_IDLE); }
        if (wp == TM_WAV) { KillTimer(w, TM_WAV); start_listen(); }
        if (wp == TM_ECO && !wantListen && !pending) { KillTimer(w, TM_ECO); eco(1); }
        return 0;
    case WM_LEVEL: level = (int)wp; return 0;
    case WM_PARTIAL: { wchar_t *t = (wchar_t *)lp; if (wantListen) tip(t, 0); free(t); return 0; }
    case WM_FINAL: { wchar_t *t = (wchar_t *)lp; on_final(t, (int)wp); free(t); return 0; }
    case WM_SELDONE: sel_done((int)wp, (wchar_t *)lp); return 0;
    case WM_TRDONE: { wchar_t *t = (wchar_t *)lp; int n = (int)wcslen(t); if (n) type_out((HWND)wp, t, n, 0); free(t);
        if (!InterlockedDecrement(&pending)) PostMessageW(w, WM_STATE, ST_IDLE, 1); return 0; }
    case WM_ONERR: { wchar_t *t = (wchar_t *)lp, s[600]; if (wp == 2) wcsncpy(s, t, 599), s[599] = 0; else if (wp) swprintf(s, 600, L"%ls. Пишу быстрой моделью.", t); else swprintf(s, 600, L"%ls: %ls. Пишу офлайн.", ONLINE[cfg.engine].name, t); tip(s, 6000); free(t); return 0; }
    case WM_TRTESTED: { wchar_t *t = (wchar_t *)lp; trTesting = 0; if (hSet) SetDlgItemTextW(hSet, ID_TRSTAT, t); free(t); return 0; }
    case WM_TESTED: { wchar_t *t = (wchar_t *)lp; testing = 0; if (hSet) SetDlgItemTextW(hSet, ID_MSTAT, t); free(t); return 0; }
    case WM_STATE:
        if (wp == ST_IDLE) SetTimer(w, TM_ECO, 5000, 0);
        if (wp == ST_ERROR) { wchar_t *t = (wchar_t *)lp; tip(t, 8000); free(t); set_state(ST_ERROR); SetTimer(w, TM_IDLE, 1000, 0); return 0; }
        if (wp == ST_LOAD) { set_state(ST_LOAD); tip(L"Готовлю распознавание… Можно уже говорить.", 0); return 0; }
        if (wp == ST_IDLE) {
            if (wantListen) return 0;
            if (state != ST_ERROR) set_state(ST_IDLE);
            if (pending) tip(L"Распознаю…", 0); else if (!tipUntil) tip(lp ? L"Готово" : L"Остановил", 900);
            KillTimer(w, TM_HOLD); return 0; }
        if (wantListen) set_state(ST_LISTEN); return 0;
    case WM_DLPROG: {
        wchar_t s[160];
        if (wp <= 100) swprintf(s, 160, L"Скачиваю модель: %d%% (%d МБ)", (int)wp, (int)lp);
        else if (wp == 101) swprintf(s, 160, L"Распаковываю: %d%%. Это пара минут.", (int)lp);
        else if (wp == 200) { wcscpy(s, L"Модель готова, можно диктовать."); modelIdx = -1; if (model) { vModelFree(model); model = 0; } }
        else if (wp == 202) wcscpy(s, L"Скачивание отменено.");
        else wcsncpy(s, dlErr[0] ? dlErr : L"Не получилось скачать.", 159), s[159] = 0;
        if (hSet) {
            if (wp >= 200) { model_status(); set_vis(); }
            if (wp != 202 || 1) SetDlgItemTextW(hSet, ID_MSTAT, wp == 201 ? dlErr : s);   // ошибку оставляем на виду
            SetDlgItemTextW(hSet, ID_DL, wp < 200 ? L"Отменить" : wp == 201 ? L"Ещё раз" : cfg.engine ? L"Проверить" : L"Скачать");
        }
        if (wp >= 200) tip(wp == 201 ? dlErr : s, wp == 201 ? 8000 : 4000);
        return 0; }
    case WM_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_LBUTTONUP) menu(w);
        if (LOWORD(lp) == WM_LBUTTONDBLCLK) show_settings(0);
        return 0;
    case WM_SHOWSET: show_settings(0); return 0;
    case WM_QUITAPP: DestroyWindow(w); return 0;
    case WM_DESTROY: wantListen = 0; SetEvent(evWake); Shell_NotifyIconW(NIM_DELETE, &nid); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

/* ---------- удаление ---------- */
static void shortcut_path(int csidl, wchar_t *o, const wchar_t *name) { wchar_t p[MAX_PATH]; o[0] = 0; if (!SHGetFolderPathW(0, csidl, 0, 0, p)) swprintf(o, MAX_PATH, L"%ls\\%ls.lnk", p, name); }
static int uninstall(void) {
    if (MessageBoxW(0, L"Удалить Аудиоклавиатуру с этого компьютера?", APPNAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
    int keep = MessageBoxW(0, L"Оставить твой словарь и настройки? Тогда при новой установке Аудиоклавиатура всё вспомнит.", APPNAME, MB_YESNO | MB_ICONQUESTION) == IDYES;
    HWND o = FindWindowW(L"DiktMain", 0); if (o) { PostMessageW(o, WM_QUITAPP, 0, 0); for (int i = 0; i < 40 && FindWindowW(L"DiktMain", 0); i++) Sleep(100); }
    autostart_set(0);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Diktovka");
    wchar_t p[MAX_PATH]; const wchar_t *nm[] = { APPNAME, L"Диктовка" }; int cs[] = { CSIDL_PROGRAMS, CSIDL_DESKTOPDIRECTORY };
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) { shortcut_path(cs[j], p, nm[i]); DeleteFileW(p); }
    ini_gets(L"modelsDir", modelsDir, MAX_PATH);
    if (modelsDir[0]) for (int i = 1; i < NMODELS; i++) { wchar_t d[MAX_PATH]; swprintf(d, MAX_PATH, L"%ls\\%ls", modelsDir, MODELS[i].dir); if (model_files_in(i, d)) rmtree(d); }
    rmtree(dirLocal); if (!keep) rmtree(dirData);
    // всё, кроме самой программы, удаляем сразу; её саму сотрёт cmd, когда мы закроемся
    wchar_t self[MAX_PATH], pat[MAX_PATH], f[MAX_PATH]; GetModuleFileNameW(0, self, MAX_PATH); swprintf(pat, MAX_PATH, L"%ls\\*", dirExe);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) { do { if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue; swprintf(f, MAX_PATH, L"%ls\\%ls", dirExe, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) rmtree(f); else if (_wcsicmp(f, self)) DeleteFileW(f); } while (FindNextFileW(h, &fd)); FindClose(h); }
    MessageBoxW(0, SHORTNAME L" удалена.", APPNAME, MB_ICONINFORMATION);
    wchar_t cmd[MAX_PATH * 3]; swprintf(cmd, MAX_PATH * 3, L"cmd.exe /c ping -n 3 127.0.0.1 >nul & del /f /q \"%ls\" & rmdir \"%ls\"", self, dirExe);
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    if (CreateProcessW(0, cmd, 0, 0, 0, CREATE_NO_WINDOW, 0, tmp, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cmdLine, int show) {
    (void)hp; (void)show; (void)cmdLine; hInst = hi;
    { wchar_t e[16]; if (GetEnvironmentVariableW(L"DIKT_UNLOAD_SEC", e, 16)) unloadTestSec = _wtoi(e); }
    GetModuleFileNameW(0, dirExe, MAX_PATH); *wcsrchr(dirExe, L'\\') = 0;
    wchar_t ad[MAX_PATH]; GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH); swprintf(dirData, MAX_PATH, L"%ls\\Diktovka", ad); CreateDirectoryW(dirData, 0);
    GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH); swprintf(dirLocal, MAX_PATH, L"%ls\\Diktovka", ad);
    swprintf(iniPath, MAX_PATH, L"%ls\\settings.ini", dirData); swprintf(dictPath, MAX_PATH, L"%ls\\slovar.txt", dirData);
    pkg_detect();
    int argc; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc); int tray = packaged && just_logged_on();
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"--uninstall") && !packaged) return uninstall();
        if (!wcscmp(argv[i], L"--tray")) tray = 1;
        if (!wcscmp(argv[i], L"--download") && i + 1 < argc) {   /* для проверки: скачать модель N без окна */
            cfg_load(); dlRun = 1; download((void *)(INT_PTR)_wtoi(argv[++i]));
            wchar_t lp[MAX_PATH]; swprintf(lp, MAX_PATH, L"%ls\\test.log", dirData); FILE *f = _wfopen(lp, L"w, ccs=UTF-8");
            if (f) { fwprintf(f, L"download %ls ok=%d err=%ls\n", argv[i], model_ok(_wtoi(argv[i])), dlErr); fclose(f); } return 0; }
        if (!wcscmp(argv[i], L"--wav") && i + 1 < argc) { wavTest = argv[++i]; wchar_t lp[MAX_PATH]; swprintf(lp, MAX_PATH, L"%ls\\test.log", dirData); dbg = _wfopen(lp, L"w"); }
    }
    HANDLE mx = CreateMutexW(0, TRUE, L"Local\\LoProDiktovka");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND o = FindWindowW(L"DiktMain", 0); wchar_t t[64] = L""; if (o) GetWindowTextW(o, t, 64);
        if (o && wcscmp(t, APPNAME L" " VERSION)) {   // работает другая версия (старая после обновления): закрываем её и работаем сами
            DWORD pid = 0; GetWindowThreadProcessId(o, &pid); HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, 0, pid);
            PostMessageW(o, WM_QUITAPP, 0, 0);
            if (p) { if (WaitForSingleObject(p, 8000) == WAIT_TIMEOUT) TerminateProcess(p, 0); WaitForSingleObject(p, 3000); CloseHandle(p); }
            WaitForSingleObject(mx, 5000);
        } else { if (o && !tray) PostMessageW(o, WM_SHOWSET, 0, 0); return 0; }
    }
    /* Программа никогда не должна тормозить другие программы: все её потоки (и потоки распознавания внутри библиотек)
       получают приоритет ниже обычного. Окно и горячие клавиши остаются отзывчивыми. */
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    SetProcessDPIAware(); cfg_load(); dict_load();
    HDC dc = GetDC(0); dpi = GetDeviceCaps(dc, LOGPIXELSY) / 96.0; ReleaseDC(0, dc);
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES | ICC_TAB_CLASSES | ICC_HOTKEY_CLASS }; InitCommonControlsEx(&icc);
    fUi = CreateFontW(-S(14), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fTip = CreateFontW(-S(16), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fHead = CreateFontW(-S(22), 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    { int sm = GetSystemMetrics(SM_CXSMICON);   // значки трея в фирменном стиле: обычный, «слушаю», «готовлюсь»
      icoIdle = LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, sm, sm, 0); icoRec = LoadImageW(hi, MAKEINTRESOURCEW(3), IMAGE_ICON, sm, sm, 0); icoLoad = LoadImageW(hi, MAKEINTRESOURCEW(4), IMAGE_ICON, sm, sm, 0);
      if (!icoIdle) icoIdle = make_icon(sm, ST_IDLE); if (!icoRec) icoRec = make_icon(sm, ST_LISTEN); if (!icoLoad) icoLoad = icoIdle; }
    toneOn = make_tone(660, 990); toneOff = make_tone(880, 560);
    HICON big = LoadIconW(hi, MAKEINTRESOURCEW(1));
    WNDCLASSEXW wc = { sizeof wc, 0, main_proc, 0, 0, hi, big, LoadCursorW(0, IDC_ARROW), 0, 0, L"DiktMain", big };
    RegisterClassExW(&wc);
    wc.lpfnWndProc = btn_proc; wc.lpszClassName = L"DiktBtn"; wc.hCursor = LoadCursorW(0, IDC_HAND); RegisterClassExW(&wc);
    wc.lpfnWndProc = tip_proc; wc.lpszClassName = L"DiktTip"; wc.hCursor = LoadCursorW(0, IDC_ARROW); RegisterClassExW(&wc);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpfnWndProc = set_proc; wc.lpszClassName = L"DiktSet"; RegisterClassExW(&wc);
    wc.lpfnWndProc = dict_proc; wc.lpszClassName = L"DiktDict"; RegisterClassExW(&wc);
    wc.lpfnWndProc = fix_proc; wc.lpszClassName = L"DiktFix"; RegisterClassExW(&wc);
    hMain = CreateWindowExW(0, L"DiktMain", APPNAME L" " VERSION, WS_OVERLAPPED, 0, 0, 0, 0, 0, 0, hi, 0);
    msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");
    hTip = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT, L"DiktTip", L"", WS_POPUP, 0, 0, 10, 10, 0, 0, hi, 0);
    SetLayeredWindowAttributes(hTip, 0, 236, LWA_ALPHA);
    hBtn = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"DiktBtn", APPNAME, WS_POPUP, 0, 0, BTN(), BTN(), 0, 0, hi, 0);
    btn_place(); btn_show();
    tray_add();
    if (!vosk_load()) { MessageBoxW(0, L"Не найдена libvosk.dll. Переустанови Аудиоклавиатуру.", APPNAME, MB_ICONERROR); return 1; }
    InitializeCriticalSection(&jobLock); evJob = CreateEventW(0, 0, 0, 0); CloseHandle(CreateThread(0, 0, online_worker, 0, 0, 0));
    InitializeCriticalSection(&trLock); evTr = CreateEventW(0, 0, 0, 0); CloseHandle(CreateThread(0, 0, tr_worker, 0, 0, 0));
    evWake = CreateEventW(0, 0, 0, 0); CloseHandle(CreateThread(0, 0, engine, 0, 0, 0));
    hotkeys_register(); SetTimer(hMain, TM_ECO, 5000, 0);
    wchar_t hk[64], s[400]; hk_name(cfg.hotMod, cfg.hotVk, hk, 64);
    if (!hk_main_ok) { swprintf(s, 400, L"Сочетание %ls занято другой программой. Выбери другое в настройках.", hk); tip(s, 8000); show_settings(0); }
    else if (!cfg.welcomed) {
        cfg.welcomed = 1; cfg_save();
        if (packaged && MessageBoxW(0, L"Запускать " APPNAME L" вместе с Windows?\n\nТогда горячая клавиша будет работать сразу после входа в Windows. "
                                       L"Это можно изменить потом в настройках.", APPNAME, MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) == IDYES) startup_task(1);
        swprintf(s, 400, SHORTNAME L" работает. Встань в любое поле ввода, нажми %ls и говори. Если сочетание неудобно, смени его в настройках. Чтобы распознавала лучше, скачай GigaAM v4: значок микрофона возле часов → «Распознавать лучше».", hk); tip(s, 12000);
    }
    if (packaged && !tray && hk_main_ok) show_settings(0);   /* из магазина: открыли из меню «Пуск» — показываем окно */
    if (wavTest) SetTimer(hMain, TM_WAV, 1500, 0);
    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0)) {
        HWND a = GetActiveWindow();
        if (a && (a == hSet || a == hDict || a == hFix) && IsDialogMessageW(a, &msg)) continue;
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    ReleaseMutex(mx); return 0;
}
