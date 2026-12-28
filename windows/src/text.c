#include "text.h"
#include <string.h>
#include <stdlib.h>

wchar_t tx_lower(wchar_t c){
    if(c>=L'A'&&c<=L'Z')return c+32;
    if(c>=0x410&&c<=0x42F)return c+32;
    if(c==0x401)return 0x451;
    if(c>=0x400&&c<=0x40F)return c+80;
    if(c>=0x460&&c<=0x4FF&&!(c&1)&&c!=0x4C0)return c+1;   // қ ғ ң ү ұ ә ө һ и другие
    if(c>=0xC0&&c<=0xDE&&c!=0xD7)return c+32;             // Ä Ç Ö Ü Ý (туркменский)
    if(((c>=0x100&&c<=0x137)||(c>=0x14A&&c<=0x177))&&!(c&1))return c+1;   // Ş Ň и другие
    if(((c>=0x139&&c<=0x148)||(c>=0x179&&c<=0x17E))&&(c&1))return c+1;    // Ň Ž
    return c;
}
wchar_t tx_upper(wchar_t c){
    if(c>=L'a'&&c<=L'z')return c-32;
    if(c>=0x430&&c<=0x44F)return c-32;
    if(c==0x451)return 0x401;
    if(c>=0x450&&c<=0x45F)return c-80;
    if(c>=0x461&&c<=0x4FF&&(c&1)&&c!=0x4CF)return c-1;
    if(c>=0xE0&&c<=0xFE&&c!=0xF7)return c-32;
    if(((c>=0x100&&c<=0x137)||(c>=0x14A&&c<=0x177))&&(c&1))return c-1;
    if(((c>=0x139&&c<=0x148)||(c>=0x179&&c<=0x17E))&&!(c&1))return c-1;
    return c;
}
static int is_wordch(wchar_t c);
static wchar_t norm_ap(wchar_t c){ return (c==0x2018||c==0x2019||c==0x02BB||c==0x02BC||c==L'`')?L'\'':c; }
static void norm_key(wchar_t *k){ for(;*k;k++){ *k=norm_ap(*k); if(*k==0x451)*k=0x435; } }   // ключ словаря: «oʻ», «o‘», «o’» и «o'» — одно и то же, ё = е
static int is_letter(wchar_t c){ return (c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=0x400&&c<=0x4FF)||(c>=0xC0&&c<=0x24F)||(c>=L'0'&&c<=L'9'); }
static int is_wordch(wchar_t c){ return is_letter(c)||(c&&wcschr(L"%$\u20AC\u20BD\u2116+\u00B0#@&*=/<>\u00A7",c)); }   // «50%», «№5», «+7»: значки не теряем
static int has_upper(const wchar_t *s){ for(;*s;s++) if(tx_lower(*s)!=*s) return 1; return 0; }
static void lower_str(wchar_t *s){ for(;*s;s++) *s=tx_lower(*s); }
static wchar_t *dup(const wchar_t *s,int n){ if(n<0)n=(int)wcslen(s); wchar_t *r=malloc((n+1)*sizeof(wchar_t)); memcpy(r,s,n*sizeof(wchar_t)); r[n]=0; return r; }

/* ---------- словарь ---------- */
#define MAXR 2000
typedef struct { wchar_t *key, *val; int nk; wchar_t *kw[8]; } Rule;
static Rule R[MAXR]; static int nR;
static wchar_t *ruleText;   // исходный текст файла: комментарии сохраняются

