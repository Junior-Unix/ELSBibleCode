#define _DARWIN_C_SOURCE 1 /* macOS: _SC_NPROCESSORS_ONLN */
/* ELS Bible Code - macOS, em C puro.
   Uma janela, um campo: calculadora cientifica cujo resultado e o salto.
   A Tora nao e renderizada; e consultada letra a letra (streaming sobre o
   texto embutido) e so a sequencia do salto aparece. Fonte: Sefaria, CC-BY-SA. */
#include <objc/objc.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>
#include "torah_embedded.h"
#include "dictionary.h"
#include "constants_digits.h"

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

static id gField, gTextView, gStatus, gExample, gSeed;
static void setStatus(const char *s) { if (gStatus) vmsg1(gStatus, "setStringValue:", str(s)); }

/* ---------- Tora embutida: so letras, consultadas sem renderizar ---------- */
static const char *BOOK_TEXTS[] = {TORAH_GENESIS, TORAH_EXODUS, TORAH_LEVITICUS, TORAH_NUMBERS, TORAH_DEUTERONOMY};
#define NBOOKS 5
static uint32_t decodeUtf8(const char **p) {
    const unsigned char *s = (const unsigned char *)*p; uint32_t cp; int n;
    if (*s < 0x80) { cp = *s; n = 1; }
    else if ((*s & 0xE0) == 0xC0) { cp = *s & 0x1F; n = 2; }
    else if ((*s & 0xF0) == 0xE0) { cp = *s & 0x0F; n = 3; }
    else { cp = *s & 0x07; n = 4; }
    for (int i = 1; i < n; i++) cp = (cp << 6) | (s[i] & 0x3F);
    *p += n; return cp;
}
static bool isHebrewLetter(uint32_t cp) { return cp >= 0x05D0 && cp <= 0x05EA; }
static uint32_t *gLetters; static size_t gNLetters;
static void buildLetters(void) {
    if (gLetters) return;
    size_t cap = 400000;
    gLetters = malloc(cap * sizeof(uint32_t));
    for (int b = 0; b < NBOOKS; b++) {
        const char *p = BOOK_TEXTS[b];
        while (*p) {
            uint32_t cp = decodeUtf8(&p);
            if (!isHebrewLetter(cp)) continue;
            if (gNLetters == cap) { cap *= 2; gLetters = realloc(gLetters, cap * sizeof(uint32_t)); }
            gLetters[gNLetters++] = cp;
        }
    }
}

