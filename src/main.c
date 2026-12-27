/* Codigo da Biblia - ebook da Tora para macOS, em C puro.
   Janela: recursos a esquerda, texto com rolagem a direita.
   Texto hebraico completo dos 5 livros embutido (fonte: Sefaria, CC-BY-SA).
   Recursos: busca, ELS (saltos) com seed, calculadora cientifica, LaTeX. */
#include <objc/objc.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include "torah_embedded.h"

typedef struct { double x, y; } Point;
typedef struct { double w, h; } Size;
typedef struct { Point origin; Size size; } Rect;
typedef struct { unsigned long location, length; } Range;
static Class cls(const char *n) { return objc_getClass(n); }
static SEL sel(const char *n) { return sel_registerName(n); }
static id str(const char *s) { return ((id (*)(id, SEL, const char *))objc_msgSend)((id)cls("NSString"), sel("stringWithUTF8String:"), s ? s : ""); }
static id msg(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, sel(s)); }
static id msg1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, sel(s), a); }
static void vmsg1(id o, const char *s, id a) { ((void (*)(id, SEL, id))objc_msgSend)(o, sel(s), a); }
static void vmsgb(id o, const char *s, bool a) { ((void (*)(id, SEL, bool))objc_msgSend)(o, sel(s), a); }
static void vmsgl(id o, const char *s, long a) { ((void (*)(id, SEL, long))objc_msgSend)(o, sel(s), a); }
static id allocInit(const char *n) { return msg(msg((id)cls(n), "alloc"), "init"); }
static id viewWithFrame(const char *n, Rect f) { return ((id (*)(id, SEL, Rect))objc_msgSend)(msg((id)cls(n), "alloc"), sel("initWithFrame:"), f); }
static Rect rect(double x, double y, double w, double h) { Rect r = {{x, y}, {w, h}}; return r; }
static const char *utf8(id o) { id s = msg(o, "stringValue"); return s ? ((const char *(*)(id, SEL))objc_msgSend)(s, sel("UTF8String")) : ""; }

static const char *BOOK_TITLES[] = {"בראשית", "שמות", "ויקרא", "במדבר", "דברים"};
static const char *BOOK_TEXTS[] = {TORAH_GENESIS, TORAH_EXODUS, TORAH_LEVITICUS, TORAH_NUMBERS, TORAH_DEUTERONOMY};
#define NBOOKS 5
static id gTextView, gElsTerm, gElsLength, gElsSkip, gSeed, gCalc, gLatex, gStatus, gController, gStreamTimer; static const char *gStreamCursor; static int gStreamBook; static bool gStreamFull, gStreamFirst; static void stopStream(void); static char *gBookDisplay[NBOOKS];
static double gFontSize = 20.0;
static void applyFont(void) { vmsg1(gTextView, "setFont:", ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"), sel("systemFontOfSize:"), gFontSize)); }
static void setStatus(const char *s) { if (gStatus) vmsg1(gStatus, "setStringValue:", str(s)); }
static void showText(const char *text, bool rtl) { stopStream();
    vmsg1(gTextView, "setString:", str(text));
    vmsgl(gTextView, "setAlignment:", rtl ? 3L : 0L); /* NSTextAlignmentJustified: texto justificado */
    vmsgl(gTextView, "setBaseWritingDirection:", rtl ? -1L : 0L);
    applyFont();
    Range top = {0, 0};
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), top);
}