static void rule_split(Rule *r){
    r->nk=0; wchar_t *p=r->key;
    while(*p && r->nk<8){ while(*p==L' ')*p++=0; if(!*p)break; r->kw[r->nk++]=p; while(*p&&*p!=L' ')p++; }
}
static void trim(wchar_t **b, wchar_t **e){ while(*b<*e && (**b==L' '||**b==L'\t'||**b==L'\r'||**b==0xFEFF))(*b)++; while(*e>*b && ((*e)[-1]==L' '||(*e)[-1]==L'\t'||(*e)[-1]==L'\r'))(*e)--; }
static void rules_clear(void){ for(int i=0;i<nR;i++){free(R[i].key);free(R[i].val);} nR=0; }
void tx_rules_load(const wchar_t *text){
    rules_clear(); free(ruleText); ruleText=dup(text?text:L"",-1);
    const wchar_t *p=ruleText;
    while(*p && nR<MAXR){
        const wchar_t *e=wcschr(p,L'\n'); if(!e)e=p+wcslen(p);
        wchar_t *b=(wchar_t*)p,*en=(wchar_t*)e; trim(&b,&en);
        if(en>b && *b!=L'#'){
            wchar_t *eq=b; while(eq<en && *eq!=L'=')eq++;
            if(eq<en){ wchar_t *kb=b,*ke=eq,*vb=eq+1,*ve=en; trim(&kb,&ke); trim(&vb,&ve);
                if(ke>kb){ Rule *r=&R[nR]; r->key=dup(kb,(int)(ke-kb)); lower_str(r->key);
                    norm_key(r->key);
                    r->val=dup(vb,(int)(ve-vb)); rule_split(r); if(r->nk)nR++; else {free(r->key);free(r->val);} } }
        }
        p=*e?e+1:e;
    }
}
int tx_rules_count(void){ return nR; }
int tx_rules_save(wchar_t *out,int cap){ int n=(int)wcslen(ruleText); if(n>=cap)n=cap-1; memcpy(out,ruleText,n*sizeof(wchar_t)); out[n]=0; return n; }
static void rules_add(const wchar_t *key,const wchar_t *val){
    // заменить строку с тем же ключом или добавить в конец
    wchar_t *t=ruleText; size_t L=wcslen(t); wchar_t line[600]; swprintf(line,600,L"%ls = %ls",key,val);
    wchar_t *p=t;
    while(*p){ wchar_t *e=wcschr(p,L'\n'); if(!e)e=p+wcslen(p);
        wchar_t *b=p,*en=e; trim(&b,&en);
        if(*b!=L'#'){ wchar_t *eq=b; while(eq<en&&*eq!=L'=')eq++;
            if(eq<en){ wchar_t *kb=b,*ke=eq; trim(&kb,&ke); wchar_t k[300]; int n=(int)(ke-kb); if(n>299)n=299; memcpy(k,kb,n*sizeof(wchar_t)); k[n]=0; lower_str(k); norm_key(k);
                if(!wcscmp(k,key)){ size_t a=p-t, ll=wcslen(line); wchar_t *nt=malloc((L-(e-p)+ll+2)*sizeof(wchar_t));
                    memcpy(nt,t,a*sizeof(wchar_t)); memcpy(nt+a,line,ll*sizeof(wchar_t)); wcscpy(nt+a+ll,e); free(ruleText); ruleText=nt; tx_rules_load(dup(ruleText,-1)); return; } } }
        p=*e?e+1:e; }
    wchar_t *nt=malloc((L+wcslen(line)+3)*sizeof(wchar_t)); wcscpy(nt,t);
    if(L && t[L-1]!=L'\n') wcscat(nt,L"\n"); wcscat(nt,line); wcscat(nt,L"\n");
    free(ruleText); ruleText=NULL; tx_rules_load(nt); free(nt);
}

/* ---------- токены ---------- */
enum { T_WORD, T_LIT, T_CLOSE, T_END, T_OPEN, T_DASH, T_HYPH, T_NL };
typedef struct { int k; wchar_t *s; wchar_t *orig; int first; } Tok;
#define MAXT 512

static const struct { const wchar_t *w; int k; const wchar_t *s; } PUN[]={
    {L"точка с запятой",T_CLOSE,L";"},{L"вопросительный знак",T_END,L"?"},{L"знак вопроса",T_END,L"?"},
    {L"восклицательный знак",T_END,L"!"},{L"многоточие",T_END,L"…"},{L"двоеточие",T_CLOSE,L":"},
    {L"запятая",T_CLOSE,L","},{L"запятую",T_CLOSE,L","},{L"точка",T_END,L"."},{L"точку",T_END,L"."},
    {L"тире",T_DASH,L"—"},{L"дефис",T_HYPH,L"-"},{L"новая строка",T_NL,L"\n"},{L"с новой строки",T_NL,L"\n"},
    {L"новый абзац",T_NL,L"\n\n"},{L"открыть скобку",T_OPEN,L"("},{L"открыть скобки",T_OPEN,L"("},{L"открой скобку",T_OPEN,L"("},
    {L"закрыть скобку",T_CLOSE,L")"},{L"закрыть скобки",T_CLOSE,L")"},{L"закрой скобку",T_CLOSE,L")"},
    {L"открыть кавычки",T_OPEN,L"«"},{L"открой кавычки",T_OPEN,L"«"},{L"закрыть кавычки",T_CLOSE,L"»"},{L"закрой кавычки",T_CLOSE,L"»"},
    {L"смайлик",T_CLOSE,L" :)"},{L"собака",T_HYPH,L"@"},
};
static const struct { const wchar_t *w; int cmd; } WHOLE[]={
    {L"стоп",CMD_STOP},{L"хватит",CMD_STOP},{L"стоп запись",CMD_STOP},{L"закончить диктовку",CMD_STOP},{L"конец диктовки",CMD_STOP},
    {L"отправить",CMD_ENTER},{L"отправь",CMD_ENTER},{L"энтер",CMD_ENTER},{L"ввод",CMD_ENTER},
    {L"удали слово",CMD_DELWORD},{L"удалить слово",CMD_DELWORD},{L"сотри слово",CMD_DELWORD},{L"стереть слово",CMD_DELWORD},
    {L"отмени",CMD_UNDO},{L"отменить",CMD_UNDO},{L"удали",CMD_UNDO},{L"удалить",CMD_UNDO},{L"сотри",CMD_UNDO},{L"стереть",CMD_UNDO},{L"сотри это",CMD_UNDO},{L"удали это",CMD_UNDO},
};

