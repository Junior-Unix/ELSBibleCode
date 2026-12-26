/* Codigo da Biblia - ebook da Tora para macOS, em C puro.
   Janela: recursos a esquerda, texto com rolagem a direita.
   Usa apenas o runtime Objective-C e o framework Cocoa. */
#include <objc/objc.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>

typedef struct { double x, y; } Point;
typedef struct { double w, h; } Size;
typedef struct { Point origin; Size size; } Rect;
typedef struct { unsigned long location, length; } Range;

static Class cls(const char *n) { return objc_getClass(n); }
static SEL sel(const char *n) { return sel_registerName(n); }
static id str(const char *s) {
    return ((id (*)(id, SEL, const char *))objc_msgSend)(
        (id)cls("NSString"), sel("stringWithUTF8String:"), s);
}
static id msg(id o, const char *s) {
    return ((id (*)(id, SEL))objc_msgSend)(o, sel(s));
}
static id msg1(id o, const char *s, id a) {
    return ((id (*)(id, SEL, id))objc_msgSend)(o, sel(s), a);
}
static void vmsg1(id o, const char *s, id a) {
    ((void (*)(id, SEL, id))objc_msgSend)(o, sel(s), a);
}
static void vmsgb(id o, const char *s, bool a) {
    ((void (*)(id, SEL, bool))objc_msgSend)(o, sel(s), a);
}
static void vmsgd(id o, const char *s, double a) {
    ((void (*)(id, SEL, double))objc_msgSend)(o, sel(s), a);
}
static void vmsgl(id o, const char *s, long a) {
    ((void (*)(id, SEL, long))objc_msgSend)(o, sel(s), a);
}
static id allocInit(const char *n) { return msg(msg((id)cls(n), "alloc"), "init"); }
static id viewWithFrame(const char *n, Rect f) {
    return ((id (*)(id, SEL, Rect))objc_msgSend)(
        msg((id)cls(n), "alloc"), sel("initWithFrame:"), f);
}
static Rect rect(double x, double y, double w, double h) {
    Rect r = {{x, y}, {w, h}}; return r;
}

static const char *BOOKS[][2] = {
    {"Bereshit (Genesis)",
     "BERESHIT - GENESIS\n\n"
     "No principio, Deus criou os ceus e a terra. A terra era sem forma e vazia, "
     "e havia trevas sobre a face do abismo; e o Espirito de Deus pairava sobre as aguas.\n\n"
     "E disse Deus: Haja luz. E houve luz. E viu Deus que a luz era boa, e separou "
     "a luz das trevas. Chamou a luz Dia, e as trevas Noite. E foi a tarde e a manha, o primeiro dia.\n\n"
     "Este primeiro livro da Tora narra a criacao, Adao e Eva, Noe e o diluvio, a torre de Babel "
     "e a historia dos patriarcas Abraao, Isaque e Jaco, ate a descida da familia de Jose ao Egito.\n\n"
     "Continue rolando no painel da direita ou escolha outro livro nos recursos a esquerda."},
    {"Shemot (Exodo)",
     "SHEMOT - EXODO\n\n"
     "Estes sao os nomes dos filhos de Israel que entraram no Egito com Jaco. "
     "O povo cresceu e foi escravizado, ate que Deus chamou Moises junto a sarca ardente.\n\n"
     "O livro narra as pragas do Egito, a saida em liberdade, a travessia do mar, "
     "a entrega da Tora no monte Sinai e a construcao do tabernaculo no deserto."},
    {"Vayikra (Levitico)",
     "VAYIKRA - LEVITICO\n\n"
     "E chamou o Senhor a Moises e falou com ele da tenda da congregacao.\n\n"
     "Este livro trata dos sacrificios, da santidade, das festas e das leis de pureza, "
     "ensinando Israel a viver como um povo santo diante de Deus."},
    {"Bemidbar (Numeros)",
     "BEMIDBAR - NUMEROS\n\n"
     "No deserto do Sinai, Deus mandou contar os filhos de Israel, tribo por tribo.\n\n"
     "O livro acompanha a jornada pelo deserto: os espias, as rebelioes, a serpente de bronze "
     "e a preparacao da nova geracao para entrar na terra prometida."},
    {"Devarim (Deuteronomio)",
     "DEVARIM - DEUTERONOMIO\n\n"
     "Estas sao as palavras que Moises falou a todo o Israel, alem do Jordao, no deserto.\n\n"
     "Moises recapitula a Tora, exorta o povo a amar e obedecer a Deus - \"Ouve, Israel: "
     "o Senhor nosso Deus e o unico Senhor\" - e abencoa as tribos antes de sua morte."},
};
#define NBOOKS (sizeof(BOOKS) / sizeof(BOOKS[0]))

