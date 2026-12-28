// GigaAM (Сбер, MIT): лучшая открытая модель для русской речи. Работает через sherpa-onnx без интернета.
#include <windows.h>
#include <stdio.h>
#include "sherpa/sherpa-onnx/c-api/c-api.h"
#include "giga.h"

static __typeof__(&SherpaOnnxCreateOfflineRecognizer) pCreate;
static __typeof__(&SherpaOnnxDestroyOfflineRecognizer) pDestroy;
static __typeof__(&SherpaOnnxCreateOfflineStream) pStream;
static __typeof__(&SherpaOnnxDestroyOfflineStream) pStreamFree;
static __typeof__(&SherpaOnnxAcceptWaveformOffline) pAccept;
static __typeof__(&SherpaOnnxDecodeOfflineStream) pDecode;
static __typeof__(&SherpaOnnxGetOfflineStreamResult) pResult;
static __typeof__(&SherpaOnnxDestroyOfflineRecognizerResult) pResultFree;

int giga_lib(const wchar_t *dir) {
    static int ok = -1; if (ok >= 0) return ok;
    wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\sherpa-onnx-c-api.dll", dir);
    HMODULE m = LoadLibraryExW(p, 0, LOAD_WITH_ALTERED_SEARCH_PATH); ok = 0; if (!m) return 0;
#define G(v, n) v = (void *)GetProcAddress(m, n); if (!v) return 0;
    G(pCreate, "SherpaOnnxCreateOfflineRecognizer") G(pDestroy, "SherpaOnnxDestroyOfflineRecognizer") G(pStream, "SherpaOnnxCreateOfflineStream")
    G(pStreamFree, "SherpaOnnxDestroyOfflineStream") G(pAccept, "SherpaOnnxAcceptWaveformOffline") G(pDecode, "SherpaOnnxDecodeOfflineStream")
    G(pResult, "SherpaOnnxGetOfflineStreamResult") G(pResultFree, "SherpaOnnxDestroyOfflineRecognizerResult")
    return ok = 1;
}
static void short_ansi(const wchar_t *p, char *out, int n) { wchar_t s[MAX_PATH]; if (!GetShortPathNameW(p, s, MAX_PATH)) wcscpy(s, p); WideCharToMultiByte(CP_ACP, 0, s, -1, out, n, 0, 0); }
void *giga_open(const wchar_t *dir, int threads, int tdt) {
    char model[MAX_PATH * 2], tokens[MAX_PATH * 2], dec[MAX_PATH * 2], joi[MAX_PATH * 2]; wchar_t p[MAX_PATH];
    swprintf(p, MAX_PATH, tdt ? L"%ls\\encoder.int8.onnx" : L"%ls\\model.int8.onnx", dir); short_ansi(p, model, sizeof model);
    // у Parakeet части сжаты (*.int8.onnx), у GigaAM v4 — нет
    swprintf(p, MAX_PATH, L"%ls\\decoder.int8.onnx", dir); if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) swprintf(p, MAX_PATH, L"%ls\\decoder.onnx", dir); short_ansi(p, dec, sizeof dec);
    swprintf(p, MAX_PATH, L"%ls\\joiner.int8.onnx", dir); if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) swprintf(p, MAX_PATH, L"%ls\\joiner.onnx", dir); short_ansi(p, joi, sizeof joi);
    swprintf(p, MAX_PATH, L"%ls\\tokens.txt", dir); short_ansi(p, tokens, sizeof tokens);
    SherpaOnnxOfflineRecognizerConfig c; memset(&c, 0, sizeof c);
    c.feat_config.sample_rate = 16000; c.feat_config.feature_dim = 80;
    if (tdt) { c.model_config.transducer.encoder = model; c.model_config.transducer.decoder = dec; c.model_config.transducer.joiner = joi; c.model_config.model_type = "nemo_transducer"; }
    else { c.model_config.nemo_ctc.model = model; c.model_config.model_type = "nemo_ctc"; }
    c.model_config.tokens = tokens; c.model_config.num_threads = threads; c.model_config.provider = "cpu"; c.decoding_method = "greedy_search";
    return (void *)pCreate(&c);
}
void giga_close(void *r) { if (r) pDestroy(r); }
wchar_t *giga_run(void *r, const short *pcm, int n) {
    float *f = malloc(n * sizeof(float)); for (int i = 0; i < n; i++) f[i] = pcm[i] / 32768.f;
    const SherpaOnnxOfflineStream *s = pStream(r); pAccept(s, 16000, f, n); pDecode(r, s);
    const SherpaOnnxOfflineRecognizerResult *res = pResult(s); wchar_t *w = NULL;
    if (res && res->text) { int m = MultiByteToWideChar(CP_UTF8, 0, res->text, -1, 0, 0); w = malloc(m * 2); MultiByteToWideChar(CP_UTF8, 0, res->text, -1, w, m); }
    if (res) pResultFree(res); pStreamFree(s); free(f); return w;
}