static const struct { const wchar_t *w; int k; const wchar_t *s; } PUN_EN[]={
    {L"question mark",T_END,L"?"},{L"exclamation mark",T_END,L"!"},{L"exclamation point",T_END,L"!"},{L"full stop",T_END,L"."},
    {L"period",T_END,L"."},{L"comma",T_CLOSE,L","},{L"colon",T_CLOSE,L":"},{L"semicolon",T_CLOSE,L";"},{L"dash",T_DASH,L"—"},
    {L"hyphen",T_HYPH,L"-"},{L"new line",T_NL,L"\n"},{L"new paragraph",T_NL,L"\n\n"},{L"open bracket",T_OPEN,L"("},{L"close bracket",T_CLOSE,L")"},
    {L"open quote",T_OPEN,L"\""},{L"close quote",T_CLOSE,L"\""},
}, PUN_UZ[]={
    {L"so'roq belgisi",T_END,L"?"},{L"savol belgisi",T_END,L"?"},{L"undov belgisi",T_END,L"!"},{L"ikki nuqta",T_CLOSE,L":"},
    {L"nuqta vergul",T_CLOSE,L";"},{L"vergul",T_CLOSE,L","},{L"nuqta",T_END,L"."},{L"tire",T_DASH,L"—"},{L"yangi qator",T_NL,L"\n"},
    {L"yangi xatboshi",T_NL,L"\n\n"},{L"qavs och",T_OPEN,L"("},{L"qavs yop",T_CLOSE,L")"},
};
static const struct { const wchar_t *w; int k; const wchar_t *s; } PUN_KK[]={
    {L"сұрақ белгісі",T_END,L"?"},{L"леп белгісі",T_END,L"!"},{L"қос нүкте",T_CLOSE,L":"},{L"нүктелі үтір",T_CLOSE,L";"},
    {L"үтір",T_CLOSE,L","},{L"нүкте",T_END,L"."},{L"сызықша",T_DASH,L"—"},{L"жаңа жол",T_NL,L"\n"},{L"жаңа абзац",T_NL,L"\n\n"},
    {L"жақшаны аш",T_OPEN,L"("},{L"жақшаны жап",T_CLOSE,L")"},
};
static const struct { const wchar_t *w; int cmd; } WHOLE_KK[]={
    {L"тоқта",CMD_STOP},{L"стоп",CMD_STOP},{L"жібер",CMD_ENTER},{L"сөзді өшір",CMD_DELWORD},{L"өшір",CMD_UNDO},{L"болдырма",CMD_UNDO},
};
static const struct { const wchar_t *w; int cmd; } WHOLE_EN[]={
    {L"stop",CMD_STOP},{L"stop dictation",CMD_STOP},{L"send",CMD_ENTER},{L"enter",CMD_ENTER},{L"delete word",CMD_DELWORD},
    {L"delete that",CMD_UNDO},{L"undo",CMD_UNDO},{L"delete",CMD_UNDO},{L"scratch that",CMD_UNDO},
}, WHOLE_UZ[]={
    {L"to'xta",CMD_STOP},{L"stop",CMD_STOP},{L"yubor",CMD_ENTER},{L"jo'nat",CMD_ENTER},{L"so'zni o'chir",CMD_DELWORD},
    {L"o'chir",CMD_UNDO},{L"bekor qil",CMD_UNDO},
};
static const struct { const wchar_t *w; int k; const wchar_t *s; } PUN_BE[]={
    {L"пытальнік",T_END,L"?"},{L"знак пытання",T_END,L"?"},{L"клічнік",T_END,L"!"},{L"шматкроп'е",T_END,L"…"},{L"двукроп'е",T_CLOSE,L":"},
    {L"кропка з коскай",T_CLOSE,L";"},{L"коска",T_CLOSE,L","},{L"коску",T_CLOSE,L","},{L"кропка",T_END,L"."},{L"кропку",T_END,L"."},{L"працяжнік",T_DASH,L"—"},
    {L"новы радок",T_NL,L"\n"},{L"з новага радка",T_NL,L"\n"},{L"новы абзац",T_NL,L"\n\n"},{L"адкрыць дужку",T_OPEN,L"("},{L"закрыць дужку",T_CLOSE,L")"},
}, PUN_KY[]={
    {L"суроо белгиси",T_END,L"?"},{L"илеп белгиси",T_END,L"!"},{L"кош чекит",T_CLOSE,L":"},{L"үтүрлүү чекит",T_CLOSE,L";"},
    {L"үтүр",T_CLOSE,L","},{L"чекит",T_END,L"."},{L"сызыкча",T_DASH,L"—"},{L"жаңы сап",T_NL,L"\n"},{L"жаңы саптан",T_NL,L"\n"},{L"жаңы абзац",T_NL,L"\n\n"},
    {L"кашааны ач",T_OPEN,L"("},{L"кашааны жап",T_CLOSE,L")"},
}, PUN_TK[]={
    {L"sorag belgisi",T_END,L"?"},{L"ýüzlenme belgisi",T_END,L"!"},{L"iki nokat",T_CLOSE,L":"},{L"nokatly otur",T_CLOSE,L";"},
    {L"otur",T_CLOSE,L","},{L"nokat",T_END,L"."},{L"tire",T_DASH,L"—"},{L"täze setir",T_NL,L"\n"},{L"täze abzas",T_NL,L"\n\n"},
    {L"ýaýy aç",T_OPEN,L"("},{L"ýaýy ýap",T_CLOSE,L")"},
}, PUN_TG[]={
    {L"аломати савол",T_END,L"?"},{L"аломати хитоб",T_END,L"!"},{L"ду нуқта",T_CLOSE,L":"},{L"нуқтаву вергул",T_CLOSE,L";"},
    {L"вергул",T_CLOSE,L","},{L"нуқта",T_END,L"."},{L"тире",T_DASH,L"—"},{L"сатри нав",T_NL,L"\n"},{L"сарсатри нав",T_NL,L"\n\n"},
    {L"қавсро кушо",T_OPEN,L"("},{L"қавсро пӯш",T_CLOSE,L")"},
};
static const struct { const wchar_t *w; int cmd; } WHOLE_BE[]={
    {L"стоп",CMD_STOP},{L"хопіць",CMD_STOP},{L"адправіць",CMD_ENTER},{L"адпраў",CMD_ENTER},{L"выдалі слова",CMD_DELWORD},{L"выдаліць слова",CMD_DELWORD},
    {L"адмяні",CMD_UNDO},{L"адмяніць",CMD_UNDO},{L"выдалі",CMD_UNDO},{L"выдаліць",CMD_UNDO},
}, WHOLE_KY[]={
    {L"токто",CMD_STOP},{L"стоп",CMD_STOP},{L"жөнөт",CMD_ENTER},{L"сөздү өчүр",CMD_DELWORD},{L"өчүр",CMD_UNDO},{L"жокко чыгар",CMD_UNDO},
}, WHOLE_TK[]={
    {L"dur",CMD_STOP},{L"stop",CMD_STOP},{L"iber",CMD_ENTER},{L"ugrat",CMD_ENTER},{L"sözi poz",CMD_DELWORD},{L"poz",CMD_UNDO},{L"ýatyr",CMD_UNDO},
}, WHOLE_TG[]={
    {L"ист",CMD_STOP},{L"бас",CMD_STOP},{L"стоп",CMD_STOP},{L"фирист",CMD_ENTER},{L"калимаро нест кун",CMD_DELWORD},{L"нест кун",CMD_UNDO},{L"бекор кун",CMD_UNDO},
};
static int words_of(const wchar_t *s,const wchar_t **w,int *wl,int max){ int n=0; while(*s&&n<max){ while(*s==L' ')s++; if(!*s)break; w[n]=s; while(*s&&*s!=L' ')s++; wl[n]=(int)(s-w[n]); n++; } return n; }
static int tok_is(Tok *t,const wchar_t *w){ return (t->k==T_WORD)&&!wcscmp(t->s,w); }
// совпадает ли фраза-шаблон с токенами начиная с i; возвращает число слов
static int match(Tok *t,int n,int i,const wchar_t *phrase){
    const wchar_t *w[8]; int wl[8], m=words_of(phrase,w,wl,8); if(i+m>n)return 0;
    for(int j=0;j<m;j++){ if(t[i+j].k!=T_WORD)return 0; if((int)wcslen(t[i+j].s)!=wl[j]||wcsncmp(t[i+j].s,w[j],wl[j]))return 0; }
    return m;
}