static void transliterate(const char *word, char *out, size_t outCap);
/* Transliteracao alfanumerica automatica abaixo de cada versiculo hebraico. */
static char *buildDisplay(const char *text) {
    size_t cap = strlen(text) * 2 + 4096, len = 0;
    char *out = malloc(cap); out[0] = 0;
    const char *p = text;
    while (*p) {
        const char *line = p; while (*p && *p != '\n') p++;
        size_t lineLen = (size_t)(p - line); if (*p) p++;
        if (len + lineLen + 4096 > cap) { while (len + lineLen + 4096 > cap) cap *= 2; out = realloc(out, cap); }
        if (!lineLen || !isdigit((unsigned char)line[0])) continue;
        if (!lineLen || !isdigit((unsigned char)line[0])) continue;
        const char *space = memchr(line, ' ', lineLen); if (!space) continue; if (len) out[len++] = ' '; memcpy(out + len, space + 1, (size_t)(line + lineLen - (space + 1))); len += (size_t)(line + lineLen - (space + 1)); out[len] = 0; continue; } return out;
}
static void stopStream(void){ if(gStreamTimer){ msg(gStreamTimer,"invalidate"); gStreamTimer=NULL; } gStreamCursor=NULL; } static char *nextChunk(size_t budget){ size_t cap=budget+8192,len=0; char *out=malloc(cap); out[0]=0; while(gStreamCursor && *gStreamCursor && len<budget){ const char *line=gStreamCursor; while(*gStreamCursor && *gStreamCursor!= 10) gStreamCursor++;; size_t lineLen=(size_t)(gStreamCursor-line); if(*gStreamCursor) gStreamCursor++; if(!lineLen || !isdigit((unsigned char)line[0])) continue; const char *space=memchr(line,' ',lineLen); if(!space) continue; size_t add=(size_t)(line+lineLen-(space+1)); if(len+add+2>cap){ while(len+add+2>cap) cap*=2; out=realloc(out,cap); } if(!gStreamFirst) out[len++]=' '; gStreamFirst=false; memcpy(out+len,space+1,add); len+=add; out[len]=0; } if(gStreamCursor && !*gStreamCursor){ if(gStreamFull && gStreamBook+1<NBOOKS){ gStreamBook++; gStreamCursor=BOOK_TEXTS[gStreamBook]; } else gStreamCursor=NULL; } return out; } static void appendChunk(const char *chunk){ if(!*chunk) return; id style=allocInit("NSMutableParagraphStyle"); vmsgl(style,"setAlignment:",3L); vmsgl(style,"setBaseWritingDirection:",-1L); id font=((id(*)(id,SEL,double))objc_msgSend)((id)cls("NSFont"),sel("systemFontOfSize:"),gFontSize); id attrs=((id(*)(id,SEL,id,id,id,id,id))objc_msgSend)((id)cls("NSDictionary"),sel("dictionaryWithObjectsAndKeys:"),font,str("NSFont"),style,str("NSParagraphStyle"),NULL); id attrStr=((id(*)(id,SEL,id,id))objc_msgSend)(msg((id)cls("NSAttributedString"),"alloc"),sel("initWithString:attributes:"),str(chunk),attrs); id storage=msg(gTextView,"textStorage"); msg(storage,"beginEditing"); vmsg1(storage,"appendAttributedString:",attrStr); msg(storage,"endEditing"); } static void streamStep(void){ if(!gStreamCursor){ stopStream(); return; } char *chunk=nextChunk(16384); appendChunk(chunk); free(chunk); if(!gStreamCursor) stopStream(); } static void onStream(id self, SEL cmd, id sender){ (void)self; (void)cmd; (void)sender; streamStep(); } static void startStream(bool full, int book){ stopStream(); gStreamFull=full; gStreamBook=book; gStreamCursor=BOOK_TEXTS[book]; gStreamFirst=true; vmsg1(gTextView,"setString:",str("")); vmsgl(gTextView,"setAlignment:",3L); vmsgl(gTextView,"setBaseWritingDirection:",-1L); applyFont(); Range top={0,0}; ((void(*)(id,SEL,Range))objc_msgSend)(gTextView,sel("scrollRangeToVisible:"),top); char *chunk=nextChunk(8192); appendChunk(chunk); free(chunk); if(gStreamCursor && gController) gStreamTimer=((id(*)(id,SEL,double,id,SEL,id,bool))objc_msgSend)((id)cls("NSTimer"),sel("scheduledTimerWithTimeInterval:target:selector:userInfo:repeats:"),0.05,gController,sel("streamStep:"),NULL,true); else while(gStreamCursor) streamStep(); }
static void showBookIndex(unsigned long i) { if (i >= NBOOKS) return; startStream(false, (int)i); setStatus(BOOK_TITLES[i]); return;
    if (i >= NBOOKS) return;
    if (!gBookDisplay[i]) gBookDisplay[i] = buildDisplay(BOOK_TEXTS[i]);
    showText(gBookDisplay[i], true); setStatus(BOOK_TITLES[i]);
}
static char *gFullDisplay;
static void showTorahFull(void) { startStream(true, 0); setStatus("הכל"); return;
    if (!gFullDisplay) {
        size_t total = 256; for (int i = 0; i < NBOOKS; i++) total += strlen(BOOK_TEXTS[i]) + 8;
        char *all = malloc(total); all[0] = 0;
        
        for (int i = 0; i < NBOOKS; i++) { strcat(all, BOOK_TEXTS[i]); strcat(all, "\n\n"); }
        gFullDisplay = buildDisplay(all); free(all);
    }
    showText(gFullDisplay, true);
    setStatus("Tora completa. Clique numa palavra hebraica.");
}
static void onFull(id self, SEL cmd, id sender) { (void)self; (void)cmd; (void)sender; showTorahFull(); }
static void onBook(id self, SEL cmd, id sender) { (void)self; (void)cmd; id t = msg(sender, "title"); const char *s = ((const char *(*)(id, SEL))objc_msgSend)(t, sel("UTF8String")); for (int i = 0; i < NBOOKS; i++) if (s && !strcmp(s, BOOK_TITLES[i])) showBookIndex(i); }
static void onBigger(id self, SEL cmd, id sender) { (void)self; (void)cmd; (void)sender; if (gFontSize < 44) gFontSize += 2; applyFont(); }
static void onSmaller(id self, SEL cmd, id sender) { (void)self; (void)cmd; (void)sender; if (gFontSize > 10) gFontSize -= 2; applyFont(); }
static void onSearch(id self, SEL cmd, id sender) {
    (void)self; (void)cmd;
    id query = msg(sender, "stringValue"), text = msg(gTextView, "string");
    if (!query || !text) return;
    Range r = ((Range (*)(id, SEL, id, unsigned long))objc_msgSend)(text, sel("rangeOfString:options:"), query, 1UL);
    if (r.location == (unsigned long)-1) { setStatus("Nao encontrado."); return; }
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("setSelectedRange:"), r);
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), r);
    setStatus("Encontrado.");
}

static double evalFormula(const char *expr, double n, bool *ok);
/* ---------- ELS: sequencias de letras equidistantes ---------- */
static uint32_t decodeUtf8(const char **p) {
    const unsigned char *s = (const unsigned char *)*p; uint32_t cp; int n;
    if (*s < 0x80) { cp = *s; n = 1; }
    else if ((*s & 0xE0) == 0xC0) { cp = *s & 0x1F; n = 2; }
    else if ((*s & 0xF0) == 0xE0) { cp = *s & 0x0F; n = 3; }
    else { cp = *s & 0x07; n = 4; }
    for (int i = 1; i < n; i++) cp = (cp << 6) | (s[i] & 0x3F);
    *p += n; return cp;
}
static uint32_t normalizeHebrew(uint32_t cp) {
    switch (cp) { case 0x05DA: return 0x05DB; case 0x05DD: return 0x05DE; case 0x05DF: return 0x05E0; case 0x05E3: return 0x05E4; case 0x05E5: return 0x05E6; default: return cp; }
}
static bool isHebrewLetter(uint32_t cp) { return cp >= 0x05D0 && cp <= 0x05EA; }
static uint32_t *gLetters; static uint8_t *gLetterBook; static uint32_t *gLetterRef;
static char (*gRefs)[16]; static size_t gNLetters, gNRefs;
static void buildLetters(void) {
    if (gLetters) return;
    size_t cap = 400000, refCap = 8192;
    gLetters = malloc(cap * sizeof(uint32_t)); gLetterBook = malloc(cap); gLetterRef = malloc(cap * sizeof(uint32_t)); gRefs = malloc(refCap * sizeof(*gRefs));
    for (int b = 0; b < NBOOKS; b++) {
        const char *p = BOOK_TEXTS[b];
        while (*p) {
            const char *line = p; while (*p && *p != '\n') p++; if (*p) p++;
            char ref[16] = ""; if (isdigit((unsigned char)line[0])) sscanf(line, "%15[^ ]", ref);
            if (gNRefs == refCap) { refCap *= 2; gRefs = realloc(gRefs, refCap * sizeof(*gRefs)); }
            strcpy(gRefs[gNRefs], ref); uint32_t refIdx = (uint32_t)gNRefs++;
            const char *q = line;
            while (q < p) { uint32_t cp = decodeUtf8(&q); if (!isHebrewLetter(cp)) continue;
                if (gNLetters == cap) { cap *= 2; gLetters = realloc(gLetters, cap * sizeof(uint32_t)); gLetterBook = realloc(gLetterBook, cap); gLetterRef = realloc(gLetterRef, cap * sizeof(uint32_t)); }
                gLetters[gNLetters] = normalizeHebrew(cp); gLetterBook[gNLetters] = (uint8_t)b; gLetterRef[gNLetters] = refIdx; gNLetters++; }
        }
    }
}

