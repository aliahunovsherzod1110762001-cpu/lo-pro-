// Онлайн-распознавание: OpenAI, Groq, Google Cloud, Яндекс SpeechKit, Microsoft Azure, свой сервер.
#include <windows.h>
#include <wininet.h>
#include <wincrypt.h>
#include <stdio.h>
#include "online.h"

const OnlineInfo ONLINE[] = {
    { L"На компьютере, без интернета", 0, 0, 0, NULL, L"" },
    { L"OpenAI", 1, 0, 1, L"gpt-4o-mini-transcribe", L"Ключ: platform.openai.com → API keys. Платно, около 0,2 цента за минуту." },
    { L"Groq (есть бесплатный ключ)", 1, 0, 1, L"whisper-large-v3-turbo", L"Ключ: console.groq.com → API Keys. Бесплатно в пределах дневного лимита." },
    { L"Google Cloud", 1, 0, 0, NULL, L"Ключ API из Google Cloud Console с включённым Speech-to-Text. 60 минут в месяц бесплатно." },
    { L"Яндекс SpeechKit", 1, 0, 0, NULL, L"API-ключ сервисного аккаунта в Yandex Cloud с ролью ai.speechkit-stt.user." },
    { L"Microsoft Azure", 1, 1, 0, NULL, L"Ключ и регион ресурса Speech в портале Azure (например westeurope). 5 часов в месяц бесплатно." },
    { L"Свой сервер (как OpenAI)", 0, 2, 1, L"whisper-1", L"Любой сервер с API как у OpenAI: например, свой Whisper на другом компьютере. Укажи адрес до /v1." },
};
const int ONLINE_N = sizeof ONLINE / sizeof *ONLINE;

static const char *LANG2[] = { "ru", "en", "uz", "kk", "be", "ky", "tk", "tg" };
static const char *LANG5[] = { "ru-RU", "en-US", "uz-UZ", "kk-KZ", "be-BY", "ky-KG", "tk-TM", "tg-TJ" };

static char *u8(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w ? w : L"", -1, 0, 0, 0, 0); char *s = malloc(n);
    WideCharToMultiByte(CP_UTF8, 0, w ? w : L"", -1, s, n, 0, 0); return s;
}
static void wav_header(char *h, int bytes) {
    int v[] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16 }; memcpy(h, v, 20);
    short f[] = { 1, 1 }; memcpy(h + 20, f, 4); int r[] = { 16000, 32000 }; memcpy(h + 24, r, 8);
    short a[] = { 2, 16 }; memcpy(h + 32, a, 4); int d[] = { 0x61746164, bytes }; memcpy(h + 36, d, 8);
}

// Достаём все строковые значения ключа key из JSON (Google отдаёт текст кусками).
static wchar_t *json_all(const char *js, const char *key, int firstOnly) {
    size_t cap = 4096, n = 0; wchar_t *out = malloc(cap * 2); out[0] = 0;
    char k[64]; snprintf(k, 64, "\"%s\"", key); const char *p = js;
    while (js && (p = strstr(p, k))) {
        p += strlen(k); while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != ':') continue; p++; while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != '"') continue; p++;
        if (n + 8 > cap) { cap *= 2; out = realloc(out, cap * 2); }
        if (n && out[n - 1] != L' ') out[n++] = L' ';
        while (*p && *p != '"') {
            if (n + 8 > cap) { cap *= 2; out = realloc(out, cap * 2); }
            if (*p == '\\' && p[1]) {
                p++; char c = *p++;
                if (c == 'n') out[n++] = L' '; else if (c == 't') out[n++] = L' ';
                else if (c == 'u') { unsigned v = 0; for (int i = 0; i < 4 && *p; i++, p++) v = v * 16 + (*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10); out[n++] = (wchar_t)v; }
                else out[n++] = c;
            } else {   // UTF-8 → UTF-16
                const unsigned char *q = (const unsigned char *)p; int len = *q < 0x80 ? 1 : *q < 0xE0 ? 2 : *q < 0xF0 ? 3 : 4;
                wchar_t tmp[3]; int m = MultiByteToWideChar(CP_UTF8, 0, p, len, tmp, 3); for (int i = 0; i < m; i++) out[n++] = tmp[i]; p += len;
            }
        }
        out[n] = 0; if (firstOnly) break;
    }
    while (n && out[n - 1] == L' ') out[--n] = 0;
    return out;
}