/* ---------- Calculadora cientifica: o resultado e o salto ---------- */
static const char *gExpr; static bool gCalcError; static double gVar;
static double parseExpr(void);
static void skipSpaces(void) { while (*gExpr == ' ') gExpr++; }
static double parsePrimary(void) {
    skipSpaces();
    if (*gExpr == '(') { gExpr++; double v = parseExpr(); skipSpaces(); if (*gExpr == ')') gExpr++; else gCalcError = true; return v; }
    if (*gExpr == '-') { gExpr++; return -parsePrimary(); }
    if (*gExpr == '+') { gExpr++; return parsePrimary(); }
    if (isdigit((unsigned char)*gExpr) || *gExpr == '.') { char *end; double v = strtod(gExpr, &end); gExpr = end; return v; }
    char name[16]; int n = 0; while (isalpha((unsigned char)*gExpr) && n < 15) name[n++] = *gExpr++; name[n] = 0;
    if (!strcmp(name, "x") || !strcmp(name, "i") || !strcmp(name, "n")) return gVar;
    if (!strcmp(name, "pi")) return 3.141592653589793;
    if (!strcmp(name, "e")) return 2.718281828459045;
    skipSpaces(); if (*gExpr != '(') { gCalcError = true; return 0; } gExpr++;
    if (!strcmp(name, "integral") || !strcmp(name, "sum") || !strcmp(name, "prod")) {
        double a = parseExpr(); skipSpaces(); if (*gExpr == ',') gExpr++; else gCalcError = true;
        double b = parseExpr(); skipSpaces(); if (*gExpr == ',') gExpr++; else gCalcError = true;
        const char *body = gExpr; double saved = gVar, result = 0;
        if (!strcmp(name, "integral")) {
            int steps = 2000; double h = (b - a) / steps, sum = 0;
            for (int k = 0; k <= steps; k++) { gExpr = body; gVar = a + h * k; double v = parseExpr();
                sum += v * (k == 0 || k == steps ? 1 : (k % 2 ? 4 : 2)); }
            result = sum * h / 3;
        } else {
            result = !strcmp(name, "prod") ? 1 : 0;
            for (long k = lround(a); k <= lround(b); k++) { gExpr = body; gVar = (double)k; double v = parseExpr();
                if (!strcmp(name, "prod")) result *= v; else result += v; }
        }
        gVar = saved; skipSpaces(); if (*gExpr == ')') gExpr++; else gCalcError = true;
        return result;
    }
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


/* ---------- LaTeX -> expressao da calculadora ----------
   \frac{a}{b} \sqrt{x} \sqrt[n]{x} \pi \cdot \times \div \left( \right)
   \sin \cos ... \int_{a}^{b} f(x) dx  \sum_{i=a}^{b} f(i)  \prod_{i=a}^{b} f(i) */
static void latexConvert(const char *in, char *out, size_t cap);
static const char *readGroup(const char *p, char *buf, size_t cap) {
    size_t len = 0; buf[0] = 0;
    while (*p == ' ') p++;
    if (*p == '{') { p++; int depth = 1;
        while (*p && depth) { if (*p == '{') depth++; else if (*p == '}' && --depth == 0) { p++; break; }
            if (len + 1 < cap) buf[len++] = *p; p++; }
    } else if (*p) buf[len++] = *p++;
    buf[len] = 0; return p;
}
static void latexConvert(const char *in, char *out, size_t cap) {
    size_t len = 0; out[0] = 0;
    for (const char *p = in; *p && len + 32 < cap;) {
        if (*p == '\\') {
            p++; char name[24]; int n = 0;
            while (isalpha((unsigned char)*p) && n < 23) name[n++] = *p++; name[n] = 0;
            if (!strcmp(name, "frac") || !strcmp(name, "dfrac") || !strcmp(name, "tfrac")) {
                char a[512], b[512], ca[512], cb[512];
                p = readGroup(p, a, sizeof(a)); p = readGroup(p, b, sizeof(b));
                latexConvert(a, ca, sizeof(ca)); latexConvert(b, cb, sizeof(cb));
                len += (size_t)snprintf(out + len, cap - len, "((%s)/(%s))", ca, cb);
            } else if (!strcmp(name, "sqrt")) {
                char a[512], ca[512];
                if (*p == '[') { char idx[128], ci[128]; size_t il = 0; p++;
                    while (*p && *p != ']') { if (il + 1 < sizeof(idx)) idx[il++] = *p; p++; } idx[il] = 0; if (*p) p++;
                    p = readGroup(p, a, sizeof(a)); latexConvert(a, ca, sizeof(ca)); latexConvert(idx, ci, sizeof(ci));
                    len += (size_t)snprintf(out + len, cap - len, "((%s)^(1/(%s)))", ca, ci);
                } else { p = readGroup(p, a, sizeof(a)); latexConvert(a, ca, sizeof(ca));
                    len += (size_t)snprintf(out + len, cap - len, "sqrt(%s)", ca); }
            } else if (!strcmp(name, "int") || !strcmp(name, "sum") || !strcmp(name, "prod")) {
                char lo[256] = "0", hi[256] = "1", clo[256], chi[256];
                for (int part = 0; part < 2; part++) {
                    while (*p == ' ') p++;
                    if (*p == '_' || *p == '^') { char which = *p++; char g[256];
                        p = readGroup(p, g, sizeof(g));
                        char *eq = strchr(g, '='); if (eq && which == '_') memmove(g, eq + 1, strlen(eq));
                        strcpy(which == '_' ? lo : hi, g);
                    }
                }
                char body[1024], cbody[1024]; size_t bl = 0;
                while (*p && bl + 1 < sizeof(body)) body[bl++] = *p++; body[bl] = 0;
                char rest[512] = "", crest[512] = "";
                char *dx = strstr(body, "dx");
                if (dx && !strcmp(name, "int")) { strcpy(rest, dx + 2); *dx = 0; latexConvert(rest, crest, sizeof(crest)); }
                latexConvert(body, cbody, sizeof(cbody));
                latexConvert(lo, clo, sizeof(clo)); latexConvert(hi, chi, sizeof(chi));
                len += (size_t)snprintf(out + len, cap - len, "%s(%s,%s,%s)%s",
                    !strcmp(name, "int") ? "integral" : name, clo, chi, cbody, crest);
            } else if (!strcmp(name, "pi")) len += (size_t)snprintf(out + len, cap - len, "pi");
            else if (!strcmp(name, "cdot") || !strcmp(name, "times")) out[len++] = '*', out[len] = 0;
            else if (!strcmp(name, "div")) out[len++] = '/', out[len] = 0;
            else if (!strcmp(name, "left") || !strcmp(name, "right")) { /* delimitador vem a seguir */ }
            else if (!strcmp(name, "sin") || !strcmp(name, "cos") || !strcmp(name, "tan") ||
                     !strcmp(name, "asin") || !strcmp(name, "acos") || !strcmp(name, "atan") ||
                     !strcmp(name, "log") || !strcmp(name, "ln") || !strcmp(name, "exp") || !strcmp(name, "abs"))
                len += (size_t)snprintf(out + len, cap - len, "%s", name);
            else if (n) len += (size_t)snprintf(out + len, cap - len, "%s", name);
            else if (*p) out[len++] = *p++, out[len] = 0;
        } else if (*p == '{') out[len++] = '(', out[len] = 0, p++;
        else if (*p == '}') out[len++] = ')', out[len] = 0, p++;
        else if (*p == '$') p++;
        else out[len++] = *p++, out[len] = 0;
    }
}


/* ---------- Dicionario: segmenta a sequencia em palavras conhecidas ----------
   Programacao dinamica maximizando letras cobertas; consulta ao dicionario
   ordenado por busca binaria (aqui ela e a ferramenta certa). */
static uint32_t normalizeFinal(uint32_t cp) {
    switch (cp) { case 0x05DA: return 0x05DB; case 0x05DD: return 0x05DE;
        case 0x05DF: return 0x05E0; case 0x05E3: return 0x05E4; case 0x05E5: return 0x05E6;
        default: return cp; }
}
static int dictLookup(const uint32_t *seq, size_t start, size_t len) {
    char key[32]; size_t kl = 0;
    for (size_t i = 0; i < len; i++) { uint32_t cp = normalizeFinal(seq[start + i]);
        key[kl++] = (char)(0xC0 | (cp >> 6)); key[kl++] = (char)(0x80 | (cp & 0x3F)); }
    key[kl] = 0;
    int lo = 0, hi = NDICT - 1;
    while (lo <= hi) { int mid = (lo + hi) / 2; int cmp = strcmp(key, DICT_WORD[mid]);
        if (!cmp) return mid; if (cmp < 0) hi = mid - 1; else lo = mid + 1; }
    return -1;
}
static char *appendText(char *buf, size_t *len, size_t *cap, const char *text) {
    size_t add = strlen(text);
    if (*len + add + 1 > *cap) { while (*len + add + 1 > *cap) *cap *= 2; buf = realloc(buf, *cap); }
    memcpy(buf + *len, text, add + 1); *len += add; return buf;
}
static char *segmentWords(const uint32_t *seq, size_t n, size_t *coveredOut) {
    int *score = malloc((n + 1) * sizeof(int));
    short *choiceLen = malloc((n + 1) * sizeof(short));
    int *choiceEntry = malloc((n + 1) * sizeof(int));
    score[n] = 0; choiceLen[n] = 0; choiceEntry[n] = -1;
    for (size_t i = n; i-- > 0;) {
        score[i] = score[i + 1]; choiceLen[i] = 1; choiceEntry[i] = -1;
        for (size_t len = 2; len <= 12 && i + len <= n; len++) {
            int entry = dictLookup(seq, i, len);
            if (entry < 0) continue;
            int cand = (int)len * 10 - 1 + score[i + len];
            if (cand > score[i]) { score[i] = cand; choiceLen[i] = (short)len; choiceEntry[i] = entry; }
        }
    }
    size_t cap = 16384, len = 0, covered = 0, words = 0;
    char *out = malloc(cap); out[0] = 0;
    out = appendText(out, &len, &cap, "\n\nPalavras capturadas:\n\n");
    for (size_t i = 0; i < n;) {
        if (choiceEntry[i] < 0) { i++; continue; }
        size_t wl = (size_t)choiceLen[i]; covered += wl; words++;
        char word[64]; size_t kl = 0;
        for (size_t k = 0; k < wl; k++) { uint32_t cp = seq[i + k];
            word[kl++] = (char)(0xC0 | (cp >> 6)); word[kl++] = (char)(0x80 | (cp & 0x3F)); }
        word[kl] = 0;
        if (words <= 200) { char line[512];
            if (DICT_PT[choiceEntry[i]][0])
                snprintf(line, sizeof(line), "%s = %s, %s\n\n", word, DICT_MEAN[choiceEntry[i]], DICT_PT[choiceEntry[i]]);
            else
                snprintf(line, sizeof(line), "%s = %s\n\n", word, DICT_MEAN[choiceEntry[i]]);
            out = appendText(out, &len, &cap, line); }
        i += wl;
    }
    if (words >= 200) out = appendText(out, &len, &cap, "... (primeiras 200 palavras)\n");
    free(score); free(choiceLen); free(choiceEntry);
    *coveredOut = covered;
    return out;
}

/* Frase final bicolor: palavra traduzida em preto, trecho sem traducao
   com fundo amarelo. */
extern const void *NSFontAttributeName;
extern const void *NSForegroundColorAttributeName;
extern const void *NSBackgroundColorAttributeName;
static void appendAttr(id attr, const char *text, bool yellow) {
    id dict = allocInit("NSMutableDictionary");
    id font = ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"), sel("systemFontOfSize:"), 22.0);
    ((void (*)(id, SEL, id, id))objc_msgSend)(dict, sel("setObject:forKey:"), font, (id)NSFontAttributeName);
    id black = msg((id)cls("NSColor"), "blackColor");
    ((void (*)(id, SEL, id, id))objc_msgSend)(dict, sel("setObject:forKey:"), black, (id)NSForegroundColorAttributeName);
    if (yellow) {
        id y = msg((id)cls("NSColor"), "yellowColor");
        ((void (*)(id, SEL, id, id))objc_msgSend)(dict, sel("setObject:forKey:"), y, (id)NSBackgroundColorAttributeName);
    }
    id piece = ((id (*)(id, SEL, id, id))objc_msgSend)(msg((id)cls("NSAttributedString"), "alloc"),
                 sel("initWithString:attributes:"), str(text), dict);
    vmsg1(attr, "appendAttributedString:", piece);
}
static id phraseAttributed(const uint32_t *seq, size_t n) {
    int *score = malloc((n + 1) * sizeof(int));
    short *choiceLen = malloc((n + 1) * sizeof(short));
    int *choiceEntry = malloc((n + 1) * sizeof(int));
    score[n] = 0; choiceLen[n] = 0; choiceEntry[n] = -1;
    for (size_t i = n; i-- > 0;) {
        score[i] = score[i + 1]; choiceLen[i] = 1; choiceEntry[i] = -1;
        for (size_t len = 2; len <= 12 && i + len <= n; len++) {
            int entry = dictLookup(seq, i, len);
            if (entry < 0) continue;
            int cand = (int)len * 10 - 1 + score[i + len];
            if (cand > score[i]) { score[i] = cand; choiceLen[i] = (short)len; choiceEntry[i] = entry; }
        }
    }
    id attr = allocInit("NSMutableAttributedString");
    appendAttr(attr, "\n\nFrase formada (preto = traduzida, amarelo = sem traducao):\n\n", false);
    for (size_t i = 0; i < n;) {
        size_t wl = choiceEntry[i] >= 0 ? (size_t)choiceLen[i] : 1;
        char word[64]; size_t kl = 0;
        for (size_t k = 0; k < wl; k++) { uint32_t cp = seq[i + k];
            word[kl++] = (char)(0xC0 | (cp >> 6)); word[kl++] = (char)(0x80 | (cp & 0x3F)); }
        word[kl] = 0;
        appendAttr(attr, word, choiceEntry[i] < 0);
        appendAttr(attr, " ", false);
        i += wl;
    }
    free(score); free(choiceLen); free(choiceEntry);
    return attr;
}

/* ---------- Busca da sequencia pelo salto ---------- */
#define MAX_SHOWN 10000
static void onSearch(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    const char *expr = utf8(gField);
    bool seedOn = gSeed && ((long (*)(id, SEL))objc_msgSend)(gSeed, sel("state")) == 1;
    if (seedOn) {
        /* Seed apertado: cada digito escrito e o salto ate a proxima letra
           (0 vale 10). Ex.: 314159 anda 3, depois 1, depois 4... */
        buildLetters();
        size_t capSeq = 1024, shown = 0;
        uint32_t *seq = malloc(capSeq * sizeof(uint32_t));
        static const struct { const char *name; const char *digits; } seedConsts[] = {
            {"pi", DIGITS_PI}, {"e (Euler)", DIGITS_E}, {"phi", DIGITS_PHI},
            {"sqrt2", DIGITS_SQRT2}, {"ln2", DIGITS_LN2}, {"gamma", DIGITS_GAMMA},
            {"Catalan", DIGITS_CATALAN}, {"zeta3", DIGITS_ZETA3},
        };
        const char *seedText = expr;
        for (size_t k = 0; k < sizeof(seedConsts) / sizeof(seedConsts[0]); k++)
            if (!strcmp(expr, seedConsts[k].name)) seedText = seedConsts[k].digits;
        long long pos = 0;
        for (const char *c = seedText; *c && shown < 60000; c++) {
            if (*c < '0' || *c > '9') continue;
            pos += (*c == '0' ? 10 : *c - '0');
            if (pos >= (long long)gNLetters) break;
            if (shown == capSeq) { capSeq *= 2; seq = realloc(seq, capSeq * sizeof(uint32_t)); }
            seq[shown++] = gLetters[pos];
        }
        if (!shown) { free(seq); setStatus("Seed: escreva digitos no campo. Ex.: 314159265358979"); return; }
        char *out = malloc(shown * 2 + shown / 30 + 256); size_t len = 0;
        for (size_t i = 0; i < shown; i++) {
            if (i && i % 30 == 0) out[len++] = '\n';
            uint32_t cp = seq[i];
            out[len++] = (char)(0xC0 | (cp >> 6));
            out[len++] = (char)(0x80 | (cp & 0x3F));
        }
        out[len] = 0;
        size_t covered = 0;
        char *words = segmentWords(seq, shown, &covered);
        out = realloc(out, len + strlen(words) + 1); strcat(out, words); free(words);
        id attr = allocInit("NSMutableAttributedString");
        appendAttr(attr, out, false); free(out);
        vmsg1(attr, "appendAttributedString:", phraseAttributed(seq, shown));
        free(seq);
        vmsg1(msg(gTextView, "textStorage"), "setAttributedString:", attr);
        Range top = {0, 0};
        ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), top);
        char st[256];
        snprintf(st, sizeof(st), "Seed: %zu digitos, %zu letras; dicionario cobre %zu%%.",
                 shown, shown, shown ? covered * 100 / shown : 0);
        setStatus(st);
        return;
    }
    static char converted[4096];
    latexConvert(expr, converted, sizeof(converted));
    gExpr = converted; gCalcError = false; gVar = 0;
    double value = parseExpr(); skipSpaces(); if (*gExpr) gCalcError = true;
    if (gCalcError || !isfinite(value)) { setStatus("Erro de sintaxe. Ex.: 7*7+1, \\frac{100}{2}, \\sqrt{2500}, \\int_{0}^{10} x dx"); return; }
    long skip = lround(value);
    if (skip == 0) { setStatus("Salto nao pode ser 0."); return; }
    buildLetters();
    /* Posicoes em progressao aritmetica: 0, d, 2d, ... (d negativo: do fim).
       Consulta direta por posicao, sem varrer nem renderizar a Tora. */
    long step = skip > 0 ? skip : -skip;
    size_t total = (gNLetters + (size_t)step - 1) / (size_t)step;
    size_t shown = total < MAX_SHOWN ? total : MAX_SHOWN;
    uint32_t *seq = malloc((shown ? shown : 1) * sizeof(uint32_t));
    char *out = malloc(shown * 2 + shown / 30 + 256); size_t len = 0;
    for (size_t i = 0; i < shown; i++) {
        /* 30 letras por linha, como a capacidade da linha no rolo da Tora. */
        if (i && i % 30 == 0) out[len++] = '\n';
        size_t pos = skip > 0 ? i * (size_t)step : gNLetters - 1 - i * (size_t)step;
        uint32_t cp = gLetters[pos]; seq[i] = cp;
        out[len++] = (char)(0xC0 | (cp >> 6));
        out[len++] = (char)(0x80 | (cp & 0x3F));
    }
    out[len] = 0;
    size_t covered = 0;
    char *words = segmentWords(seq, shown, &covered);
    size_t cap = len + strlen(words) + 1;
    out = realloc(out, cap); strcat(out, words); free(words);
    id attr = allocInit("NSMutableAttributedString");
    appendAttr(attr, out, false); free(out);
    vmsg1(attr, "appendAttributedString:", phraseAttributed(seq, shown));
    free(seq);
    vmsg1(msg(gTextView, "textStorage"), "setAttributedString:", attr);
    Range top = {0, 0};
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), top);
    char st[256];
    if (shown < total)
        snprintf(st, sizeof(st), "%s = %ld (salto %+ld): %zu letras, mostrando %zu; dicionario cobre %zu%%.", expr, skip, skip, total, shown, shown ? covered * 100 / shown : 0);
    else
        snprintf(st, sizeof(st), "%s = %ld (salto %+ld): %zu letras; dicionario cobre %zu%%.", expr, skip, skip, total, shown ? covered * 100 / shown : 0);
    setStatus(st);
}