/* ---------- Clique numa palavra: transliteracao em letras portuguesas ---------- */
static void transliterate(const char *word, char *out, size_t outCap) {
    size_t len = 0; out[0] = 0; char prevVowel = 0;
    const char *p = word;
    while (*p && len + 8 < outCap) {
        uint32_t cp = decodeUtf8(&p);
        if (!isHebrewLetter(cp)) continue;
        char vowel = 0; bool dagesh = false, sinDot = false;
        const char *q = p;
        while (*q) { const char *save = q; uint32_t m = decodeUtf8(&q);
            if (m < 0x0591 || m > 0x05C7) { q = save; break; }
            if (m == 0x05BC) dagesh = true;
            else if (m == 0x05C2) sinDot = true;
            else if (m == 0x05B0 || m == 0x05B1 || m == 0x05B5 || m == 0x05B6) vowel = 'e';
            else if (m == 0x05B2 || m == 0x05B7 || m == 0x05B8) vowel = 'a';
            else if (m == 0x05B3 || m == 0x05B9 || m == 0x05BA || m == 0x05C7) vowel = 'o';
            else if (m == 0x05B4) vowel = 'i';
            else if (m == 0x05BB) vowel = 'u';
        }
        p = q;
        const char *cons = "";
        switch (cp) {
            case 0x05D0: case 0x05E2: cons = ""; break; /* alef, ayin */
            case 0x05D1: cons = dagesh ? "b" : "v"; break;
            case 0x05D2: cons = "g"; break; case 0x05D3: cons = "d"; break;
            case 0x05D4: cons = (vowel || dagesh || prevVowel == 'a') ? "h" : ""; break;
            case 0x05D5: cons = vowel == 'o' ? "" : (dagesh && !vowel ? "" : "v"); if (dagesh && !vowel) vowel = 'u'; break;
            case 0x05D6: cons = "z"; break; case 0x05D7: cons = "kh"; break;
            case 0x05D8: cons = "t"; break;
            case 0x05D9: cons = (!vowel && (prevVowel == 'i' || prevVowel == 'e')) ? "" : "y"; break;
            case 0x05DA: case 0x05DB: cons = dagesh ? "k" : "kh"; break;
            case 0x05DC: cons = "l"; break; case 0x05DD: case 0x05DE: cons = "m"; break;
            case 0x05DF: case 0x05E0: cons = "n"; break; case 0x05E1: cons = "s"; break;
            case 0x05E3: case 0x05E4: cons = dagesh ? "p" : "f"; break;
            case 0x05E5: case 0x05E6: cons = "ts"; break; case 0x05E7: cons = "q"; break;
            case 0x05E8: cons = "r"; break; case 0x05E9: cons = sinDot ? "s" : "sh"; break;
            case 0x05EA: cons = "t"; break;
        }
        len += (size_t)snprintf(out + len, outCap - len, "%s", cons);
        if (vowel) { out[len++] = vowel; out[len] = 0; prevVowel = vowel; }
    }
}
static bool gSelectingWord;
static void onSelectionChanged(id self, SEL cmd, id note) {
    (void)self; (void)cmd; if (gSelectingWord || gStreamCursor) return;
    id tv = msg(note, "object"); if (!tv) tv = gTextView;
    id text = msg(tv, "string"); if (!text) return;
    Range selRange = ((Range (*)(id, SEL))objc_msgSend)(tv, sel("selectedRange"));
    unsigned long textLen = ((unsigned long (*)(id, SEL))objc_msgSend)(text, sel("length"));
    if (!textLen || selRange.location > textLen) return;
    unsigned long pos = selRange.location < textLen ? selRange.location : textLen - 1;
    /* expande o clique para a palavra hebraica inteira */
    unsigned long start = pos, end = pos;
    while (start > 0) { unsigned short c = ((unsigned short (*)(id, SEL, unsigned long))objc_msgSend)(text, sel("characterAtIndex:"), start - 1); if ((c >= 0x05D0 && c <= 0x05EA) || (c >= 0x0591 && c <= 0x05C7)) start--; else break; }
    while (end < textLen) { unsigned short c = ((unsigned short (*)(id, SEL, unsigned long))objc_msgSend)(text, sel("characterAtIndex:"), end); if ((c >= 0x05D0 && c <= 0x05EA) || (c >= 0x0591 && c <= 0x05C7)) end++; else break; }
    if (end <= start) return;
    Range wordRange = {start, end - start};
    id wordObj = ((id (*)(id, SEL, Range))objc_msgSend)(text, sel("substringWithRange:"), wordRange);
    const char *word = ((const char *(*)(id, SEL))objc_msgSend)(wordObj, sel("UTF8String"));
    if (!word || !*word) return;
    char trans[256]; transliterate(word, trans, sizeof(trans));
    if (!*trans) return;
    gSelectingWord = true;
    ((void (*)(id, SEL, Range))objc_msgSend)(tv, sel("setSelectedRange:"), wordRange);
    gSelectingWord = false;
    char status[512]; snprintf(status, sizeof(status), "%s -> %s", word, trans); setStatus(status);
}
static char *appendf(char *buf, size_t *len, size_t *cap, const char *fmt, ...) {
    char tmp[4096]; va_list ap; va_start(ap, fmt); vsnprintf(tmp, sizeof(tmp), fmt, ap); va_end(ap);
    size_t add = strlen(tmp);
    if (*len + add + 1 > *cap) { while (*len + add + 1 > *cap) *cap *= 2; buf = realloc(buf, *cap); }
    memcpy(buf + *len, tmp, add + 1); *len += add; return buf;
}

