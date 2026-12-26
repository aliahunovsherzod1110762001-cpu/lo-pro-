#pragma once
#include <wchar.h>
typedef struct { const wchar_t *name; int needKey, extra /*1 регион, 2 адрес*/, hasModel; const wchar_t *model, *help; } OnlineInfo;
extern const OnlineInfo ONLINE[]; extern const int ONLINE_N;
typedef struct { const wchar_t *key, *region, *url, *model; int lang; } OnlineCfg;
int online_recognize(int engine, const short *pcm, int samples, const OnlineCfg *c, wchar_t **text, wchar_t *err, int errcap);
void key_encrypt(const wchar_t *plain, wchar_t *hex, int cap);
void key_decrypt(const wchar_t *hex, wchar_t *plain, int cap);
