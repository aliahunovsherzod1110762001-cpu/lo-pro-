#pragma once
#include <wchar.h>
typedef struct { const wchar_t *name; int needKey, extra /*1 регион, 2 адрес*/, hasModel; const wchar_t *model, *help; } OnlineInfo;
extern const OnlineInfo ONLINE[]; extern const int ONLINE_N;
typedef struct { const wchar_t *key, *region, *url, *model; int lang; } OnlineCfg;
int online_recognize(int engine, const short *pcm, int samples, const OnlineCfg *c, wchar_t **text, wchar_t *err, int errcap);
void key_encrypt(const wchar_t *plain, wchar_t *hex, int cap);
void key_decrypt(const wchar_t *hex, wchar_t *plain, int cap);

/* перевод фраз (тестовый режим) */
typedef struct { const wchar_t *name; const char *iso, *deepl, *eng; } TrLang;
typedef struct { const wchar_t *name; int llm; const wchar_t *model; } TrService;   /* llm: 0 переводчик с ключом, 1 модель ИИ, 2 MyMemory, 3 Google без ключа */
extern const TrLang TR_LANGS[]; extern const int TR_LANGS_N;
extern const TrService TR_SERVICES[]; extern const int TR_SERVICES_N;
void online_warm(int svc);   /* заранее открыть соединение с сервисом перевода */
extern const int TR_ORDER[];   /* порядок сервисов в списке: сначала бесплатные */
int online_translate(int svc, const wchar_t *key, const wchar_t *model, const wchar_t *text, int from, int to, wchar_t **out, wchar_t *err, int errcap);
