#pragma once
#include <wchar.h>
int giga_lib(const wchar_t *dir);
void *giga_open(const wchar_t *modelDir, int threads, int tdt);
void giga_close(void *r);
wchar_t *giga_run(void *r, const short *pcm, int n);