/* ---------- числа ---------- */
static const wchar_t *U1[]={L"ноль",L"один",L"два",L"три",L"четыре",L"пять",L"шесть",L"семь",L"восемь",L"девять"};
static const wchar_t *TEEN[]={L"десять",L"одиннадцать",L"двенадцать",L"тринадцать",L"четырнадцать",L"пятнадцать",L"шестнадцать",L"семнадцать",L"восемнадцать",L"девятнадцать"};
static const wchar_t *TENS[]={0,0,L"двадцать",L"тридцать",L"сорок",L"пятьдесят",L"шестьдесят",L"семьдесят",L"восемьдесят",L"девяносто"};
static const wchar_t *HUN[]={0,L"сто",L"двести",L"триста",L"четыреста",L"пятьсот",L"шестьсот",L"семьсот",L"восемьсот",L"девятьсот"};
// класс: 3 сотни, 2 десятки, 1 единицы/10-19; mul: 1000/1000000
static int num_of(const wchar_t *s,int *cls,long *mul){
    *mul=0;
    for(int i=0;i<10;i++){ if(!wcscmp(s,U1[i])){*cls=1;return i;} if(!wcscmp(s,TEEN[i])){*cls=1;return 10+i;} if(TENS[i]&&!wcscmp(s,TENS[i])){*cls=2;return i*10;} if(HUN[i]&&!wcscmp(s,HUN[i])){*cls=3;return i*100;} }
    if(!wcscmp(s,L"одна")||!wcscmp(s,L"одно")){*cls=1;return 1;} if(!wcscmp(s,L"две")){*cls=1;return 2;}
    if(!wcscmp(s,L"тысяча")||!wcscmp(s,L"тысячи")||!wcscmp(s,L"тысяч")){*cls=4;*mul=1000;return 0;}
    if(!wcscmp(s,L"миллион")||!wcscmp(s,L"миллиона")||!wcscmp(s,L"миллионов")){*cls=4;*mul=1000000;return 0;}
    return -1;
}
static int ordinal(const wchar_t *s){
    static const wchar_t *P[]={L"перв",L"втор",L"трет",L"четверт",L"пят",L"шест",L"седьм",L"восьм",L"девят",L"десят",L"одиннадцат",L"двенадцат",L"тринадцат",L"четырнадцат",L"пятнадцат",L"шестнадцат",L"семнадцат",L"восемнадцат",L"девятнадцат",L"двадцат",L"тридцат",L"сорок",L"пятидесят",L"шестидесят",L"семидесят",L"восьмидесят",L"девяност",L"сот",L"двухсот",L"трехсот",L"тысячн",L"миллионн",0};
    for(int i=0;P[i];i++) if(!wcsncmp(s,P[i],wcslen(P[i]))) return 1; return 0;
}
static void tok_free(Tok *t);
static int numbers(Tok *t,int n){
    int o=0;
    for(int i=0;i<n;){
        int cls; long mul; if(t[i].k!=T_WORD||num_of(t[i].s,&cls,&mul)<0){ t[o++]=t[i++]; continue; }
        long total=0,grp=0; int last=9,lastMul=2000000000,j=i,cnt=0,any=0;
        while(j<n&&t[j].k==T_WORD){ long m; int c,v=num_of(t[j].s,&c,&m); if(v<0)break;
            if(c==4){ if(m>=lastMul)break; total+=(grp?grp:1)*m; grp=0; last=9; lastMul=(int)m; }
            else { if(c>=last)break; if(c==1&&last==2&&v>=10)break; if(v==0&&(cnt||(j+1<n&&t[j+1].k==T_WORD&&num_of(t[j+1].s,&c,&m)>=0)))break; grp+=v; last=c; }
            j++; cnt++; any=1; }
        if(!any){ t[o++]=t[i++]; continue; }
        if(j<n&&t[j].k==T_WORD&&ordinal(t[j].s)){ for(int k=i;k<j;k++)t[o++]=t[k]; i=j; continue; }
        long val=total+grp;
        if(cnt>=2||val>=10){ wchar_t b[32]; swprintf(b,32,L"%ld",val); for(int k=i;k<j;k++)tok_free(&t[k]); t[o].k=T_LIT; t[o].s=dup(b,-1); t[o].orig=NULL; t[o].first=0; o++; }
        else for(int k=i;k<j;k++) t[o++]=t[k];
        i=j;
    }
    return o;
}

