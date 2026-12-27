/* Codigo da Biblia - macOS, em C puro.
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

static id gField, gTextView, gStatus;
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
static const char *gExpr; static bool gCalcError;
static double parseExpr(void);
static void skipSpaces(void) { while (*gExpr == ' ') gExpr++; }
static double parsePrimary(void) {
    skipSpaces();
    if (*gExpr == '(') { gExpr++; double v = parseExpr(); skipSpaces(); if (*gExpr == ')') gExpr++; else gCalcError = true; return v; }
    if (*gExpr == '-') { gExpr++; return -parsePrimary(); }
    if (*gExpr == '+') { gExpr++; return parsePrimary(); }
    if (isdigit((unsigned char)*gExpr) || *gExpr == '.') { char *end; double v = strtod(gExpr, &end); gExpr = end; return v; }
    char name[16]; int n = 0; while (isalpha((unsigned char)*gExpr) && n < 15) name[n++] = *gExpr++; name[n] = 0;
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

/* ---------- Busca da sequencia pelo salto ---------- */
#define MAX_SHOWN 10000
static void onSearch(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    const char *expr = utf8(gField);
    gExpr = expr; gCalcError = false;
    double value = parseExpr(); skipSpaces(); if (*gExpr) gCalcError = true;
    if (gCalcError || !isfinite(value)) { setStatus("Erro de sintaxe. Ex.: 7*7+1, sqrt(2500), 2^6-14"); return; }
    long skip = lround(value);
    if (skip == 0) { setStatus("Salto nao pode ser 0."); return; }
    buildLetters();
    /* Posicoes em progressao aritmetica: 0, d, 2d, ... (d negativo: do fim).
       Consulta direta por posicao, sem varrer nem renderizar a Tora. */
    long step = skip > 0 ? skip : -skip;
    size_t total = (gNLetters + (size_t)step - 1) / (size_t)step;
    size_t shown = total < MAX_SHOWN ? total : MAX_SHOWN;
    char *out = malloc(shown * 2 + 256); size_t len = 0;
    for (size_t i = 0; i < shown; i++) {
        size_t pos = skip > 0 ? i * (size_t)step : gNLetters - 1 - i * (size_t)step;
        uint32_t cp = gLetters[pos];
        out[len++] = (char)(0xC0 | (cp >> 6));
        out[len++] = (char)(0x80 | (cp & 0x3F));
    }
    out[len] = 0;
    vmsg1(gTextView, "setString:", str(out));
    free(out);
    Range top = {0, 0};
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), top);
    char st[256];
    if (shown < total)
        snprintf(st, sizeof(st), "%s = %ld (salto %+ld): %zu letras, mostrando as primeiras %zu.", expr, skip, skip, total, shown);
    else
        snprintf(st, sizeof(st), "%s = %ld (salto %+ld): %zu letras.", expr, skip, skip, total);
    setStatus(st);
}

static id makeController(void) {
    Class c = objc_allocateClassPair(cls("NSObject"), "TorahController", 0);
    class_addMethod(c, sel("search:"), (IMP)onSearch, "v@:@");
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
    id window = ((id (*)(id, SEL, Rect, long, long, bool))objc_msgSend)(msg((id)cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), rect(100, 60, 860, 640), 1L | 2L | 4L | 8L, 2L, false);
    vmsg1(window, "setTitle:", str("תורה"));
    Size minSize = {560, 420}; ((void (*)(id, SEL, Size))objc_msgSend)(window, sel("setMinSize:"), minSize);
    id content = msg(window, "contentView");
    label(content, "Salto (calculadora cientifica)", rect(24, 588, 500, 24), 15, true);
    gField = viewWithFrame("NSTextField", rect(24, 552, 640, 30));
    vmsg1(gField, "setPlaceholderString:", str("Ex.: 50, 7*7+1, sqrt(2500), 2^6-14"));
    vmsg1(gField, "setTarget:", controller);
    ((void (*)(id, SEL, SEL))objc_msgSend)(gField, sel("setAction:"), sel("search:"));
    vmsg1(content, "addSubview:", gField);
    id button = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"), sel("buttonWithTitle:target:action:"), str("Buscar"), controller, sel("search:"));
    ((void (*)(id, SEL, Rect))objc_msgSend)(button, sel("setFrame:"), rect(676, 552, 160, 30));
    vmsg1(content, "addSubview:", button);
    gStatus = label(content, "Digite o salto ou um calculo e aperte Buscar (ou Enter).", rect(24, 520, 812, 24), 13, false);
    id scroll = viewWithFrame("NSScrollView", rect(24, 24, 812, 488));
    vmsgl(scroll, "setAutoresizingMask:", 2L | 16L);
    vmsgb(scroll, "setHasVerticalScroller:", true); vmsgb(scroll, "setHasHorizontalScroller:", false);
    gTextView = viewWithFrame("NSTextView", rect(0, 0, 812, 488));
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