/* ---------- Varredura paralela de saltos (multithread) ----------
   Cada thread pega o proximo salto da fila atomica e faz o pipeline
   inteiro: extrai a sequencia, segmenta no dicionario, mede a cobertura. */
#define SCAN_MIN 2
#define SCAN_MAX 3000
static atomic_int gNextSkip;
static double gCoverage[SCAN_MAX + 1];
static size_t gSeqLen[SCAN_MAX + 1];
static size_t coverageOf(const uint32_t *seq, size_t n) {
    int *score = malloc((n + 1) * sizeof(int)); score[n] = 0;
    for (size_t i = n; i-- > 0;) {
        score[i] = score[i + 1];
        for (size_t len = 2; len <= 12 && i + len <= n; len++)
            if (dictLookup(seq, i, len) >= 0 && (int)len + score[i + len] > score[i])
                score[i] = (int)len + score[i + len];
    }
    size_t covered = (size_t)score[0]; free(score); return covered;
}
static void *scanWorker(void *arg) {
    (void)arg;
    for (;;) {
        int skip = atomic_fetch_add(&gNextSkip, 1);
        if (skip > SCAN_MAX) return NULL;
        size_t total = (gNLetters + (size_t)skip - 1) / (size_t)skip;
        uint32_t *seq = malloc(total * sizeof(uint32_t));
        for (size_t i = 0; i < total; i++) seq[i] = gLetters[i * (size_t)skip];
        gSeqLen[skip] = total;
        gCoverage[skip] = total ? (double)coverageOf(seq, total) * 100.0 / (double)total : 0;
        free(seq);
    }
}
static int cmpSkip(const void *a, const void *b) {
    double d = gCoverage[*(const int *)b] - gCoverage[*(const int *)a];
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}
static void onScan(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    buildLetters();
    long cores = sysconf(_SC_NPROCESSORS_ONLN);
    int threads = cores > 1 ? (int)cores : 4;
    if (threads > 32) threads = 32;
    atomic_store(&gNextSkip, SCAN_MIN);
    struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
    pthread_t *pool = malloc((size_t)threads * sizeof(pthread_t));
    for (int i = 0; i < threads; i++) pthread_create(&pool[i], NULL, scanWorker, NULL);
    for (int i = 0; i < threads; i++) pthread_join(pool[i], NULL);
    free(pool);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double secs = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    int order[SCAN_MAX + 1], count = 0;
    for (int skip = SCAN_MIN; skip <= SCAN_MAX; skip++) order[count++] = skip;
    qsort(order, (size_t)count, sizeof(int), cmpSkip);
    char *out = malloc(8192); size_t len = 0;
    len += (size_t)snprintf(out + len, 8192 - len,
        "Saltos %d a %d varridos em paralelo (%d threads, %.2f s).\n"
        "Maior cobertura do dicionario (digite o salto e Buscar para ver as palavras):\n\n",
        SCAN_MIN, SCAN_MAX, threads, secs);
    for (int i = 0; i < 30 && i < count; i++) {
        int skip = order[i];
        len += (size_t)snprintf(out + len, 8192 - len, "salto %d: %zu letras, cobertura %.1f%%\n",
                                skip, gSeqLen[skip], gCoverage[skip]);
    }
    vmsg1(gTextView, "setString:", str(out)); free(out);
    char st[256];
    snprintf(st, sizeof(st), "Varredura pronta: %d saltos, %d threads, %.2f s.", count, threads, secs);
    setStatus(st);
}