static id gTextView = NULL;
static double gFontSize = 18.0;

static void applyFont(void) {
    id font = ((id (*)(id, SEL, double))objc_msgSend)(
        (id)cls("NSFont"), sel("systemFontOfSize:"), gFontSize);
    vmsg1(gTextView, "setFont:", font);
}
static void showBookIndex(unsigned long i) {
    if (i >= NBOOKS) return;
    vmsg1(gTextView, "setString:", str(BOOKS[i][1]));
    applyFont();
    Range top = {0, 0};
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), top);
}
static void onBook(id self, SEL cmd, id sender) {
    (void)self; (void)cmd;
    id title = msg(sender, "title");
    const char *t = ((const char *(*)(id, SEL))objc_msgSend)(title, sel("UTF8String"));
    for (unsigned long i = 0; i < NBOOKS; i++)
        if (t && strcmp(t, BOOKS[i][0]) == 0) { showBookIndex(i); return; }
}
static void onBigger(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    if (gFontSize < 40.0) gFontSize += 2.0;
    applyFont();
}
static void onSmaller(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    if (gFontSize > 10.0) gFontSize -= 2.0;
    applyFont();
}
static void onSearch(id self, SEL cmd, id sender) {
    (void)self; (void)cmd;
    id query = msg(sender, "stringValue");
    id text = msg(gTextView, "string");
    if (!query || !text) return;
    Range r = ((Range (*)(id, SEL, id, unsigned long))objc_msgSend)(
        text, sel("rangeOfString:options:"), query, 1UL /* NSCaseInsensitiveSearch */);
    if (r.location == (unsigned long)-1) return;
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("setSelectedRange:"), r);
    ((void (*)(id, SEL, Range))objc_msgSend)(gTextView, sel("scrollRangeToVisible:"), r);
}
static id makeController(void) {
    Class c = objc_allocateClassPair(cls("NSObject"), "TorahController", 0);
    class_addMethod(c, sel("showBook:"), (IMP)onBook, "v@:@");
    class_addMethod(c, sel("bigger:"), (IMP)onBigger, "v@:@");
    class_addMethod(c, sel("smaller:"), (IMP)onSmaller, "v@:@");
    class_addMethod(c, sel("search:"), (IMP)onSearch, "v@:@");
    objc_registerClassPair(c);
    return allocInit("TorahController");
}
static id label(id parent, const char *text, Rect f, double size, bool bold) {
    id l = viewWithFrame("NSTextField", f);
    vmsg1(l, "setStringValue:", str(text));
    vmsgb(l, "setBezeled:", false);
    vmsgb(l, "setDrawsBackground:", false);
    vmsgb(l, "setEditable:", false);
    vmsgb(l, "setSelectable:", false);
    id font = ((id (*)(id, SEL, double))objc_msgSend)((id)cls("NSFont"),
        sel(bold ? "boldSystemFontOfSize:" : "systemFontOfSize:"), size);
    vmsg1(l, "setFont:", font);
    vmsg1(parent, "addSubview:", l);
    return l;
}
static id button(id parent, const char *title, Rect f, id target, const char *action) {
    id b = ((id (*)(id, SEL, id, id, SEL))objc_msgSend)((id)cls("NSButton"),
        sel("buttonWithTitle:target:action:"), str(title), target, sel(action));
    ((void (*)(id, SEL, Rect))objc_msgSend)(b, sel("setFrame:"), f);
    vmsg1(parent, "addSubview:", b);
    return b;
}

