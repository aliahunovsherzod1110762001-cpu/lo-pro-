// Распаковка .tar.bz2 своими силами (libbzip2), без tar.exe.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "bz2/bzlib.h"
#include "untar.h"
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
static FILE *wopen(const wchar_t *p, const wchar_t *m) { return _wfopen(p, m); }
static void wmk(const wchar_t *p) { CreateDirectoryW(p, 0); }
#define SEP L'\\'
#else
#include <sys/stat.h>
static FILE *wopen(const wchar_t *p, const wchar_t *m) { char a[4096], b[8]; wcstombs(a, p, 4096); wcstombs(b, m, 8); return fopen(a, b); }
static void wmk(const wchar_t *p) { char a[4096]; wcstombs(a, p, 4096); mkdir(a, 0755); }
#define SEP L'/'
#endif

static void mkdirs(wchar_t *p, size_t from) { for (size_t i = from; p[i]; i++) if (p[i] == SEP) { p[i] = 0; wmk(p); p[i] = SEP; } }
static unsigned long long oct(const char *s, int n) { unsigned long long v = 0; for (int i = 0; i < n && s[i]; i++) if (s[i] >= '0' && s[i] <= '7') v = v * 8 + (s[i] - '0'); return v; }

typedef struct { const wchar_t *dir; char hdr[512]; int hn; unsigned long long left, pad; FILE *out; int skip, err; char name[1024], next[1024];
                 char *pax; size_t paxn, paxcap; int mode; /* 0 заголовок, 1 данные, 2 pax, 3 длинное имя, 4 выравнивание */ } T;