static void tok_free(Tok *t){ if(t->orig&&t->orig!=t->s)free(t->orig); free(t->s); t->orig=NULL; }
#define TBL(a) a, (int)(sizeof a/sizeof*a)
int tx_process(const wchar_t *raw,wchar_t *out,int cap,TxState *st,const TxOpt *op,int *cmd){
    static Tok t[MAXT]; int n=0; *cmd=CMD_NONE; out[0]=0;
    // модель со знаками иногда склеивает: «метро.Не», «привет,как» → ставим пробел (но «10:00», «3,5», «т.е.» не трогаем)
    static wchar_t fixed[8192];
    if(op->rich){ int o=0; for(const wchar_t *p=raw;*p&&o<8190;p++){ fixed[o++]=*p;
            wchar_t nx=p[1]; int sent=(*p==L'.'||*p==L'!'||*p==L'?'||*p==0x2026), mid=(*p==L','||*p==L';'||*p==L':');
            if(nx&&((sent&&tx_lower(nx)!=nx)||(mid&&is_letter(nx)&&!(nx>=L'0'&&nx<=L'9')))&&o<8190) fixed[o++]=L' '; }
        fixed[o]=0; raw=fixed; }
    // разбор на слова и знаки
    { const wchar_t *w[MAXT]; int wl[MAXT]; int m=words_of(raw,w,wl,MAXT), firstDone=0;
      for(int i=0;i<m&&n<MAXT-8;i++){
        const wchar_t *b=w[i],*e=w[i]+wl[i],*cb=b,*ce=e;
        if(op->rich){ while(cb<ce&&!is_wordch(norm_ap(*cb)))cb++; while(ce>cb&&!is_wordch(ce[-1]))ce--; }
        for(const wchar_t *p=b;p<cb;p++){ wchar_t c=*p; int k=-1;
            if(c==L'('||c==L'«'||c==L'"'||c==L'“'||c==L'„')k=T_OPEN; else if(c==L'—'||c==L'–')k=T_DASH;
            if(k>=0){ t[n].k=k; t[n].s=dup(c==L'–'?L"—":(wchar_t[]){c,0},-1); t[n].orig=NULL; t[n].first=2; n++; } }
        if(ce>cb){ t[n].k=T_WORD; t[n].orig=dup(cb,(int)(ce-cb)); t[n].s=dup(cb,(int)(ce-cb));
            for(wchar_t*q=t[n].s;*q;q++){ *q=norm_ap(tx_lower(*q)); if(*q==0x451)*q=0x435; }
            t[n].first=!firstDone; firstDone=1; n++; }
        for(const wchar_t *p=ce;p<e&&n<MAXT-1;p++){ wchar_t c=*p; int k=-1;
            if(c==L'.'||c==L'!'||c==L'?'||c==L'…')k=T_END; else if(c==L','||c==L';'||c==L':'||c==L')'||c==L'»'||c==L'"'||c==L'”')k=T_CLOSE;
            if(k>=0){ t[n].k=k; t[n].s=dup((wchar_t[]){c,0},-1); t[n].orig=NULL; t[n].first=2; n++; } }
      } }
    if(!n) return 0;
    // знаки от сервиса можно выключить
    if(op->rich&&!op->enginePunct){ int o=0; for(int i=0;i<n;i++){ if(t[i].first==2&&(t[i].k==T_END||t[i].k==T_CLOSE)){tok_free(&t[i]);continue;} t[o++]=t[i]; } n=o; }
    // команда на всю фразу (знаки от сервиса не мешают)
    { int wi[MAXT],nw=0,other=0; for(int i=0;i<n;i++){ if(t[i].k==T_WORD)wi[nw++]=i; else if(t[i].first!=2)other=1; }
      static Tok tw[MAXT]; for(int i=0;i<nw;i++)tw[i]=t[wi[i]];
      const struct { const wchar_t *w; int cmd; } *W0; int nW0;
      switch(op->lang){
        #define SELW(T) W0=(void*)T; nW0=(int)(sizeof T/sizeof*T); break;
        case 1: SELW(WHOLE_EN) case 2: SELW(WHOLE_UZ) case 3: SELW(WHOLE_KK) case 4: SELW(WHOLE_BE) case 5: SELW(WHOLE_KY) case 6: SELW(WHOLE_TK) case 7: SELW(WHOLE_TG) default: SELW(WHOLE) }
      if(!other&&nw) for(int c=0;c<nW0;c++){ int m=match(tw,nw,0,W0[c].w); if(m&&m==nw){ *cmd=W0[c].cmd; for(int i=0;i<n;i++)tok_free(&t[i]); return 0; } } }
    // личный словарь: новые правила важнее старых
    for(int r=nR-1;r>=0;r--){
        for(int i=0;i+R[r].nk<=n;i++){
            int ok=1; for(int j=0;j<R[r].nk;j++) if(t[i+j].k!=T_WORD||wcscmp(t[i+j].s,R[r].kw[j])){ok=0;break;}
            if(!ok)continue;
            int fst=t[i].first; for(int j=0;j<R[r].nk;j++)tok_free(&t[i+j]);
            t[i].k=T_LIT; t[i].s=dup(R[r].val,-1); t[i].orig=NULL; t[i].first=fst;
            memmove(t+i+1,t+i+R[r].nk,(n-i-R[r].nk)*sizeof(Tok)); n-=R[r].nk-1;
            if(!t[i].s[0]){ tok_free(&t[i]); memmove(t+i,t+i+1,(n-i-1)*sizeof(Tok)); n--; i--; }
        }
    }
    // знаки препинания голосом
    if(op->voiceCmds){
        const struct { const wchar_t *w; int k; const wchar_t *s; } *P0; int nP;
        switch(op->lang){
        #define SELP(T) P0=(void*)T; nP=(int)(sizeof T/sizeof*T); break;
        case 1: SELP(PUN_EN) case 2: SELP(PUN_UZ) case 3: SELP(PUN_KK) case 4: SELP(PUN_BE) case 5: SELP(PUN_KY) case 6: SELP(PUN_TK) case 7: SELP(PUN_TG) default: SELP(PUN) }
        for(int i=0;i<n;i++){
            if(op->lang==0&&tok_is(&t[i],L"точка")&&i+1<n&&(tok_is(&t[i+1],L"зрения")||tok_is(&t[i+1],L"опоры")))continue;
            for(int p=0;p<nP;p++){ int m=match(t,n,i,P0[p].w); if(!m)continue;
                // сервис мог сам поставить знак после слова-команды: «запятая,» → убираем лишний
                int pk=P0[p].k==T_END||P0[p].k==T_CLOSE, drop=0; while(pk&&i+m+drop<n&&t[i+m+drop].first==2&&(t[i+m+drop].k==T_END||t[i+m+drop].k==T_CLOSE))drop++;
                for(int j=0;j<m+drop;j++)tok_free(&t[i+j]); t[i].k=P0[p].k; t[i].s=dup(P0[p].s,-1); t[i].orig=NULL; t[i].first=0;
                // и знак перед ним: «привет, запятая» → «привет,»
                memmove(t+i+1,t+i+m+drop,(n-i-m-drop)*sizeof(Tok)); n-=m+drop-1;
                if(pk&&i>0&&t[i-1].first==2&&(t[i-1].k==T_END||t[i-1].k==T_CLOSE||t[i-1].k==T_DASH)){ tok_free(&t[i-1]); memmove(t+i-1,t+i,(n-i)*sizeof(Tok)); n--; i--; }
                break; }
        }
    }
    if(op->digits&&op->lang==0&&!op->rich) n=numbers(t,n);
    // сборка строки
    int o=0;
    #define PUT(c) do{ if(o<cap-1) out[o++]=(c); }while(0)
    for(int i=0;i<n;i++){
        Tok *x=&t[i];
        switch(x->k){
        case T_WORD: case T_LIT: {
            const wchar_t *w=(x->k==T_WORD&&op->rich&&x->orig)?x->orig:x->s;
            if(st->needSpace)PUT(L' ');
            int restUpper=w[0]&&has_upper(w+1);
            for(int j=0;w[j];j++){ wchar_t c=w[j];
                if(j==0){ if(st->capNext){ if(!(x->k==T_LIT&&has_upper(w)))c=tx_upper(c); }
                          else if(op->rich&&x->first==1&&x->k==T_WORD&&!restUpper)c=tx_lower(c); }   // сервис сам ставит заглавную в начале кусочка
                PUT(c); }
            st->needSpace=1; st->capNext=0; break; }
        case T_END: case T_CLOSE:
            while(o>0&&out[o-1]==L' ')o--;
            for(int j=0;x->s[j];j++)PUT(x->s[j]);
            st->needSpace=1; if(x->k==T_END)st->capNext=1; break;
        case T_OPEN: if(st->needSpace)PUT(L' '); for(int j=0;x->s[j];j++)PUT(x->s[j]); st->needSpace=0; break;
        case T_DASH: PUT(L' '); PUT(0x2014); st->needSpace=1; break;
        case T_HYPH: for(int j=0;x->s[j];j++)PUT(x->s[j]); st->needSpace=0; break;
        case T_NL: for(int j=0;x->s[j];j++)PUT(L'\n'); st->needSpace=0; st->capNext=1; break;
        }
        tok_free(x);
    }
    out[o]=0; return o;
}