// POST по HTTPS (или HTTP для своего сервера). Возвращает код ответа, тело в *resp.
static int http_post(const wchar_t *url, const wchar_t *headers, const void *body, DWORD len, char **resp) {
    *resp = NULL;
    URL_COMPONENTSW u = { sizeof u }; wchar_t host[256], path[2048];
    u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 1024;
    wchar_t extra[1024]; u.lpszExtraInfo = extra; u.dwExtraInfoLength = 1024;
    if (!InternetCrackUrlW(url, 0, 0, &u)) return -1;
    wcscat(path, extra);
    HINTERNET net = InternetOpenW(L"Diktovka/1.1", INTERNET_OPEN_TYPE_PRECONFIG, 0, 0, 0); if (!net) return -1;
    DWORD to = 25000; InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, 4); InternetSetOptionW(net, INTERNET_OPTION_SEND_TIMEOUT, &to, 4);
    to = 8000; InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &to, 4);
    HINTERNET con = InternetConnectW(net, host, u.nPort, 0, 0, INTERNET_SERVICE_HTTP, 0, 0); int status = -1;
    if (con) {
        DWORD fl = INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI | (u.nScheme == INTERNET_SCHEME_HTTPS ? INTERNET_FLAG_SECURE : 0);
        HINTERNET rq = HttpOpenRequestW(con, L"POST", path, 0, 0, 0, fl, 0);
        if (rq && HttpSendRequestW(rq, headers, (DWORD)-1, (void *)body, len)) {
            DWORD st = 0, sl = 4; HttpQueryInfoW(rq, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &st, &sl, 0); status = st;
            size_t cap = 8192, n = 0; char *b = malloc(cap); DWORD r;
            while (InternetReadFile(rq, b + n, (DWORD)(cap - n - 1), &r) && r) { n += r; if (cap - n < 4096) { cap *= 2; b = realloc(b, cap); } }
            b[n] = 0; *resp = b;
        }
        if (rq) InternetCloseHandle(rq); InternetCloseHandle(con);
    }
    InternetCloseHandle(net); return status;
}

static void err_from(int status, const char *resp, wchar_t *err, int cap) {
    wchar_t *m = resp ? json_all(resp, "message", 1) : NULL;
    if (status < 0) swprintf(err, cap, L"нет связи с сервисом");
    else if (status == 401 || status == 403) swprintf(err, cap, L"ключ не подошёл (%d)%ls%.120ls", status, m && *m ? L": " : L"", m ? m : L"");
    else if (status == 429) swprintf(err, cap, L"слишком много запросов или кончился лимит");
    else swprintf(err, cap, L"ошибка %d%ls%.160ls", status, m && *m ? L": " : L"", m ? m : L"");
    free(m);
}

