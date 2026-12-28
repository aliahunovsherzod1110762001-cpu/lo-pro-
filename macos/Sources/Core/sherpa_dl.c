#include <unistd.h>
// GigaAM, Parakeet и другие модели через sherpa-onnx (без интернета).
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sherpa_c_api.h"
#include "core.h"

static __typeof__(&SherpaOnnxCreateOfflineRecognizer) pCreate;
static __typeof__(&SherpaOnnxDestroyOfflineRecognizer) pDestroy;
static __typeof__(&SherpaOnnxCreateOfflineStream) pStream;
static __typeof__(&SherpaOnnxDestroyOfflineStream) pStreamFree;
static __typeof__(&SherpaOnnxAcceptWaveformOffline) pAccept;
static __typeof__(&SherpaOnnxDecodeOfflineStream) pDecode;
static __typeof__(&SherpaOnnxGetOfflineStreamResult) pResult;
static __typeof__(&SherpaOnnxDestroyOfflineRecognizerResult) pResultFree;

int so_load(const char *path) {
    static int ok = -1; if (ok >= 0) return ok; ok = 0;
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL); if (!h) { fprintf(stderr, "sherpa: %s\n", dlerror()); return 0; }
#define G(v, n) *(void **)(&v) = dlsym(h, n); if (!v) return 0;
    G(pCreate, "SherpaOnnxCreateOfflineRecognizer") G(pDestroy, "SherpaOnnxDestroyOfflineRecognizer") G(pStream, "SherpaOnnxCreateOfflineStream")
    G(pStreamFree, "SherpaOnnxDestroyOfflineStream") G(pAccept, "SherpaOnnxAcceptWaveformOffline") G(pDecode, "SherpaOnnxDecodeOfflineStream")
    G(pResult, "SherpaOnnxGetOfflineStreamResult") G(pResultFree, "SherpaOnnxDestroyOfflineRecognizerResult")
#undef G
    return ok = 1;
}
void *so_open(const char *dir, int threads, int tdt) {
    char model[2048], tokens[2048], dec[2048], joi[2048];
    snprintf(model, sizeof model, tdt ? "%s/encoder.int8.onnx" : "%s/model.int8.onnx", dir);
    // у Parakeet части сжаты (*.int8.onnx), у GigaAM v4 — нет
    snprintf(dec, sizeof dec, "%s/decoder.int8.onnx", dir); if (access(dec, R_OK)) snprintf(dec, sizeof dec, "%s/decoder.onnx", dir);
    snprintf(joi, sizeof joi, "%s/joiner.int8.onnx", dir); if (access(joi, R_OK)) snprintf(joi, sizeof joi, "%s/joiner.onnx", dir);
    snprintf(tokens, sizeof tokens, "%s/tokens.txt", dir);
    SherpaOnnxOfflineRecognizerConfig c; memset(&c, 0, sizeof c);
    c.feat_config.sample_rate = 16000; c.feat_config.feature_dim = 80;
    if (tdt) { c.model_config.transducer.encoder = model; c.model_config.transducer.decoder = dec; c.model_config.transducer.joiner = joi; c.model_config.model_type = "nemo_transducer"; }
    else { c.model_config.nemo_ctc.model = model; c.model_config.model_type = "nemo_ctc"; }
    c.model_config.tokens = tokens; c.model_config.num_threads = threads; c.model_config.provider = "cpu"; c.decoding_method = "greedy_search";
    return pCreate ? (void *)pCreate(&c) : 0;
}
void so_close(void *r) { if (r && pDestroy) pDestroy(r); }
char *so_run(void *r, const short *pcm, int n) {
    float *f = malloc((size_t)n * sizeof(float)); for (int i = 0; i < n; i++) f[i] = pcm[i] / 32768.f;
    const SherpaOnnxOfflineStream *s = pStream(r); pAccept(s, 16000, f, n); pDecode(r, s);
    const SherpaOnnxOfflineRecognizerResult *res = pResult(s); char *out = NULL;
    if (res && res->text) out = strdup(res->text);
    if (res) pResultFree(res); pStreamFree(s); free(f); return out;
}
void so_free(char *s) { free(s); }