static void onSeed(id self, SEL cmd, id sender) {
    (void)self; (void)cmd;
    bool on = ((long (*)(id, SEL))objc_msgSend)(sender, sel("state")) == 1;
    if (gExample) vmsg1(gExample, "setStringValue:", str(on
        ? "Seed ligado: cada digito e um salto. Ex.: 314159265358979323846"
        : "Seed desligado: o campo e calculadora, o resultado inteiro e o salto."));
}

/* Teclado cientifico: cada tecla insere seu texto no campo. */
static void onKey(id self, SEL cmd, id sender) {
    (void)self; (void)cmd;
    id t = msg(sender, "title");
    const char *key = ((const char *(*)(id, SEL))objc_msgSend)(t, sel("UTF8String"));
    const char *cur = utf8(gField);
    /* Constantes infinitas: com Seed ligado inserem os digitos (cada um
       vira um salto); desligado, inserem a expressao para a calculadora. */
    static const char *constants[][3] = {
        {"pi", "314159265358979323846264338327950288419716939937510", "\\pi"},
        {"e (Euler)", "271828182845904523536028747135266249775724709369995", "e"},
        {"phi", "161803398874989484820458683436563811772030917980576", "(1+sqrt(5))/2"},
        {"sqrt2", "141421356237309504880168872420969807856967187537694", "sqrt(2)"},
        {"ln2", "069314718055994530941723212145817656807550013436025", "ln(2)"},
        {"gamma", "057721566490153286060651209008240243104215933593992", "0.5772156649015329"},
        {"Catalan", "091596559417722194015054603510149038438150329076248", "0.915965594177219"},
        {"zeta3", "120205690315959428528510916149449018961518644936497", "1.202056903159594"},
    };
    bool seedOn = gSeed && ((long (*)(id, SEL))objc_msgSend)(gSeed, sel("state")) == 1;
    for (size_t k = 0; k < sizeof(constants) / sizeof(constants[0]); k++) {
        if (!strcmp(key, constants[k][0])) {
            char buf2[4096];
            snprintf(buf2, sizeof(buf2), "%s", seedOn ? constants[k][0] : constants[k][2]);
            vmsg1(gField, "setStringValue:", str(buf2));
            if (gExample) vmsg1(gExample, "setStringValue:", str(seedOn
                ? "Seed: constante infinita, digitos ate o fim da Tora."
                : "Constante inserida na calculadora; com Seed ligado, entram os digitos."));
            return;
        }
    }
    char buf[4096];
    if (!strcmp(key, "C")) buf[0] = 0;
    else if (!strcmp(key, "<-")) { snprintf(buf, sizeof(buf), "%s", cur); size_t l = strlen(buf); if (l) buf[l - 1] = 0; }
    else snprintf(buf, sizeof(buf), "%s%s", cur, key);
    vmsg1(gField, "setStringValue:", str(buf));

    static const char *examples[][2] = {
        {"\\frac{}{}", "Exemplo: \\frac{100}{2}  (100 dividido por 2)"},
        {"\\sqrt{}", "Exemplo: \\sqrt{2500}  (raiz quadrada de 2500)"},
        {"\\int_{}^{}", "Exemplo: \\int_{0}^{10} x dx  (integral de x, de 0 a 10)"},
        {"\\sum_{i=}^{}", "Exemplo: \\sum_{i=1}^{10} i  (soma de 1 ate 10)"},
        {"\\prod_{i=}^{}", "Exemplo: \\prod_{i=1}^{5} i  (produto de 1 ate 5)"},
        {"sin(", "Exemplo: sin(\\pi/2)  (seno, angulo em radianos)"},
        {"cos(", "Exemplo: cos(0)  (cosseno, angulo em radianos)"},
        {"tan(", "Exemplo: tan(\\pi/4)  (tangente, angulo em radianos)"},
        {"asin(", "Exemplo: asin(1)  (arco seno)"},
        {"acos(", "Exemplo: acos(0)  (arco cosseno)"},
        {"atan(", "Exemplo: atan(1)  (arco tangente)"},
        {"sqrt(", "Exemplo: sqrt(2500)  (raiz quadrada)"},
        {"log(", "Exemplo: log(1000)  (logaritmo base 10)"},
        {"ln(", "Exemplo: ln(e)  (logaritmo natural)"},
        {"^", "Exemplo: 2^6  (2 elevado a 6)"},
        {"!", "Exemplo: 5!  (fatorial de 5)"},
        {"\\pi", "Exemplo: \\pi  (3,14159...)"},
        {"e", "Exemplo: e  (2,71828...)"},
        {"x", "x e a variavel da integral: \\int_{0}^{10} x dx"},
        {"i", "i e a variavel do somatorio/produtorio: \\sum_{i=1}^{10} i"},
        {"dx", "dx fecha a integral: \\int_{0}^{10} x dx"},
    };
    if (gExample) {
        const char *found = "";
        for (size_t k = 0; k < sizeof(examples) / sizeof(examples[0]); k++)
            if (!strcmp(key, examples[k][0])) { found = examples[k][1]; break; }
        vmsg1(gExample, "setStringValue:", str(found));
    }
}