int online_recognize(int engine, const short *pcm, int samples, const OnlineCfg *c, wchar_t **text, wchar_t *err, int errcap) {
    *text = NULL; err[0] = 0;
    int bytes = samples * 2, status = -1; char *resp = NULL; const char *field = "text"; int all = 0;
    char *key = u8(c->key); int lang = c->lang < 0 || c->lang > 7 ? 0 : c->lang;
    if ((engine >= 1 && engine <= 5) && !key[0]) { swprintf(err, errcap, L"не указан ключ"); free(key); return 0; }
    if (engine == 1 || engine == 2 || engine == 6) {
        wchar_t url[1024]; const wchar_t *model = c->model && *c->model ? c->model : ONLINE[engine].model;
        if (engine == 1) wcscpy(url, L"https://api.openai.com/v1/audio/transcriptions");
        else if (engine == 2) wcscpy(url, L"https://api.groq.com/openai/v1/audio/transcriptions");
        else { size_t L; wcsncpy(url, c->url ? c->url : L"", 900); url[900] = 0; L = wcslen(url); while (L && url[L - 1] == L'/') url[--L] = 0;
            if (!L) { swprintf(err, errcap, L"не указан адрес сервера"); free(key); return 0; }
            if (!wcsstr(url, L"/audio/transcriptions")) wcscat(url, L"/audio/transcriptions"); }
        const char *B = "----DiktovkaBoundary7MA4YWxk"; char *m8 = u8(model); char head[2048];
        int hl = snprintf(head, sizeof head,
            "--%s\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n%s\r\n"
            "--%s\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\n%s\r\n"
            "--%s\r\nContent-Disposition: form-data; name=\"response_format\"\r\n\r\njson\r\n"
            "--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\nContent-Type: audio/wav\r\n\r\n",
            B, m8, B, LANG2[lang], B, B);
        char tail[96]; int tl = snprintf(tail, sizeof tail, "\r\n--%s--\r\n", B);
        size_t n = hl + 44 + bytes + tl; char *body = malloc(n); memcpy(body, head, hl); wav_header(body + hl, bytes);
        memcpy(body + hl + 44, pcm, bytes); memcpy(body + hl + 44 + bytes, tail, tl);
        wchar_t h[700]; swprintf(h, 700, L"Content-Type: multipart/form-data; boundary=%hs\r\n%ls%hs%ls", B, key[0] ? L"Authorization: Bearer " : L"", key, key[0] ? L"\r\n" : L"");
        status = http_post(url, h, body, (DWORD)n, &resp); free(body); free(m8);
    } else if (engine == 3) {
        DWORD bl = 0; CryptBinaryToStringA((const BYTE *)pcm, bytes, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, 0, &bl);
        char *b64 = malloc(bl + 1); CryptBinaryToStringA((const BYTE *)pcm, bytes, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b64, &bl);
        char *body = malloc(bl + 512); int n = sprintf(body,
            "{\"config\":{\"encoding\":\"LINEAR16\",\"sampleRateHertz\":16000,\"languageCode\":\"%s\",\"enableAutomaticPunctuation\":true},\"audio\":{\"content\":\"%s\"}}", LANG5[lang], b64);
        wchar_t url[600]; swprintf(url, 600, L"https://speech.googleapis.com/v1/speech:recognize?key=%hs", key);
        status = http_post(url, L"Content-Type: application/json\r\n", body, n, &resp); free(body); free(b64);
        field = "transcript"; all = 1;
    } else if (engine == 4) {
        wchar_t url[300]; swprintf(url, 300, L"https://stt.api.cloud.yandex.net/speech/v1/stt:recognize?lang=%hs&format=lpcm&sampleRateHertz=16000", LANG5[lang]);
        wchar_t h[600]; swprintf(h, 600, L"Authorization: Api-Key %hs\r\nContent-Type: application/octet-stream\r\n", key);
        status = http_post(url, h, pcm, bytes, &resp); field = "result";
    } else if (engine == 5) {
        char *reg = u8(c->region); if (!reg[0]) { swprintf(err, errcap, L"не указан регион"); free(reg); free(key); return 0; }
        wchar_t url[400]; swprintf(url, 400, L"https://%hs.stt.speech.microsoft.com/speech/recognition/conversation/cognitiveservices/v1?language=%hs&format=simple", reg, LANG5[lang]);
        wchar_t h[600]; swprintf(h, 600, L"Ocp-Apim-Subscription-Key: %hs\r\nContent-Type: audio/wav; codecs=audio/pcm; samplerate=16000\r\nAccept: application/json\r\n", key);
        char *body = malloc(44 + bytes); wav_header(body, bytes); memcpy(body + 44, pcm, bytes);
        status = http_post(url, h, body, 44 + bytes, &resp); free(body); free(reg); field = "DisplayText";
    } else { swprintf(err, errcap, L"неизвестный сервис"); free(key); return 0; }
    free(key);
    if (status != 200) { err_from(status, resp, err, errcap); free(resp); return 0; }
    *text = json_all(resp, field, !all); free(resp); return 1;
}