/* Palavra ELS em hebraico + transliteracao alfanumerica. */
static void elsWordStrings(const uint32_t *query, size_t qlen, const char *term, char *hebrew, size_t hebrewCap, char *trans, size_t transCap) {
    size_t hl = 0; hebrew[0] = 0;
    for (size_t i = 0; i < qlen && hl + 3 < hebrewCap; i++) {
        hebrew[hl++] = (char)(0xC0 | (query[i] >> 6));
        hebrew[hl++] = (char)(0x80 | (query[i] & 0x3F));
        hebrew[hl] = 0;
    }
    bool hasVowels = false;
    const char *q = term;
    while (*q) { uint32_t cp = decodeUtf8(&q); if (cp >= 0x05B0 && cp <= 0x05BD) hasVowels = true; }
    if (hasVowels) { transliterate(term, trans, transCap); if (*trans) return; }
    static const char *letters[] = {"a","b","g","d","h","v","z","kh","t","y","k","kh","l","m","m","n","n","s","","f","p","ts","ts","q","r","sh","t"};
    trans[0] = 0; size_t tl = 0;
    for (size_t i = 0; i < qlen; i++) {
        const char *part = (query[i] >= 0x05D0 && query[i] <= 0x05EA) ? letters[query[i] - 0x05D0] : "";
        if (tl + 3 < transCap) tl += (size_t)snprintf(trans + tl, transCap - tl, "%s", part);
    }
}

