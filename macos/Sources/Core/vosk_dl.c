// Vosk: быстрое распознавание без интернета и определение конца фразы.
#include <dlfcn.h>
#include "core.h"

static void *(*p_model_new)(const char *);
static void (*p_model_free)(void *);
static void *(*p_rec_new)(void *, float);
static void (*p_rec_free)(void *);
static int (*p_accept)(void *, const char *, int);
static const char *(*p_result)(void *);
static const char *(*p_partial)(void *);
static const char *(*p_final)(void *);
static void (*p_log)(int);

int vk_load(const char *path) {
    static int ok = -1; if (ok >= 0) return ok; ok = 0;
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL); if (!h) return 0;
#define G(v, n) *(void **)(&v) = dlsym(h, n); if (!v) return 0;
    G(p_model_new, "vosk_model_new") G(p_model_free, "vosk_model_free") G(p_rec_new, "vosk_recognizer_new") G(p_rec_free, "vosk_recognizer_free")
    G(p_accept, "vosk_recognizer_accept_waveform") G(p_result, "vosk_recognizer_result") G(p_partial, "vosk_recognizer_partial_result")
    G(p_final, "vosk_recognizer_final_result") G(p_log, "vosk_set_log_level")
#undef G
    return ok = 1;
}
void vk_set_log(int l) { if (p_log) p_log(l); }
void *vk_model_new(const char *p) { return p_model_new ? p_model_new(p) : 0; }
void vk_model_free(void *m) { if (m && p_model_free) p_model_free(m); }
void *vk_rec_new(void *m, float r) { return m && p_rec_new ? p_rec_new(m, r) : 0; }
void vk_rec_free(void *r) { if (r && p_rec_free) p_rec_free(r); }
int vk_accept(void *r, const char *d, int n) { return p_accept(r, d, n); }
const char *vk_result(void *r) { return p_result(r); }
const char *vk_partial(void *r) { return p_partial(r); }
const char *vk_final(void *r) { return p_final(r); }