int main(void) {
    id pool = allocInit("NSAutoreleasePool");
    id app = msg((id)cls("NSApplication"), "sharedApplication");
    ((void (*)(id, SEL, long))objc_msgSend)(app, sel("setActivationPolicy:"), 0L);
    id controller = makeController();

    /* Janela principal do ebook */
    long style = 1 | 2 | 4 | 8; /* titled, closable, miniaturizable, resizable */
    id window = ((id (*)(id, SEL, Rect, long, long, bool))objc_msgSend)(
        msg((id)cls("NSWindow"), "alloc"),
        sel("initWithContentRect:styleMask:backing:defer:"),
        rect(100, 100, 1000, 700), style, 2L /* buffered */, false);
    vmsg1(window, "setTitle:", str("Codigo da Biblia - Tora"));
    Size minSize = {720, 480};
    ((void (*)(id, SEL, Size))objc_msgSend)(window, sel("setMinSize:"), minSize);
    id content = msg(window, "contentView");

    /* Esquerda: recursos (livros, busca, fonte) */
    id sidebar = viewWithFrame("NSView", rect(0, 0, 260, 700));
    vmsgl(sidebar, "setAutoresizingMask:", 16L /* height sizable */);
    vmsg1(content, "addSubview:", sidebar);
    label(sidebar, "Tora", rect(20, 648, 220, 32), 26, true);
    label(sidebar, "Ebook - cinco livros", rect(20, 622, 220, 20), 13, false);
    id search = viewWithFrame("NSSearchField", rect(20, 582, 220, 28));
    vmsg1(search, "setPlaceholderString:", str("Buscar no texto..."));
    vmsg1(search, "setTarget:", controller);
    ((void (*)(id, SEL, SEL))objc_msgSend)(search, sel("setAction:"), sel("search:"));
    vmsg1(sidebar, "addSubview:", search);
    label(sidebar, "Livros", rect(20, 546, 220, 20), 14, true);
    for (unsigned long i = 0; i < NBOOKS; i++)
        button(sidebar, BOOKS[i][0], rect(20, 506 - (double)i * 42, 220, 34),
               controller, "showBook:");
    label(sidebar, "Recursos", rect(20, 272, 220, 20), 14, true);
    button(sidebar, "A-", rect(20, 232, 104, 32), controller, "smaller:");
    button(sidebar, "A+", rect(136, 232, 104, 32), controller, "bigger:");
    label(sidebar, "Texto com rolagem a direita.", rect(20, 196, 220, 20), 12, false);
    label(sidebar, "Selecione o texto para copiar.", rect(20, 174, 220, 20), 12, false);

    /* Direita: ebook com rolagem vertical */
    id scroll = viewWithFrame("NSScrollView", rect(260, 0, 740, 700));
    vmsgl(scroll, "setAutoresizingMask:", 2L | 16L /* width + height sizable */);
    vmsgb(scroll, "setHasVerticalScroller:", true);
    vmsgb(scroll, "setHasHorizontalScroller:", false);
    vmsgb(scroll, "setAutohidesScrollers:", false);
    gTextView = viewWithFrame("NSTextView", rect(0, 0, 740, 700));
    vmsgb(gTextView, "setEditable:", false);
    vmsgb(gTextView, "setSelectable:", true);
    vmsgb(gTextView, "setRichText:", false);
    vmsgl(gTextView, "setAutoresizingMask:", 2L /* width sizable */);
    Size inset = {28, 28};
    ((void (*)(id, SEL, Size))objc_msgSend)(gTextView, sel("setTextContainerInset:"), inset);
    id container = msg(gTextView, "textContainer");
    vmsgb(container, "setWidthTracksTextView:", true);
    vmsg1(scroll, "setDocumentView:", gTextView);
    vmsg1(content, "addSubview:", scroll);
    showBookIndex(0);

    vmsg1(window, "makeKeyAndOrderFront:", NULL);
    ((void (*)(id, SEL, bool))objc_msgSend)(app, sel("activateIgnoringOtherApps:"), true);
    msg(app, "run");
    (void)pool;
    return 0;
}
