// Общая часть на C: разбор текста (text.c из Windows-версии), Vosk и sherpa-onnx (подгружаются из Contents/Frameworks).
#pragma once
#include "text.h"

int  vk_load(const char *dylib);
void vk_set_log(int level);
void *vk_model_new(const char *path);
void vk_model_free(void *m);
void *vk_rec_new(void *m, float rate);
void vk_rec_free(void *r);
int  vk_accept(void *r, const char *data, int len);
const char *vk_result(void *r);
const char *vk_partial(void *r);
const char *vk_final(void *r);

int  so_load(const char *dylib);
void *so_open(const char *dir, int threads, int tdt);
void so_close(void *r);
char *so_run(void *r, const short *pcm, int n);   /* текст в UTF-8, освободить free() */
void so_free(char *s);
