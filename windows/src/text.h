// Обработка распознанного текста: словарь, команды, знаки, числа, заглавные буквы, обучение.
#pragma once
#include <wchar.h>

typedef struct { int needSpace, capNext; } TxState;
typedef struct { int lang;      /* 0 русский, 1 английский, 2 узбекский, 3 казахский, 4 белорусский, 5 кыргызский, 6 туркменский, 7 таджикский */
                 int rich;      /* текст от онлайн-сервиса: с заглавными и знаками */
                 int digits, voiceCmds, enginePunct; } TxOpt;

enum { CMD_NONE, CMD_STOP, CMD_ENTER, CMD_DELWORD, CMD_UNDO };
#define K_ENTER   0xE001
#define K_DELWORD 0xE002
#define K_BACK    0xE003

void tx_rules_load(const wchar_t *text);
int  tx_rules_save(wchar_t *out, int cap);
int  tx_rules_count(void);
int  tx_process(const wchar_t *raw, wchar_t *out, int cap, TxState *st, const TxOpt *o, int *cmd);
int  tx_learn(const wchar_t *typed, const wchar_t *fixed, wchar_t *info, int cap);
wchar_t tx_lower(wchar_t c);
wchar_t tx_upper(wchar_t c);