static id makeController(void) {
    Class c = objc_allocateClassPair(cls("NSObject"), "TorahController", 0);
    class_addMethod(c, sel("search:"), (IMP)onSearch, "v@:@");
    class_addMethod(c, sel("key:"), (IMP)onKey, "v@:@");
    class_addMethod(c, sel("scan:"), (IMP)onScan, "v@:@");
    class_addMethod(c, sel("seed:"), (IMP)onSeed, "v@:@");
    objc_registerClassPair(c);
    return allocInit("TorahController");
}
static id label(id parent, const char *text, Rect f, double size, bool bold) {
    id l = viewWithFrame("NSTextField", f);
    vmsg1(l, "setStringValue:", str(text)); vmsgb(l, "setBezeled:", false); vmsgb(l, "setDrawsBackground:", false); vmsgb(l, "setEditable:", false); vmsgb(l, "setSelectable:", false);
    vmsg1(l, "setFont:", ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"), sel(bold ? "boldSystemFontOfSize:" : "systemFontOfSize:"), size));
    vmsg1(parent, "addSubview:", l); return l;
}
int main(void) {
    id pool = allocInit("NSAutoreleasePool"); (void)pool;
    id app = msg((id)cls("NSApplication"), "sharedApplication");
    ((void (*)(id, SEL, long))objc_msgSend)(app, sel("setActivationPolicy:"), 0L);
    id iconPath = ((id (*)(id, SEL, id, id))objc_msgSend)(msg((id)cls("NSBundle"), "mainBundle"), sel("pathForResource:ofType:"), str("AppIcon"), str("icns"));
    if (iconPath) { id icon = ((id (*)(id, SEL, id))objc_msgSend)(msg((id)cls("NSImage"), "alloc"), sel("initWithContentsOfFile:"), iconPath); if (icon) vmsg1(app, "setApplicationIconImage:", icon); }
    id controller = makeController();
    id window = ((id (*)(id, SEL, Rect, long, long, bool))objc_msgSend)(msg((id)cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), rect(100, 40, 860, 780), 1L | 2L | 4L | 8L, 2L, false);
    vmsg1(window, "setTitle:", str("ELS Bible Code — תורה"));
    Size minSize = {560, 420}; ((void (*)(id, SEL, Size))objc_msgSend)(window, sel("setMinSize:"), minSize);
    id content = msg(window, "contentView");
    label(content, "Salto (calculadora cientifica, aceita LaTeX)", rect(24, 728, 600, 24), 15, true);
    gField = viewWithFrame("NSTextField", rect(24, 692, 520, 30));
    vmsg1(gField, "setPlaceholderString:", str("Ex.: 50, 7*7+1, \\frac{100}{2}, \\int_{0}^{10} x dx"));
    vmsg1(gField, "setTarget:", controller);
    ((void (*)(id, SEL, SEL))objc_msgSend)(gField, sel("setAction:"), sel("search:"));
    vmsg1(content, "addSubview:", gField);
    gSeed = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"), sel("buttonWithTitle:target:action:"), str("Seed"), controller, sel("seed:"));
    ((void (*)(id, SEL, long))objc_msgSend)(gSeed, sel("setButtonType:"), 1L); /* push on/off: fica apertado */
    ((void (*)(id, SEL, Rect))objc_msgSend)(gSeed, sel("setFrame:"), rect(552, 692, 80, 30));
    vmsg1(content, "addSubview:", gSeed);
    id button = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"), sel("buttonWithTitle:target:action:"), str("Buscar"), controller, sel("search:"));
    ((void (*)(id, SEL, Rect))objc_msgSend)(button, sel("setFrame:"), rect(640, 692, 82, 30));
    vmsg1(content, "addSubview:", button);
    id scanButton = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"), sel("buttonWithTitle:target:action:"), str("Varrer"), controller, sel("scan:"));
    ((void (*)(id, SEL, Rect))objc_msgSend)(scanButton, sel("setFrame:"), rect(730, 692, 82, 30));
    vmsg1(content, "addSubview:", scanButton);
    gExample = label(content, "", rect(24, 664, 812, 22), 13, false);

    static const char *keys[][8] = {
        {"7","8","9","/","sin(","cos(","tan(","<-"},
        {"4","5","6","*","asin(","acos(","atan(","C"},
        {"1","2","3","-","sqrt(","log(","ln(","^"},
        {"0",".","\\pi","e","+","(",")","!"},
        {"\\frac{}{}","\\sqrt{}","\\int_{}^{}","\\sum_{i=}^{}","\\prod_{i=}^{}","x","i","dx"},
        {"pi","e (Euler)","phi","sqrt2","ln2","gamma","Catalan","zeta3"},
    };
    for (int r = 0; r < 6; r++) for (int col = 0; col < 8; col++) {
        id kb = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"), sel("buttonWithTitle:target:action:"), str(keys[r][col]), controller, sel("key:"));
        ((void (*)(id, SEL, Rect))objc_msgSend)(kb, sel("setFrame:"), rect(24 + col * 103, 620 - r * 36, 97, 30));
        vmsg1(content, "addSubview:", kb);
    }
    gStatus = label(content, "Digite o salto ou um calculo e aperte Buscar (ou Enter).", rect(24, 392, 812, 24), 13, false);
    id scroll = viewWithFrame("NSScrollView", rect(24, 24, 812, 360));
    vmsgl(scroll, "setAutoresizingMask:", 2L | 16L);
    vmsgb(scroll, "setHasVerticalScroller:", true); vmsgb(scroll, "setHasHorizontalScroller:", false);
    gTextView = viewWithFrame("NSTextView", rect(0, 0, 812, 420));
    vmsgb(gTextView, "setEditable:", false); vmsgb(gTextView, "setSelectable:", true); vmsgb(gTextView, "setRichText:", false);
    vmsgl(gTextView, "setAutoresizingMask:", 2L);
    Size inset = {20, 20}; ((void (*)(id, SEL, Size))objc_msgSend)(gTextView, sel("setTextContainerInset:"), inset);
    vmsgb(msg(gTextView, "textContainer"), "setWidthTracksTextView:", true);
    vmsgl(gTextView, "setAlignment:", 3L); /* justificado */
    vmsgl(gTextView, "setBaseWritingDirection:", -1L); /* RTL */
    vmsg1(gTextView, "setFont:", ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"), sel("systemFontOfSize:"), 22.0));
    vmsg1(scroll, "setDocumentView:", gTextView);
    vmsg1(content, "addSubview:", scroll);
    vmsg1(window, "makeKeyAndOrderFront:", NULL);
    ((void (*)(id, SEL, bool))objc_msgSend)(app, sel("activateIgnoringOtherApps:"), true);
    msg(app, "run");
    return 0;
}
