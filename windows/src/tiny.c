/* TinyASR (Telegram, Apache-2.0): маленькие модели на 75 языков. Тестовый режим. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tinyasr.h"
#include "tiny.h"

typedef struct { tinyasr_models *m; char lang[32]; } Tiny;

static void w2u(const wchar_t *w, char *u, int n) { WideCharToMultiByte(CP_UTF8, 0, w, -1, u, n, NULL, NULL); }

void *tiny_open(const wchar_t *dir, const wchar_t *lang, int threads, wchar_t *err, int errn) {
    char a[MAX_PATH * 3], v[MAX_PATH * 3], e[512] = "";
    wchar_t p[MAX_PATH];
    swprintf(p, MAX_PATH, L"%ls\\model.tzf", dir); w2u(p, a, sizeof a);
    swprintf(p, MAX_PATH, L"%ls\\silero_vad.onnx", dir); w2u(p, v, sizeof v);
    tinyasr_models *m = tinyasr_load_file(a, v, e, sizeof e);
    if (!m) { if (err) MultiByteToWideChar(CP_UTF8, 0, e, -1, err, errn); return NULL; }
    tinyasr_set_threads(m, threads < 1 ? 1 : threads);
    Tiny *t = calloc(1, sizeof *t); t->m = m; w2u(lang, t->lang, sizeof t->lang);
    return t;
}

void tiny_close(void *h) { Tiny *t = h; if (!t) return; tinyasr_free(t->m); free(t); }

/* достаёт значения "text":"..." из JSON-массива слов и склеивает их через пробел */
static void add_words(const char *j, char **out, size_t *len, size_t *cap) {
    for (const char *p = j; (p = strstr(p, "\"text\":\"")); ) {
        p += 8;
        char w[1024]; size_t k = 0;
        while (*p && *p != '"' && k < sizeof w - 8) {
            if (*p == '\\' && p[1]) {
                p++;
                if (*p == 'n') w[k++] = '\n';
                else if (*p == 't') w[k++] = ' ';
                else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                    char hx[5] = { p[1], p[2], p[3], p[4], 0 }; unsigned c = (unsigned)strtoul(hx, NULL, 16); p += 4;
                    wchar_t wc[2] = { (wchar_t)c, 0 }; k += WideCharToMultiByte(CP_UTF8, 0, wc, 1, w + k, 6, NULL, NULL);
                } else w[k++] = *p;
                p++;
            } else w[k++] = *p++;
        }
        w[k] = 0;
        if (!k) continue;
        if (*len + k + 2 >= *cap) { *cap = (*cap + k + 2) * 2; *out = realloc(*out, *cap); }
        int nl = (*len && (*out)[*len - 1] == '\n') || w[0] == '\n';
        if (*len && !nl) (*out)[(*len)++] = ' ';
        memcpy(*out + *len, w, k); *len += k; (*out)[*len] = 0;
    }
}

wchar_t *tiny_run(void *h, const short *pcm, int n) {
    Tiny *t = h; if (!t || n <= 0) return NULL;
    char e[256];
    tinyasr_file *f = tinyasr_file_new(t->m, t->lang, 0, e, sizeof e);
    if (!f) return NULL;
    float *x = malloc(sizeof(float) * (size_t)n); if (!x) { tinyasr_file_free(f); return NULL; }
    for (int i = 0; i < n; i++) x[i] = pcm[i] / 32768.0f;
    size_t len = 0, cap = 256; char *s = malloc(cap); s[0] = 0;
    const char *j;
    tinyasr_file_push(f, x, (size_t)n);
    while ((j = tinyasr_file_next(f))) add_words(j, &s, &len, &cap);
    tinyasr_file_finish(f);
    while ((j = tinyasr_file_next(f))) add_words(j, &s, &len, &cap);
    tinyasr_file_free(f); free(x);
    int wn = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc(sizeof(wchar_t) * (wn ? wn : 1)); w[0] = 0;
    if (wn) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, wn);
    free(s);
    return w;
}