/* ---------- обучение на исправлениях ---------- */
typedef struct { wchar_t s[64]; wchar_t raw[96]; } W;
static int split_w(const wchar_t *s,W *w,int max){
    int n=0;
    while(*s&&n<max){
        while(*s&&(*s==L' '||*s==L'\n'||*s==L'\t'||*s==L'\r'))s++; if(!*s)break;
        const wchar_t *b=s; while(*s&&*s!=L' '&&*s!=L'\n'&&*s!=L'\t'&&*s!=L'\r')s++;
        const wchar_t *e=s, *cb=b, *ce=e;
        while(cb<ce&&!is_letter(*cb))cb++; while(ce>cb&&!is_letter(ce[-1]))ce--;
        if(ce==cb)continue;                                   // только знаки: не слово
        int k=(int)(ce-cb); if(k>63)k=63; memcpy(w[n].s,cb,k*sizeof(wchar_t)); w[n].s[k]=0;
        // для замены берём слово с внутренними знаками (т.е., Lo-Pro), без внешних
        memcpy(w[n].raw,cb,k*sizeof(wchar_t)); w[n].raw[k]=0;
        n++;
    }
    return n;
}
static int same(const wchar_t *a,const wchar_t *b){
    if(!wcscmp(a,b))return 1;
    // одинаковы без регистра, а напечатано с большой буквы (просто начало предложения) — не ошибка
    size_t n=wcslen(a); if(n!=wcslen(b))return 0;
    for(size_t i=0;i<n;i++) if(tx_lower(a[i])!=tx_lower(b[i]))return 0;
    return tx_lower(b[0])==b[0] ? 0 : (a[0]!=tx_lower(a[0]));
}
int tx_learn(const wchar_t *typed,const wchar_t *fixed,wchar_t *info,int cap){
    static W a[200],b[200]; int n=split_w(typed,a,200),m=split_w(fixed,b,200),learned=0; info[0]=0;
    static short L[201][201];
    for(int i=n;i>=0;i--)for(int j=m;j>=0;j--) L[i][j]= (i==n||j==m)?0: same(a[i].s,b[j].s)? L[i+1][j+1]+1 : (L[i+1][j]>L[i][j+1]?L[i+1][j]:L[i][j+1]);
    int i=0,j=0;
    while(i<n||j<m){
        if(i<n&&j<m&&same(a[i].s,b[j].s)){i++;j++;continue;}
        int i0=i,j0=j;
        while((i<n||j<m)&&!(i<n&&j<m&&same(a[i].s,b[j].s)&&L[i][j]==L[i+1][j+1]+1)){
            if(j>=m||(i<n&&L[i+1][j]>=L[i][j+1]))i++; else j++; }
        int hn=i-i0, fn=j-j0;
        // одно слово с другим окончанием («диктовку» → «диктовки»): учим вместе с соседним словом, иначе испортим верные случаи
        int ext=0;
        if(hn==1&&fn==1){ int k=0; while(a[i0].s[k]&&tx_lower(a[i0].s[k])==tx_lower(b[j0].s[k]))k++;
            int caseOnly=!a[i0].s[k]&&!b[j0].s[k];
            if(!caseOnly&&k>=3&&k>=(int)wcslen(a[i0].s)-3){ if(i0>0&&j0>0){i0--;j0--;ext=1;} else if(i<n&&j<m){i++;j++;ext=1;} } }
        hn=i-i0; fn=j-j0; (void)ext;
        if(hn>=1&&hn<=4&&fn>=1&&fn<=6){
            wchar_t key[300]=L"",val[300]=L""; int bad=0;
            for(int k=i0;k<i;k++){ for(wchar_t*q=a[k].s;*q;q++) if(*q>=L'0'&&*q<=L'9')bad=1; if(k>i0)wcscat(key,L" "); wcsncat(key,a[k].s,200); }
            for(int k=j0;k<j;k++){ if(k>j0)wcscat(val,L" "); wcsncat(val,b[k].raw,200); }
            if(tx_lower(a[i0].s[0])!=a[i0].s[0]&&tx_lower(b[j0].raw[0])!=b[j0].raw[0]&&tx_lower(a[i0].s[0])==tx_lower(b[j0].raw[0])) val[0]=tx_lower(val[0]);   // заглавная от начала предложения
            lower_str(key); norm_key(key);
            wchar_t lv[300]; wcscpy(lv,val); lower_str(lv);
            if(!bad&&(wcscmp(key,lv)!=0||has_upper(val))){
                if(wcscmp(key,val)){ rules_add(key,val); learned++;
                    int l=(int)wcslen(info); if(l<cap-80) swprintf(info+l,cap-l,L"%ls«%ls» → «%ls»",l?L", ":L"",key,val); }
            }
        }
    }
    return learned;
}