/* ---------- ключи храним зашифрованными (DPAPI: расшифровать можно только под твоей учётной записью) ---------- */
void key_encrypt(const wchar_t *plain, wchar_t *hex, int cap) {
    hex[0] = 0; if (!plain || !*plain) return;
    DATA_BLOB in = { (DWORD)(wcslen(plain) * 2), (BYTE *)plain }, out;
    if (!CryptProtectData(&in, L"Diktovka", 0, 0, 0, CRYPTPROTECT_UI_FORBIDDEN, &out)) return;
    int n = 0; for (DWORD i = 0; i < out.cbData && n < cap - 3; i++) n += swprintf(hex + n, cap - n, L"%02x", out.pbData[i]);
    LocalFree(out.pbData);
}
void key_decrypt(const wchar_t *hex, wchar_t *plain, int cap) {
    plain[0] = 0; size_t L = wcslen(hex); if (L < 2) return;
    BYTE *b = malloc(L / 2); for (size_t i = 0; i < L / 2; i++) { unsigned v; swscanf(hex + i * 2, L"%2x", &v); b[i] = (BYTE)v; }
    DATA_BLOB in = { (DWORD)(L / 2), b }, out;
    if (CryptUnprotectData(&in, 0, 0, 0, 0, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        int n = out.cbData / 2; if (n > cap - 1) n = cap - 1; memcpy(plain, out.pbData, n * 2); plain[n] = 0; LocalFree(out.pbData); }
    free(b);
}

/* ---------- перевод фраз (тестовый режим) ---------- */
const TrLang TR_LANGS[] = {
    { L"English", "en", "EN-US", "English" }, { L"Русский", "ru", "RU", "Russian" }, { L"O‘zbekcha", "uz", "UZ", "Uzbek (Latin script)" },
    { L"Қазақша", "kk", "KK", "Kazakh" }, { L"Кыргызча", "ky", "KY", "Kyrgyz" }, { L"Тоҷикӣ", "tg", "TG", "Tajik" }, { L"Türkmençe", "tk", "TK", "Turkmen" },
    { L"Беларуская", "be", "BE", "Belarusian" }, { L"Українська", "uk", "UK", "Ukrainian" }, { L"Türkçe", "tr", "TR", "Turkish" },
    { L"Azərbaycanca", "az", "AZ", "Azerbaijani" }, { L"Deutsch", "de", "DE", "German" }, { L"Français", "fr", "FR", "French" },
    { L"Español", "es", "ES", "Spanish" }, { L"Italiano", "it", "IT", "Italian" }, { L"Português", "pt", "PT-BR", "Portuguese" },
    { L"Polski", "pl", "PL", "Polish" }, { L"中文", "zh", "ZH-HANS", "Chinese (Simplified)" }, { L"日本語", "ja", "JA", "Japanese" },
    { L"한국어", "ko", "KO", "Korean" }, { L"العربية", "ar", "AR", "Arabic" }, { L"हिन्दी", "hi", "HI", "Hindi" },
};
const int TR_LANGS_N = (int)(sizeof TR_LANGS / sizeof *TR_LANGS);
const TrService TR_SERVICES[] = {
    { L"DeepL", 0, L"" },
    { L"Google Cloud Translation", 0, L"" },
    { L"OpenAI (GPT)", 1, L"gpt-5-mini" },
    { L"Google Gemini", 1, L"gemini-flash-latest" },
    { L"Anthropic Claude", 1, L"claude-haiku-5-5" },
};
const int TR_SERVICES_N = (int)(sizeof TR_SERVICES / sizeof *TR_SERVICES);

/* строка для JSON: кавычки, обратная косая, переводы строк */
static char *json_str(const char *s) {
    size_t n = strlen(s); char *o = malloc(n * 6 + 3), *q = o; *q++ = '"';
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') { *q++ = '\\'; *q++ = *p; }
        else if (*p == '\n') { *q++ = '\\'; *q++ = 'n'; } else if (*p == '\r') { *q++ = '\\'; *q++ = 'r'; } else if (*p == '\t') { *q++ = '\\'; *q++ = 't'; }
        else if (*p < 0x20) q += sprintf(q, "\\u%04x", *p);
        else *q++ = *p;
    }
    *q++ = '"'; *q = 0; return o;
}

