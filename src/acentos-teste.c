/*
 * acentos-teste — teste automático do est_lookup (estacao.h, 22/12/2026; docs/08 "Acentos do teclado virtual em Latin-1").
 * Abre uma janela, digita pelo XTest (como o teclado virtual: keysym Latin-1/Unicode num keycode livre) e confere os
 * bytes que o est_lookup entrega (UTF-8) e os que o XLookupString entregaria (Latin-1, o defeito antigo).
 * Passos: E1 "ç ã é" em UTF-8; E2 maiúsculas "Ç Ã É"; E3 ASCII e Enter/BackSpace iguais; E4 € (keysym Unicode);
 *         E5 o XLookupString puro ainda daria Latin-1 (prova de que o teste mede o defeito).
 * Roda no tablet por SSH (DISPLAY=:0 acentos-teste) ou no PC (Xvfb). Relatório: /tmp/acentos-teste.txt.
 */
#include "teste-toque.h"
#include "estacao.h"

static Display *d2; static Window w2;
static char utf[256], lat[256]; static int nu, nl, enter, bs;
static void drena(int ms) {
    double fim = tt_agora() + ms / 1000.0;
    while (tt_agora() < fim) {
        while (XPending(d2)) {
            XEvent e; XNextEvent(d2, &e); if (e.type != KeyPress) continue;
            XKeyEvent k2 = e.xkey; char b[16], c[16]; KeySym ks;
            int n = est_lookup(&e.xkey, b, sizeof b - 1, &ks);
            int m = XLookupString(&k2, c, sizeof c - 1, NULL, NULL);
            if (ks == XK_Return) { enter++; continue; }
            if (ks == XK_BackSpace) { bs++; continue; }
            if (n > 0 && (unsigned char)b[0] >= 32 && nu + n < (int)sizeof utf - 1) { memcpy(utf + nu, b, n); nu += n; utf[nu] = 0; }
            if (m > 0 && (unsigned char)c[0] >= 32 && nl + m < (int)sizeof lat - 1) { memcpy(lat + nl, c, m); nl += m; lat[nl] = 0; }
        }
        tt_ms(20);
    }
}
static void hexa(const char *s, char *o, size_t n) { o[0] = 0; for (size_t k = 0; *s && k + 4 < n; s++) k += snprintf(o + k, n - k, "%02x ", (unsigned char)*s); }
static void zera(void) { nu = nl = enter = bs = 0; utf[0] = lat[0] = 0; }
static void digita(const char *s) {
    XSetInputFocus(tt_d, w2, RevertToParent, CurrentTime); XSync(tt_d, False); tt_ms(100);
    zera();
    /* um caractere por vez, lendo antes do próximo: o tt_digita remapeia um keycode livre para cada letra sem tecla,
       e o app traduz o keycode com o mapa da hora em que LÊ o evento (lendo tudo no fim, "çãé" virava "ééé") */
    while (*s) {
        int n = ((unsigned char)*s >= 0xF0) ? 4 : ((unsigned char)*s >= 0xE0) ? 3 : ((unsigned char)*s >= 0xC0) ? 2 : 1;
        char c[8]; memcpy(c, s, n); c[n] = 0; tt_digita(c); drena(250); s += n;
    }
    drena(300);
}
int main(void) {
    setenv("TOQUE", "xtest", 1); signal(SIGPIPE, SIG_IGN);
    if (!tt_inicia("acentos")) return 1;
    if (!(d2 = XOpenDisplay(NULL))) return 1;
    int scr = DefaultScreen(d2);
    w2 = XCreateSimpleWindow(d2, RootWindow(d2, scr), 0, 0, 300, 200, 0, 0, WhitePixel(d2, scr));
    XStoreName(d2, w2, "acentos-teste"); XClassHint ch = {"acentos-teste", "AcentosTeste"}; XSetClassHint(d2, w2, &ch);
    XSelectInput(d2, w2, KeyPressMask | ExposureMask); XMapRaised(d2, w2); XSync(d2, False); tt_ms(1200); drena(200);
    char hx[200];
    digita("çãé");
    hexa(utf, hx, sizeof hx);
    tt_passo("E1", "ç ã é chegam em UTF-8 (2 bytes cada)", !strcmp(utf, "çãé"), "est_lookup=«%s» [%s]", utf, hx);
    digita("ÇÃÉ");
    hexa(utf, hx, sizeof hx);
    tt_passo("E2", "Ç Ã É (maiúsculas) em UTF-8", !strcmp(utf, "ÇÃÉ"), "«%s» [%s]", utf, hx);
    zera(); XSetInputFocus(tt_d, w2, RevertToParent, CurrentTime); XSync(tt_d, False);
    { const char *p = "Pão 1\n"; while (*p) { int n = (unsigned char)*p >= 0xC0 ? 2 : 1; char c[4]; memcpy(c, p, n); c[n] = 0; tt_digita(c); drena(250); p += n; } }
    tt_tecla_ks(XK_BackSpace, 0); drena(800);
    tt_passo("E3", "texto misto, Enter e ⌫ continuam iguais", !strcmp(utf, "Pão 1") && enter == 1 && bs == 1, "«%s» enter=%d bs=%d", utf, enter, bs);
    digita("€");
    hexa(utf, hx, sizeof hx);
    tt_passo("E4", "€ (fora do Latin-1) em UTF-8 (3 bytes)", !strcmp(utf, "€"), "«%s» [%s]", utf, hx);
    digita("çã");
    hexa(lat, hx, sizeof hx);
    tt_passo("E5", "controle: o XLookupString puro daria Latin-1 (o defeito que o est_lookup corrige)", nl == 2 && (unsigned char)lat[0] == 0xe7, "[%s]", hx);
    XDestroyWindow(d2, w2); XCloseDisplay(d2);
    return tt_resumo();
}