/* Janela de resultados (separada da rolagem principal). */
static id gResultsWindow, gResultsTextView;
static void showResultsWindow(const char *title, const char *text) {
    if (!gResultsWindow) {
        gResultsWindow = ((id (*)(id, SEL, Rect, long, long, bool))objc_msgSend)(msg((id)cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), rect(180, 120, 780, 640), 1L | 2L | 4L | 8L, 2L, false);
        vmsgb(gResultsWindow, "setReleasedWhenClosed:", false);
        id content = msg(gResultsWindow, "contentView");
        id scroll = viewWithFrame("NSScrollView", rect(0, 0, 780, 640));
        vmsgl(scroll, "setAutoresizingMask:", 2L | 16L);
        vmsgb(scroll, "setHasVerticalScroller:", true);
        vmsgb(scroll, "setHasHorizontalScroller:", false);
        gResultsTextView = viewWithFrame("NSTextView", rect(0, 0, 780, 640));
        vmsgb(gResultsTextView, "setEditable:", false);
        vmsgb(gResultsTextView, "setSelectable:", true);
        vmsgl(gResultsTextView, "setAutoresizingMask:", 2L);
        Size inset = {24, 24}; ((void (*)(id, SEL, Size))objc_msgSend)(gResultsTextView, sel("setTextContainerInset:"), inset);
        vmsgb(msg(gResultsTextView, "textContainer"), "setWidthTracksTextView:", true);
        vmsg1(scroll, "setDocumentView:", gResultsTextView);
        vmsg1(content, "addSubview:", scroll);
    }
    vmsg1(gResultsWindow, "setTitle:", str(title));
    vmsg1(gResultsTextView, "setString:", str(text));
    vmsgl(gResultsTextView, "setAlignment:", 4L); /* natural */
    vmsgl(gResultsTextView, "setBaseWritingDirection:", -1L);
    vmsg1(gResultsTextView, "setFont:", ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"), sel("systemFontOfSize:"), 18.0));
    Range top = {0, 0}; ((void (*)(id, SEL, Range))objc_msgSend)(gResultsTextView, sel("scrollRangeToVisible:"), top);
    vmsg1(gResultsWindow, "makeKeyAndOrderFront:", NULL);
}
typedef struct { size_t pos; long step; } ElsHit;
typedef struct { char term[1024]; char seed[256]; long chosenLength; long skipIn; } ElsJob; static bool gElsRunning; static void elsDeliver(const char *results, const char *status){ id arr=((id(*)(id,SEL,id,id,id))objc_msgSend)((id)cls("NSArray"),sel("arrayWithObjects:"),str(results?results:""),str(status?status:""),NULL); ((void(*)(id,SEL,SEL,id,bool))objc_msgSend)(gController,sel("performSelectorOnMainThread:withObject:waitUntilDone:"),sel("elsDone:"),arr,false); } static void *elsWorker(void *arg); static void onElsDone(id self, SEL cmd, id arr){ (void)self; (void)cmd; gElsRunning=false; const char *results=((const char*(*)(id,SEL))objc_msgSend)(((id(*)(id,SEL,unsigned long))objc_msgSend)(arr,sel("objectAtIndex:"),0UL),sel("UTF8String")); const char *status=((const char*(*)(id,SEL))objc_msgSend)(((id(*)(id,SEL,unsigned long))objc_msgSend)(arr,sel("objectAtIndex:"),1UL),sel("UTF8String")); if(results && *results) showResultsWindow("Resultados ELS - frase construida",results); setStatus(status?status:""); } static void onEls(id self, SEL cmd, id sender){ (void)self; (void)cmd; (void)sender; if(gElsRunning){ setStatus("ELS: busca em andamento..."); return; } ElsJob *job=calloc(1,sizeof(ElsJob)); snprintf(job->term,sizeof(job->term),"%s",utf8(gElsTerm)?utf8(gElsTerm):""); snprintf(job->seed,sizeof(job->seed),"%s",utf8(gSeed)?utf8(gSeed):""); job->chosenLength=strtol(utf8(gElsLength),NULL,10); job->skipIn=strtol(utf8(gElsSkip),NULL,10); gElsRunning=true; setStatus("ELS: buscando..."); pthread_t th; if(pthread_create(&th,NULL,elsWorker,job)==0) pthread_detach(th); else { gElsRunning=false; free(job); setStatus("ELS: erro ao iniciar a busca."); } } static void *elsWorker(void *arg) { ElsJob *job=arg;
    buildLetters();
    /* Frase de entrada: uma ou mais palavras hebraicas separadas por espaco.
       ELS: somente letras hebraicas do texto bruto, sem interlinear. */
    const char *term = job->term;
    enum { MAX_WORDS = 20 };
    static uint32_t queries[MAX_WORDS][100];
    static size_t qlens[MAX_WORDS];
    static char hebrewWords[MAX_WORDS][512]; char transWords[MAX_WORDS][512];
    int nWords = 0;
    const char *p = term;
    while (*p && nWords < MAX_WORDS) {
        while (*p == ' ') p++;
        if (!*p) break;
        size_t qlen = 0;
        while (*p && *p != ' ') { uint32_t cp = decodeUtf8(&p); if (isHebrewLetter(cp) && qlen < 100) queries[nWords][qlen++] = normalizeHebrew(cp); }
        if (qlen) { qlens[nWords] = qlen; elsWordStrings(queries[nWords], qlen, "", hebrewWords[nWords], 512, transWords[nWords], 512); nWords++; }
    }
    long chosenLength = job->chosenLength;
    if (chosenLength < 0 || chosenLength > 100) { elsDeliver(NULL, "ELS: comprimento deve ser 1-100."); free(job); return NULL; }
    if (!nWords) { if (chosenLength <= 0) { elsDeliver(NULL, "ELS: digite uma palavra ou defina Letras (1-100) para gerar a frase."); free(job); return NULL; } buildLetters(); nWords = 1; qlens[0] = 1; queries[0][0] = gLetters[0]; elsWordStrings(queries[0], 1, "", hebrewWords[0], 512, transWords[0], 512); }
    for (int w = 0; w < nWords; w++) {
        if (chosenLength > 0) {
            if (qlens[w] > (size_t)chosenLength) qlens[w] = (size_t)chosenLength;
            if (qlens[w] > (size_t)chosenLength) qlens[w] = (size_t)chosenLength;
            elsWordStrings(queries[w], qlens[w], "", hebrewWords[w], 512, transWords[w], 512);
        }
        if (qlens[w] < 1 || qlens[w] > 100) { elsDeliver(NULL, "ELS: palavra deve ter 1-100 letras."); free(job); return NULL; }
    }
    long skipIn = job->skipIn;
    const char *seedText = job->seed;
    while (*seedText == ' ') seedText++;
    /* Seed/formula drives the search intervals:
       - formula in n (ex.: 7*n+1, n*n, 2^n): intervals = formula(1..50)
       - plain integer seed: 50 intervals from a deterministic LCG
       - empty: the skip field, or 2..200 when that is empty too. */
    long intervals[256]; int nIntervals = 0;
    if (*seedText) {
        bool hasVar = false;
        for (const char *q = seedText; *q; q++) if ((*q == 'n' || *q == 'x') && !isalpha((unsigned char)q[1]) && (q == seedText || !isalpha((unsigned char)q[-1]))) hasVar = true;
        if (hasVar) {
            for (int n = 1; n <= 50; n++) { bool ok; double v = evalFormula(seedText, n, &ok); if (!ok) break; long skip = lround(v); if (skip < 1 || skip > 100000) continue; bool dup = false; for (int i = 0; i < nIntervals; i++) if (intervals[i] == skip) dup = true; if (!dup) intervals[nIntervals++] = skip; }
        } else {
            uint64_t state = (uint64_t)strtoll(seedText, NULL, 10); if (!state) state = 1;
            for (int i = 0; i < 50; i++) { state = state * 6364136223846793005ULL + 1442695040888963407ULL; long skip = 2 + (long)((state >> 33) % 999); bool dup = false; for (int j = 0; j < nIntervals; j++) if (intervals[j] == skip) dup = true; if (!dup) intervals[nIntervals++] = skip; }
        }
    }
    if (skipIn > 0) { intervals[0] = skipIn; nIntervals = 1; }
    if (!nIntervals) for (long skip = 2; skip <= 200; skip++) intervals[nIntervals++] = skip;
    char intervalDesc[2048] = ""; size_t idLen = 0;
    for (int i = 0; i < nIntervals && idLen < 1900; i++) idLen += (size_t)snprintf(intervalDesc + idLen, sizeof(intervalDesc) - idLen, "%s%ld", i ? ", " : "", intervals[i]);
    /* Busca cada palavra; guarda ate 100 resultados por palavra. */
    static ElsHit hits[MAX_WORDS][100];
    static long foundCounts[MAX_WORDS];
    for (int w = 0; w < nWords; w++) {
        long found = 0;
        for (size_t pos = 0; pos < gNLetters; pos++) {
            if (gLetters[pos] != queries[w][0]) continue;
            for (int ii = 0; ii < nIntervals; ii++) { long skip = intervals[ii]; for (int dir = 0; dir < 2; dir++) {
                long step = dir ? -skip : skip;
                long endPos = (long)pos + step * (long)(qlens[w] - 1);
                if (endPos < 0 || endPos >= (long)gNLetters) continue;
                size_t k = 1; while (k < qlens[w] && gLetters[(long)pos + step * (long)k] == queries[w][k]) k++;
                if (k != qlens[w]) continue;
                if (found < 100) { hits[w][found].pos = pos; hits[w][found].step = step; }
                found++;
            } }
        }
        foundCounts[w] = found;
    }
    if (chosenLength > 0) for (int w = 0; w < nWords; w++) if (qlens[w] < (size_t)chosenLength && foundCounts[w]) { long shown = foundCounts[w] < 100 ? foundCounts[w] : 100; for (long i = 0; i < shown; i++) { long pos = (long)hits[w][i].pos, step = hits[w][i].step, end = pos + step * (chosenLength - 1); if (end < 0 || end >= (long)gNLetters) continue; for (long k = 0; k < chosenLength; k++) queries[w][k] = gLetters[pos + step * k]; qlens[w] = (size_t)chosenLength; elsWordStrings(queries[w], qlens[w], "", hebrewWords[w], 512, transWords[w], 512); hits[w][0] = hits[w][i]; break; } } size_t cap = 16384, len = 0; char *out = malloc(cap); out[0] = 0;
    out = appendf(out, &len, &cap, "Resultados ELS\nLetras da Tora (sem nikud, finais normalizadas): %zu\nComprimento por palavra: %s%ld letra(s) (1-100)\nSeed/formula: %s\nIntervalos (%d): %s\nSomente letras hebraicas, sem interlinear. Ate 100 palavras por termo.\n\n", gNLetters, chosenLength ? "" : "palavra inteira, ate ", chosenLength ? chosenLength : 100L, *seedText ? seedText : "(vazio)", nIntervals, intervalDesc);
    /* Frase construida: palavras encontradas, na ordem digitada. */
    out = appendf(out, &len, &cap, "Frase construida:\n");
    for (int w = 0; w < nWords; w++)
        out = appendf(out, &len, &cap, "%s%s%s", w ? " " : "", hebrewWords[w], foundCounts[w] ? "" : " [nao encontrada]");
    out = appendf(out, &len, &cap, "\n\nTransliteracao:%c", 10); for (int w = 0; w < nWords; w++) out = appendf(out, &len, &cap, "%s%s%s", w ? " " : "", transWords[w], foundCounts[w] ? "" : " [nao encontrada]"); out = appendf(out, &len, &cap, "%c%cOrigem de cada palavra da frase (primeira ocorrencia):%c", 10, 10, 10); //\n");
    for (int w = 0; w < nWords; w++) {
        if (foundCounts[w]) out = appendf(out, &len, &cap, "%s - %s %s, letra %zu, salto %+ld (%ld ocorrencia(s))\n", hebrewWords[w], BOOK_TITLES[gLetterBook[hits[w][0].pos]], gRefs[gLetterRef[hits[w][0].pos]], hits[w][0].pos, hits[w][0].step, foundCounts[w]);
        else out = appendf(out, &len, &cap, "%s - nao encontrada\n", hebrewWords[w]);
    }
    for (int w = 0; w < nWords; w++) {
        out = appendf(out, &len, &cap, "\n%s (%zu letras) - %ld ocorrencia(s)%s:\n", hebrewWords[w], qlens[w], foundCounts[w], foundCounts[w] > 100 ? ", mostrando as primeiras 100 palavras" : "");
        long shown = foundCounts[w] < 100 ? foundCounts[w] : 100;
        for (long i = 0; i < shown; i++)
            out = appendf(out, &len, &cap, "%ld. %s - %s %s, letra %zu, salto %+ld\n", i + 1, hebrewWords[w], BOOK_TITLES[gLetterBook[hits[w][i].pos]], gRefs[gLetterRef[hits[w][i].pos]], hits[w][i].pos, hits[w][i].step);
    }
    char *resultsCopy = out;
    
    long totalFound = 0; for (int w = 0; w < nWords; w++) totalFound += foundCounts[w];
    char st[160]; snprintf(st, sizeof(st), "ELS: %ld ocorrencia(s). Janela de resultados aberta.", totalFound); elsDeliver(resultsCopy, st); free(resultsCopy); free(job); return NULL;
}

/* ---------- Calculadora cientifica ---------- */
static const char *gExpr; static bool gCalcError; static double gCalcVar;
static double parseExpr(void);
static void skipSpaces(void) { while (*gExpr == ' ') gExpr++; }
static double parsePrimary(void) {
    skipSpaces();
    if (*gExpr == '(') { gExpr++; double v = parseExpr(); skipSpaces(); if (*gExpr == ')') gExpr++; else gCalcError = true; return v; }
    if (*gExpr == '-') { gExpr++; return -parsePrimary(); }
    if (*gExpr == '+') { gExpr++; return parsePrimary(); }
    if (isdigit((unsigned char)*gExpr) || *gExpr == '.') { char *end; double v = strtod(gExpr, &end); gExpr = end; return v; }
    char name[16]; int n = 0; while (isalpha((unsigned char)*gExpr) && n < 15) name[n++] = *gExpr++; name[n] = 0;
    if (!strcmp(name, "n") || !strcmp(name, "x")) return gCalcVar;
    if (!strcmp(name, "pi")) return 3.141592653589793;
    if (!strcmp(name, "e")) return 2.718281828459045;
    skipSpaces(); if (*gExpr != '(') { gCalcError = true; return 0; } gExpr++;
    double a = parseExpr(); skipSpaces(); if (*gExpr == ')') gExpr++; else gCalcError = true;
    if (!strcmp(name, "sin")) return sin(a); if (!strcmp(name, "cos")) return cos(a);
    if (!strcmp(name, "tan")) return tan(a); if (!strcmp(name, "asin")) return asin(a);
    if (!strcmp(name, "acos")) return acos(a); if (!strcmp(name, "atan")) return atan(a);
    if (!strcmp(name, "sqrt")) return sqrt(a); if (!strcmp(name, "log")) return log10(a);
    if (!strcmp(name, "ln")) return log(a); if (!strcmp(name, "exp")) return exp(a);
    if (!strcmp(name, "abs")) return fabs(a);
    gCalcError = true; return 0;
}
static double parsePower(void) { double v = parsePrimary(); skipSpaces(); if (*gExpr == '^') { gExpr++; v = pow(v, parsePower()); } if (*gExpr == '!') { gExpr++; v = tgamma(v + 1); } return v; }
static double parseTerm(void) { double v = parsePower(); for (;;) { skipSpaces(); if (*gExpr == '*') { gExpr++; v *= parsePower(); } else if (*gExpr == '/') { gExpr++; v /= parsePower(); } else if (*gExpr == '%') { gExpr++; v = fmod(v, parsePower()); } else return v; } }
static double parseExpr(void) { double v = parseTerm(); for (;;) { skipSpaces(); if (*gExpr == '+') { gExpr++; v += parseTerm(); } else if (*gExpr == '-') { gExpr++; v -= parseTerm(); } else return v; } }
static double evalFormula(const char *expr, double n, bool *ok) { gExpr = expr; gCalcError = false; gCalcVar = n; double v = parseExpr(); skipSpaces(); if (*gExpr) gCalcError = true; *ok = !gCalcError; return v; }
static void onCalc(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    const char *expr = utf8(gCalc); gExpr = expr; gCalcError = false;
    double v = parseExpr(); skipSpaces(); if (*gExpr) gCalcError = true;
    char out[1024];
    if (gCalcError) snprintf(out, sizeof(out), "Calculadora cientifica\n\n%s\n\nErro de sintaxe. Ex.: sqrt(2)^2 + sin(pi/2) + log(100)\nFuncoes: sin cos tan asin acos atan sqrt log ln exp abs, constantes pi e, operadores + - * / %% ^ ! ( )", expr);
    else snprintf(out, sizeof(out), "Calculadora cientifica\n\n%s = %.12g\n\n(radianos; log = base 10, ln = natural)", expr, v);
    showText(out, false); setStatus(gCalcError ? "Calculadora: erro." : "Calculadora: ok.");
}

/* ---------- LaTeX -> Unicode ---------- */
static const char *latexCommand(const char *name) {
    static const char *map[][2] = {{"alpha","\u03b1"},{"beta","\u03b2"},{"gamma","\u03b3"},{"delta","\u03b4"},{"epsilon","\u03b5"},{"theta","\u03b8"},{"lambda","\u03bb"},{"mu","\u03bc"},{"pi","\u03c0"},{"sigma","\u03c3"},{"phi","\u03c6"},{"omega","\u03c9"},{"infty","\u221e"},{"times","\u00d7"},{"cdot","\u00b7"},{"leq","\u2264"},{"geq","\u2265"},{"neq","\u2260"},{"approx","\u2248"},{"sum","\u2211"},{"prod","\u220f"},{"int","\u222b"},{"pm","\u00b1"},{"rightarrow","\u2192"},{"aleph","\u2135"},{NULL,NULL}};
    for (int i = 0; map[i][0]; i++) if (!strcmp(name, map[i][0])) return map[i][1];
    return NULL;
}
static void appendUtf8(char *out, size_t *len, uint32_t cp) {
    if (cp < 0x80) out[(*len)++] = (char)cp;
    else if (cp < 0x800) { out[(*len)++] = (char)(0xC0 | cp >> 6); out[(*len)++] = (char)(0x80 | (cp & 0x3F)); }
    else { out[(*len)++] = (char)(0xE0 | cp >> 12); out[(*len)++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[(*len)++] = (char)(0x80 | (cp & 0x3F)); }
    out[*len] = 0;
}
static uint32_t scriptChar(char c, bool sup) {
    const char *digitsSup = "0123456789"; (void)digitsSup;
    if (c >= '0' && c <= '9') return sup ? (c == '1' ? 0x00B9 : c == '2' ? 0x00B2 : c == '3' ? 0x00B3 : 0x2070 + (c - '0')) : 0x2080 + (c - '0');
    if (c == '+') return sup ? 0x207A : 0x208A; if (c == '-') return sup ? 0x207B : 0x208B;
    if (c == 'n') return sup ? 0x207F : 0x2099; if (c == 'i') return sup ? 0x2071 : 0x1D62;
    return (uint32_t)c;
}
static void latexConvert(const char *in, char *out, size_t outCap) {
    size_t len = 0; out[0] = 0;
    for (const char *p = in; *p && len + 8 < outCap;) {
        if (*p == '\\') {
            p++; char name[24]; int n = 0; while (isalpha((unsigned char)*p) && n < 23) name[n++] = *p++; name[n] = 0;
            if (!strcmp(name, "frac") || !strcmp(name, "sqrt")) {
                char a[256] = "", b[256] = "";
                for (int part = 0; part < (!strcmp(name, "frac") ? 2 : 1); part++) {
                    char raw[256] = ""; size_t rl = 0;
                    if (*p == '{') { p++; int depth = 1; while (*p && depth) { if (*p == '{') depth++; else if (*p == '}' && --depth == 0) { p++; break; } if (rl < 250) raw[rl++] = *p; p++; } }
                    else if (*p) raw[rl++] = *p++;
                    raw[rl] = 0; latexConvert(raw, part ? b : a, 256);
                }
                len += (size_t)snprintf(out + len, outCap - len, !strcmp(name, "frac") ? "(%s)/(%s)" : "\u221a(%s)", a, b);
            } else {
                const char *uni = latexCommand(name);
                if (uni) len += (size_t)snprintf(out + len, outCap - len, "%s", uni);
                else if (n) len += (size_t)snprintf(out + len, outCap - len, "%s", name);
                else if (*p) out[len++] = *p++, out[len] = 0;
            }
        } else if (*p == '^' || *p == '_') {
            bool sup = *p++ == '^';
            if (*p == '{') { p++; while (*p && *p != '}') appendUtf8(out, &len, scriptChar(*p++, sup)); if (*p) p++; }
            else if (*p) appendUtf8(out, &len, scriptChar(*p++, sup));
        } else if (*p == '{' || *p == '}' || *p == '$') p++;
        else out[len++] = *p++, out[len] = 0;
    }
}
static void onLatex(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    const char *in = utf8(gLatex); char converted[4096], out[8192];
    latexConvert(in, converted, sizeof(converted));
    snprintf(out, sizeof(out), "LaTeX\n\n%s\n\n%s\n\nEx.: \\frac{-b \\pm \\sqrt{b^2-4ac}}{2a}, \\alpha + \\beta = \\pi, x_i^2, \\sum_{i=1}^{n} i", in, converted);
    showText(out, false); setStatus("LaTeX convertido.");
}

static id makeController(void) {
    Class c = objc_allocateClassPair(cls("NSObject"), "TorahController", 0);
    class_addMethod(c, sel("showBook:"), (IMP)onBook, "v@:@");
    class_addMethod(c, sel("streamStep:"), (IMP)onStream, "v@:@"); class_addMethod(c, sel("showFull:"), (IMP)onFull, "v@:@");
    class_addMethod(c, sel("textViewDidChangeSelection:"), (IMP)onSelectionChanged, "v@:@");
    class_addMethod(c, sel("bigger:"), (IMP)onBigger, "v@:@");
    class_addMethod(c, sel("smaller:"), (IMP)onSmaller, "v@:@");
    class_addMethod(c, sel("search:"), (IMP)onSearch, "v@:@");
    class_addMethod(c, sel("elsDone:"), (IMP)onElsDone, "v@:@"); class_addMethod(c, sel("els:"), (IMP)onEls, "v@:@");
    class_addMethod(c, sel("calc:"), (IMP)onCalc, "v@:@");
    class_addMethod(c, sel("latex:"), (IMP)onLatex, "v@:@");
    objc_registerClassPair(c);
    return allocInit("TorahController");
}
static id label(id parent, const char *text, Rect f, double size, bool bold) {
    id l = viewWithFrame("NSTextField", f);
    vmsg1(l, "setStringValue:", str(text)); vmsgb(l, "setBezeled:", false); vmsgb(l, "setDrawsBackground:", false); vmsgb(l, "setEditable:", false); vmsgb(l, "setSelectable:", false);
    vmsg1(l, "setFont:", ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"), sel(bold ? "boldSystemFontOfSize:" : "systemFontOfSize:"), size));
    vmsg1(parent, "addSubview:", l); return l;
}
static id button(id parent, const char *title, Rect f, id target, const char *action) {
    id b = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"), sel("buttonWithTitle:target:action:"), str(title), target, sel(action));
    ((void (*)(id, SEL, Rect))objc_msgSend)(b, sel("setFrame:"), f); vmsg1(parent, "addSubview:", b); return b;
}
static id field(id parent, const char *placeholder, Rect f, id target, const char *action) {
    id t = viewWithFrame("NSTextField", f);
    vmsg1(t, "setPlaceholderString:", str(placeholder));
    if (target) { vmsg1(t, "setTarget:", target); ((void (*)(id, SEL, SEL))objc_msgSend)(t, sel("setAction:"), sel(action)); }
    vmsg1(parent, "addSubview:", t); return t;
}
int main(void) {
    id pool = allocInit("NSAutoreleasePool"); (void)pool;
    id app = msg((id)cls("NSApplication"), "sharedApplication");
    ((void (*)(id, SEL, long))objc_msgSend)(app, sel("setActivationPolicy:"), 0L); id iconPath = ((id (*)(id, SEL, id, id))objc_msgSend)(msg((id)cls("NSBundle"), "mainBundle"), sel("pathForResource:ofType:"), str("AppIcon"), str("icns")); if (iconPath) { id icon = ((id (*)(id, SEL, id))objc_msgSend)(msg((id)cls("NSImage"), "alloc"), sel("initWithContentsOfFile:"), iconPath); if (icon) vmsg1(app, "setApplicationIconImage:", icon); }
    id controller = makeController(); gController = controller;
    id window = ((id (*)(id, SEL, Rect, long, long, bool))objc_msgSend)(msg((id)cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), rect(100, 60, 1040, 720), 1L | 2L | 4L | 8L, 2L, false);
    vmsg1(window, "setTitle:", str("תורה"));
    Size minSize = {760, 560}; ((void (*)(id, SEL, Size))objc_msgSend)(window, sel("setMinSize:"), minSize);
    id content = msg(window, "contentView");
    /* Esquerda: recursos */
    id sidebar = viewWithFrame("NSView", rect(0, 0, 280, 720));
    vmsgl(sidebar, "setAutoresizingMask:", 16L); vmsg1(content, "addSubview:", sidebar);
    label(sidebar, "תורה", rect(20, 676, 240, 32), 26, true);
    label(sidebar, "", rect(20, 652, 240, 20), 13, false);
    id search = viewWithFrame("NSSearchField", rect(20, 618, 240, 28));
    vmsg1(search, "setPlaceholderString:", str("Buscar no texto...")); vmsg1(search, "setTarget:", controller);
    ((void (*)(id, SEL, SEL))objc_msgSend)(search, sel("setAction:"), sel("search:")); vmsg1(sidebar, "addSubview:", search);
    label(sidebar, "Livros", rect(20, 592, 240, 20), 14, true);
    button(sidebar, "הכל", rect(20, 556, 240, 30), controller, "showFull:");
    for (int i = 0; i < NBOOKS; i++) button(sidebar, BOOK_TITLES[i], rect(20, 524 - i * 32, 240, 27), controller, "showBook:");
    label(sidebar, "Busca ELS (saltos)", rect(20, 368, 240, 20), 14, true);
    gElsTerm = field(sidebar, "Palavra/frase em hebraico", rect(20, 336, 164, 26), controller, "els:");
    gElsLength = field(sidebar, "Letras 1-100", rect(192, 336, 68, 26), controller, "els:");
    gElsSkip = field(sidebar, "Salto", rect(20, 304, 80, 26), NULL, NULL);
    gSeed = field(sidebar, "Seed: 7*n+1", rect(108, 304, 92, 26), NULL, NULL);
    button(sidebar, "ELS", rect(204, 304, 56, 26), controller, "els:");
    label(sidebar, "Calculadora cientifica", rect(20, 274, 240, 20), 14, true);
    gCalc = field(sidebar, "Ex.: sqrt(2)^2+sin(pi/2)", rect(20, 242, 172, 26), controller, "calc:");
    button(sidebar, "=", rect(200, 242, 60, 26), controller, "calc:");
    label(sidebar, "LaTeX", rect(20, 212, 240, 20), 14, true);
    gLatex = field(sidebar, "Ex.: \\frac{a}{b} + \\alpha^2", rect(20, 180, 172, 26), controller, "latex:");
    button(sidebar, "Render", rect(200, 180, 60, 26), controller, "latex:");
    label(sidebar, "Fonte do texto", rect(20, 150, 240, 20), 14, true);
    button(sidebar, "A-", rect(20, 114, 116, 30), controller, "smaller:");
    button(sidebar, "A+", rect(144, 114, 116, 30), controller, "bigger:");
    label(sidebar, "Texto com rolagem a direita.", rect(20, 86, 240, 20), 12, false);
    gStatus = label(sidebar, "Pronto.", rect(20, 14, 240, 64), 13, false); vmsgb(gStatus, "setUsesSingleLineMode:", false);
    /* Direita: ebook com rolagem */
    id scroll = viewWithFrame("NSScrollView", rect(280, 0, 760, 720));
    vmsgl(scroll, "setAutoresizingMask:", 2L | 16L);
    vmsgb(scroll, "setHasVerticalScroller:", true); vmsgb(scroll, "setHasHorizontalScroller:", false); vmsgb(scroll, "setAutohidesScrollers:", false);
    gTextView = viewWithFrame("NSTextView", rect(0, 0, 760, 720));
    vmsgb(gTextView, "setEditable:", false); vmsgb(gTextView, "setSelectable:", true); vmsgb(gTextView, "setRichText:", false);
    vmsgl(gTextView, "setAutoresizingMask:", 2L);
    Size inset = {28, 28}; ((void (*)(id, SEL, Size))objc_msgSend)(gTextView, sel("setTextContainerInset:"), inset);
    vmsgb(msg(gTextView, "textContainer"), "setWidthTracksTextView:", true);
    vmsg1(gTextView, "setDelegate:", controller); vmsgb(msg(gTextView, "layoutManager"), "setAllowsNonContiguousLayout:", true); vmsg1(scroll, "setDocumentView:", gTextView); vmsg1(content, "addSubview:", scroll);
    vmsg1(window, "makeKeyAndOrderFront:", NULL); showTorahFull();
    vmsg1(window, "makeKeyAndOrderFront:", NULL);
    ((void (*)(id, SEL, bool))objc_msgSend)(app, sel("activateIgnoringOtherApps:"), true);
    msg(app, "run");
    return 0;
}