static void open_entry(T *t, const char *nm, int type, unsigned long long size) {
    const char *n = t->next[0] ? t->next : nm; char name[1024]; snprintf(name, sizeof name, "%s", n); t->next[0] = 0;
    while (!strncmp(name, "./", 2)) memmove(name, name + 2, strlen(name) - 1);
    const char *base = strrchr(name, '/'); base = base ? base + 1 : name;
    t->out = NULL; t->skip = 1;
    if (!name[0] || strstr(name, "..") || !strncmp(base, "._", 2) || strstr(name, "__MACOSX")) return;   // мусор от macOS
    wchar_t rel[1024], full[2048]; mbstowcs(rel, name, 1024);
#ifdef _WIN32
    MultiByteToWideChar(CP_UTF8, 0, name, -1, rel, 1024);
#endif
    for (wchar_t *p = rel; *p; p++) if (*p == L'/') *p = SEP;
    swprintf(full, 2048, L"%ls%lc%ls", t->dir, SEP, rel);
    size_t from = wcslen(t->dir) + 1;
    if (type == '5') { mkdirs(full, from); size_t L = wcslen(full); if (L && full[L - 1] != SEP) wmk(full); return; }
    if (type != '0' && type != 0) return;
    mkdirs(full, from); t->out = wopen(full, L"wb"); if (!t->out) t->err = 1; t->skip = 0; (void)size;
}
static void feed(T *t, const char *d, size_t n) {
    while (n && !t->err) {
        if (t->mode == 0) {
            size_t k = 512 - t->hn; if (k > n) k = n; memcpy(t->hdr + t->hn, d, k); t->hn += (int)k; d += k; n -= k;
            if (t->hn < 512) return; t->hn = 0;
            int zero = 1; for (int i = 0; i < 512; i++) if (t->hdr[i]) { zero = 0; break; } if (zero) continue;
            char nm[260]; char pre[156]; memcpy(pre, t->hdr + 345, 155); pre[155] = 0; char raw[101]; memcpy(raw, t->hdr, 100); raw[100] = 0;
            if (pre[0] && !memcmp(t->hdr + 257, "ustar", 5)) snprintf(nm, sizeof nm, "%s/%s", pre, raw); else snprintf(nm, sizeof nm, "%s", raw);
            unsigned long long size = oct(t->hdr + 124, 12); int type = t->hdr[156];
            t->left = size; t->pad = (512 - size % 512) % 512;
            if (type == 'x' || type == 'L') { t->mode = type == 'x' ? 2 : 3; t->paxn = 0; if (t->paxcap < size + 1) { t->paxcap = size + 1; t->pax = realloc(t->pax, t->paxcap); } }
            else { open_entry(t, nm, type, size); t->mode = 1; }
            if (!size) { if (t->mode == 1 && t->out) { fclose(t->out); t->out = NULL; } if (t->mode == 2 || t->mode == 3) { t->pax[0] = 0; } t->mode = 0; }
            continue;
        }
        if (t->mode >= 1 && t->mode <= 3) {
            size_t k = t->left < n ? (size_t)t->left : n;
            if (t->mode == 1) { if (t->out && fwrite(d, 1, k, t->out) != k) t->err = 1; }
            else { memcpy(t->pax + t->paxn, d, k); t->paxn += k; }
            t->left -= k; d += k; n -= k;
            if (!t->left) {
                if (t->mode == 1 && t->out) { fclose(t->out); t->out = NULL; }
                if (t->mode == 2) { t->pax[t->paxn] = 0; char *p = t->pax;   // записи pax: "длина ключ=значение\n"
                    while (p < t->pax + t->paxn) { long L = strtol(p, NULL, 10); if (L <= 0) break; char *sp = strchr(p, ' '); if (!sp) break;
                        if (!strncmp(sp + 1, "path=", 5)) { int vl = (int)(p + L - (sp + 6) - 1); if (vl > 1000) vl = 1000; memcpy(t->next, sp + 6, vl); t->next[vl] = 0; }
                        p += L; } }
                if (t->mode == 3) { size_t vl = t->paxn < 1000 ? t->paxn : 1000; memcpy(t->next, t->pax, vl); t->next[vl] = 0; }
                t->mode = t->pad ? 4 : 0;
            }
            continue;
        }
        if (t->mode == 4) { size_t k = t->pad < n ? (size_t)t->pad : n; t->pad -= k; d += k; n -= k; if (!t->pad) t->mode = 0; }
    }
}
int untar_bz2(const wchar_t *file, const wchar_t *dir, volatile long *cancel, void (*progress)(int pct)) {
    FILE *f = wopen(file, L"rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long long total = ftell(f); fseek(f, 0, SEEK_SET);
    T *t = calloc(1, sizeof *t); t->dir = dir;
    bz_stream z; memset(&z, 0, sizeof z); int ok = BZ2_bzDecompressInit(&z, 0, 0) == BZ_OK, last = -1;
    static char in[1 << 16], out[1 << 18]; long long done = 0;
    while (ok && !t->err && !(cancel && *cancel)) {
        if (!z.avail_in) { size_t r = fread(in, 1, sizeof in, f); if (!r) break; z.next_in = in; z.avail_in = (unsigned)r; done += r;
            int p = total ? (int)(done * 100 / total) : 0; if (progress && p != last) { progress(p); last = p; } }
        z.next_out = out; z.avail_out = sizeof out;
        int r = BZ2_bzDecompress(&z);
        feed(t, out, sizeof out - z.avail_out);
        if (r == BZ_STREAM_END) {   // файл может состоять из нескольких потоков bzip2
            unsigned ai = z.avail_in; char *ni = z.next_in; BZ2_bzDecompressEnd(&z); memset(&z, 0, sizeof z);
            if (BZ2_bzDecompressInit(&z, 0, 0) != BZ_OK) { ok = 0; break; } z.next_in = ni; z.avail_in = ai;
            if (!ai && feof(f)) break;
        } else if (r != BZ_OK) ok = 0;
    }
    BZ2_bzDecompressEnd(&z); if (t->out) fclose(t->out); fclose(f);
    ok = ok && !t->err && !(cancel && *cancel); free(t->pax); free(t); return ok;
}
void bz_internal_error(int c){ (void)c; }
