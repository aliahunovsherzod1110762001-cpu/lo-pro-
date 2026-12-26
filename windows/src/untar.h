#pragma once
#include <wchar.h>
int untar_bz2(const wchar_t *file, const wchar_t *dir, volatile long *cancel, void (*progress)(int pct));
