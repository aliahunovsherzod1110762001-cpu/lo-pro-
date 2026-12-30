#pragma once
#include <wchar.h>
void *tiny_open(const wchar_t *dir, const wchar_t *lang, int threads, wchar_t *err, int errn);
void tiny_close(void *h);
wchar_t *tiny_run(void *h, const short *pcm, int n);