int online_translate(int svc, const wchar_t *key, const wchar_t *model, const wchar_t *text, int to, wchar_t **out, wchar_t *err, int errcap) {
    *out = NULL; err[0] = 0;
    if (svc < 0 || svc >= TR_SERVICES_N || to < 0 || to >= TR_LANGS_N) { swprintf(err, errcap, L"не выбран сервис или язык"); return 0; }
    if (!key || !*key) { swprintf(err, errcap, L"нужен ключ сервиса перевода"); return 0; }
    const TrLang *L = &TR_LANGS[to];
    char *k = u8(key), *t = u8(text), *jt = json_str(t), *mdl = u8(model && *model ? model : TR_SERVICES[svc].model);
    char prompt[900];
    snprintf(prompt, sizeof prompt, "Translate the user's text into %s. The text comes from speech recognition: it may contain recognition mistakes "
        "and a mix of languages (for example Uzbek with Russian words); keep the meaning and fix obvious mistakes. "
        "Reply with the translation only, without quotes, notes or explanations. If the text is already in %s, return it corrected.", L->eng, L->eng);
    char *jp = json_str(prompt);
    size_t cap = strlen(jt) + strlen(jp) + 1024; char *body = malloc(cap);
    wchar_t url[1024], hdr[1024]; int st = -1; char *resp = NULL; const char *field = "text";
    wchar_t *wm = NULL; { int n = MultiByteToWideChar(CP_UTF8, 0, mdl, -1, 0, 0); wm = malloc(n * 2); MultiByteToWideChar(CP_UTF8, 0, mdl, -1, wm, n); }
    switch (svc) {
    case 0: {   /* DeepL: бесплатные ключи оканчиваются на :fx */
        size_t kl = wcslen(key); int free_ = kl > 3 && !wcscmp(key + kl - 3, L":fx");
        swprintf(url, 1024, L"https://%ls/v2/translate", free_ ? L"api-free.deepl.com" : L"api.deepl.com");
        swprintf(hdr, 1024, L"Authorization: DeepL-Auth-Key %ls\r\nContent-Type: application/json\r\n", key);
        snprintf(body, cap, "{\"text\":[%s],\"target_lang\":\"%s\"}", jt, L->deepl); field = "text"; break; }
    case 1:
        swprintf(url, 1024, L"https://translation.googleapis.com/language/translate/v2?key=%ls", key);
        swprintf(hdr, 1024, L"Content-Type: application/json\r\n");
        snprintf(body, cap, "{\"q\":%s,\"target\":\"%s\",\"format\":\"text\"}", jt, L->iso); field = "translatedText"; break;
    case 2:
        swprintf(url, 1024, L"https://api.openai.com/v1/chat/completions");
        swprintf(hdr, 1024, L"Authorization: Bearer %ls\r\nContent-Type: application/json\r\n", key);
        snprintf(body, cap, "{\"model\":\"%s\",\"messages\":[{\"role\":\"system\",\"content\":%s},{\"role\":\"user\",\"content\":%s}]}", mdl, jp, jt);
        field = "content"; break;
    case 3:
        swprintf(url, 1024, L"https://generativelanguage.googleapis.com/v1beta/models/%ls:generateContent?key=%ls", wm, key);
        swprintf(hdr, 1024, L"Content-Type: application/json\r\n");
        snprintf(body, cap, "{\"systemInstruction\":{\"parts\":[{\"text\":%s}]},\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":%s}]}],"
            "\"generationConfig\":{\"temperature\":0}}", jp, jt); field = "text"; break;
    case 4:
        swprintf(url, 1024, L"https://api.anthropic.com/v1/messages");
        swprintf(hdr, 1024, L"x-api-key: %ls\r\nanthropic-version: 2023-06-01\r\nContent-Type: application/json\r\n", key);
        snprintf(body, cap, "{\"model\":\"%s\",\"max_tokens\":2048,\"system\":%s,\"messages\":[{\"role\":\"user\",\"content\":%s}]}", mdl, jp, jt);
        field = "text"; break;
    }
    st = http_post(url, hdr, body, (DWORD)strlen(body), &resp);
    int ok = 0;
    if (st == 200 && resp) {
        wchar_t *r = json_all(resp, field, 1);
        if (r && *r) { *out = r; ok = 1; } else { free(r); swprintf(err, errcap, L"сервис вернул пустой ответ"); }
    } else err_from(st, resp, err, errcap);
    free(resp); free(body); free(k); free(t); free(jt); free(jp); free(mdl); free(wm);
    return ok;
}
