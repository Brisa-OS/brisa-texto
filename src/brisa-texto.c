/*
 * brisa-texto 2.4 (25/12/2026) — Copiar/Colar/Selecionar do Brisa OS: UM daemon para o sistema todo.
 * Substitui o area-transf (área de transferência) e o toque-longo (menu de toque longo).
 *
 * Área de transferência única
 *  - PRIMARY (o que se seleciona arrastando) e CLIPBOARD (Copiar) ficam iguais: selecionou → já dá para colar.
 *  - Guarda o texto: colar funciona depois que o app de onde se copiou fechou.
 *  - Os nossos apps copiam sem criar processo: gravam _ESTACAO_AREA_TRANSF na raiz e mandam a ClientMessage
 *    _BRISA_TEXTO_COPIA ao dono da seleção _BRISA_TEXTO (este daemon). Ver est_copia_dp no estacao.h.
 *  - Aviso "Copiado" (1,2 s) quando alguém copia (CLIPBOARD muda de dono) ou pelo Copiar da barra.
 * Seleção como no celular (2.1; chave clique_longo do estacao.conf; SIGHUP relê)
 *  - Segurar o dedo parado 0,7 s → anel ("pode soltar"). Soltar sem arrastar → a PALAVRA sob o dedo fica
 *    selecionada (toque duplo emulado). Arrastar sem soltar → o próprio app seleciona (o X continua com o toque),
 *    com uma LUPA 2× acima do dedo.
 *  - Ao soltar: duas ALÇAS (gotas) nas pontas da seleção e a BARRA acima dela. As pontas são achadas comparando a
 *    janela do app antes e depois (XGetImage só nesse momento): onde o realce apareceu.
 *  - Enquanto as alças estão na tela o toque fica com o brisa-texto (EVIOCGRAB; o X não o recebe):
 *      alça → arrasto: o app estende a seleção pelo XTest (Shift+botão 1 nos apps comuns; botão 3 = "estender"
 *             no xterm), com a lupa; ao soltar, as pontas são recalculadas;
 *      barra → a ação;  fora → some tudo e o toque é repassado ao X ao vivo (apertar, arrastar, soltar), então o
 *             toque fora funciona normalmente (botão, rolagem, outro texto). 60 s sem toque: some sozinho.
 *    O mapa toque→tela vem das matrizes do libinput (calibração + rotação) e é conferido com o ponteiro do X ao
 *    soltar; se não bater (> 40 px), fica sem alças (só a barra, como no 2.0).
 *  - Palavra na hora só nos apps de texto (TEXTO_APPS e terminais); nos outros, soltar sem arrastar abre só a barra
 *    com "Selecionar palavra" (o toque duplo podia apertar um botão duas vezes).
 *  - Barra: apps comuns: Selecionar tudo · Copiar · Recortar · Colar · Mais…; terminais: Copiar · Colar · Mais…
 *    nossos apps (lista NATIVOS): botão 3 com o dedo na tela → o app faz a seleção dele (estacao.h, mesmo visual).
 *  - Teclas: Copiar Ctrl+C, Recortar Ctrl+X, Selecionar tudo Ctrl+A, Colar Shift+Insert, Mais… = botão 3.
 * 2.2 (19/12): seleção POR TECLADO nos editores GTK (TECLAS_APPS: leafpad, mousepad, geany…). O 2.1 estendia com
 *  Shift+botão 1, e o GTK 2.24 (gtk_text_view_start_selection_drag), com o clique DENTRO da seleção, mexe a ponta
 *  "mexida por último", não a que o dedo segura: a seleção pulava. Agora:
 *   palavra: clique simples no ponto → Ctrl+→ Ctrl+← Ctrl+Shift+→ (se o realce não cobrir o dedo, tenta
 *            Ctrl+← Ctrl+Shift+→); se nada realçar (texto não editável), volta ao toque duplo do 2.1;
 *   alça:    ao pegar, a seleção é refeita com a âncora na outra ponta (← ou → sem Shift vão para a ponta no GTK;
 *            depois Shift+→/← × nº de letras, contado no PRIMARY) e o arrasto vira Shift+setas pela diferença
 *            (largura média da letra e altura da linha medidas na própria seleção), conferindo a ponta real pela
 *            tela a cada ~0,1 s; a alça fica na ponta real. Terminais seguem com o botão 3; NetSurf com o 2.1.
 *   O foco vai para a janela do app antes das teclas; erros do X não derrubam o daemon.
 *  Teste automatizado: brisa-texto-teste (toque virtual pelo uinput; ver brisa-texto-teste.c). Para ele o daemon
 *  aceita trocar o dispositivo de toque: propriedade _BRISA_TEXTO_TOQUE na raiz + ClientMessage _BRISA_TEXTO_REABRE;
 *  a barra publica os botões em _BRISA_TEXTO_BOTOES e as janelas têm nome ("brisa-texto barra/alça").
 * 2.3 (21/12, C13 do docs/28): HISTÓRICO do copiar — os últimos 10 textos copiados (Copiar de qualquer app, est_copia_dp,
 *  --copia, Copiar da barra no terminal), SÓ na memória deste processo (nunca no disco; ao apagar, os bytes são zerados).
 *  Quem lê é o painel "copiados": pede a seleção _BRISA_TEXTO com o alvo _BRISA_TEXTO_HIST (resposta: "G<geração>"
 *  e, para cada texto, \x1e<segundos desde a cópia>\x1f<texto>) e manda ClientMessages _BRISA_TEXTO_HIST_ESCOLHE
 *  (l[0] = índice, l[1] = geração: o texto volta a ser o atual), _BRISA_TEXTO_HIST_APAGA (idem: tira um) e
 *  _BRISA_TEXTO_HIST_LIMPA (tudo). Apagar o texto atual também esvazia a área de transferência.
 *  Texto secreto (cofre de senhas): _BRISA_TEXTO_COPIA com l[0] = 1 (est_copia_secreta_dp, "--copia --secreto")
 *  vira o texto atual mas NÃO entra no histórico. Secreto VAZIO (21/12, C16): esvazia a área de transferência (o Brisa Senhas
 *  limpa a senha copiada depois de 30 s).
 * 2.4 (25/12): (1) arrastar depois do toque longo seleciona também no GTK 2 (leafpad, mousepad…): o GDK 2 imita o
 *  PointerMotionHint no cliente e, no toque, o X manda o movimento com Button1 antes do aperto; do 2º toque da vida da
 *  janela em diante o GDK descartava todo o arrasto. Um Shift por ~6 quadros no começo do arrasto muda o estado do
 *  ponteiro e o GDK volta a entregar (TEXTO_APPS, fora terminais). (2) alça do xterm/NetSurf e lupa do arrasto só com
 *  a fila do toque vazia (antes o daemon ficava 1–2 s atrás do dedo). (3) avisos de dono do PRIMARY: só o último da
 *  fila faz a busca. (4) palavra por teclado com sonda (Shift+→): no fim da palavra vai direto ao Ctrl+← (era ~1,6 s).
 * Custo: dorme em poll() sem prazo; só acorda com toque na tela, evento do X, durante o aviso/espera do toque
 * longo ou com as alças na tela (prazo de 60 s). Nenhum processo filho, nenhum timer em repouso.
 *   brisa-texto            daemon (.xinitrc)
 *   brisa-texto --mostra   escreve o texto guardado no stdout
 *   brisa-texto --copia    copia o stdin (compatível com o antigo "area-transf --copia"); --copia --secreto: fora do histórico
 *   brisa-texto --historico  lista o histórico (teste: um texto por linha, quebras como \n)
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/shape.h>
#include <cairo/cairo-xlib.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <time.h>
#include "estacao.h"
#include "idioma.h"

#define ESPERA_MS 700
#define TOLERANCIA 40          /* movimento em unidades cruas do touch que cancela o toque longo (~meio dedo) */
#define AVISO_MS 1200
#define MAXTEXTO (256 * 1024)
#define SEL_MS 60000           /* alças sem toque: somem sozinhas */
#define LUPA_W 168
#define LUPA_H 72
static Display *d; static int scr; static Window w, raiz;
static Atom CLIPBOARD, UTF8, TARGETS, PROP, TEXTO_ATOM, GERENTE, COPIA_MSG, LE_ATOM, TOQUE_ATOM, REABRE_MSG, BOTOES_ATOM;
static Atom HIST_ATOM, HIST_ESCOLHE, HIST_APAGA, HIST_LIMPA, GER_ATOM;
static int erro_x(Display *dp, XErrorEvent *e) { (void)dp; fprintf(stderr, "brisa-texto: erro do X %d (pedido %d) ignorado\n", e->error_code, e->request_code); return 0; }
static unsigned char *texto; static unsigned long ntexto;
static volatile sig_atomic_t reler = 1;
static void hup(int s) { (void)s; reler = 1; }
static long agora_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000; }
static void tela(int *W, int *H) { Window r; int x, y; unsigned ww, hh, b, dd; XGetGeometry(d, raiz, &r, &x, &y, &ww, &hh, &b, &dd); *W = ww; *H = hh; }

/* ---------------- área de transferência ---------------- */
static void guarda(const unsigned char *t, unsigned long n) {
    free(texto); texto = malloc(n + 1); memcpy(texto, t, n); texto[n] = 0; ntexto = n;
    if (getenv("BRISA_TEXTO_DEBUG")) fprintf(stderr, "%ld guarda: %lu bytes (busca no dono da seleção)\n", agora_ms(), n);
    XChangeProperty(d, raiz, TEXTO_ATOM, UTF8, 8, PropModeReplace, texto, ntexto);
}
static int busca(Atom sel) {   /* pede o texto ao dono atual da seleção (até ~1 s) */
    XConvertSelection(d, sel, UTF8, PROP, w, CurrentTime); XFlush(d);
    XEvent e;
    for (int i = 0; i < 100; i++) {
        if (XCheckTypedWindowEvent(d, w, SelectionNotify, &e)) {
            if (e.xselection.property == None) return 0;
            Atom tipo; int fmt; unsigned long n, resto; unsigned char *dados = NULL;
            if (XGetWindowProperty(d, w, PROP, 0, MAXTEXTO / 4, True, AnyPropertyType, &tipo, &fmt, &n, &resto, &dados) != Success || !dados) return 0;
            int ok = fmt == 8 && n > 0; if (ok) guarda(dados, n);
            XFree(dados); return ok;
        }
        usleep(10000);
    }
    return 0;
}
/* ---------------- histórico (2.3, C13): últimos 10 textos copiados, só na memória ---------------- */
#define HIST_MAX 10
#define HIST_TAM (64 * 1024)   /* texto maior que isso continua colável, mas não entra no histórico */
static char *hist[HIST_MAX]; static unsigned long hist_n[HIST_MAX]; static long hist_t[HIST_MAX]; static int nhist; static long hist_ger;
static long agora_ms(void);
static void hist_tira(int i) {
    if (i < 0 || i >= nhist) return;
    if (getenv("BRISA_TEXTO_DEBUG")) fprintf(stderr, "%ld hist_tira(%d) «%.16s»\n", agora_ms(), i, hist[i]);
    memset(hist[i], 0, hist_n[i]); free(hist[i]);
    memmove(&hist[i], &hist[i + 1], (nhist - i - 1) * sizeof hist[0]); memmove(&hist_n[i], &hist_n[i + 1], (nhist - i - 1) * sizeof hist_n[0]);
    memmove(&hist_t[i], &hist_t[i + 1], (nhist - i - 1) * sizeof hist_t[0]);
    nhist--; hist[nhist] = NULL; hist_ger++;
}
static void hist_poe(const unsigned char *t, unsigned long n) {
    if (!t || !n || n > HIST_TAM) return;
    unsigned long k = 0; while (k < n && (t[k] == ' ' || t[k] == '\n' || t[k] == '\t' || t[k] == '\r')) k++;
    if (k == n) return;   /* só espaços */
    for (int i = 0; i < nhist; i++) if (hist_n[i] == n && !memcmp(hist[i], t, n)) { hist_tira(i); break; }   /* repetido: sobe */
    if (nhist == HIST_MAX) hist_tira(HIST_MAX - 1);
    char *c = malloc(n + 1); if (!c) return;
    memcpy(c, t, n); c[n] = 0;
    memmove(&hist[1], &hist[0], nhist * sizeof hist[0]); memmove(&hist_n[1], &hist_n[0], nhist * sizeof hist_n[0]); memmove(&hist_t[1], &hist_t[0], nhist * sizeof hist_t[0]);
    hist[0] = c; hist_n[0] = n; { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); hist_t[0] = ts.tv_sec; }
    nhist++; hist_ger++;
    if (getenv("BRISA_TEXTO_DEBUG")) fprintf(stderr, "%ld hist_poe: %lu bytes → %d itens, G%ld\n", agora_ms(), n, nhist, hist_ger);
}
/* esvazia a área de transferência (o texto apagado do histórico era o atual) */
static void esvazia_atual(void) {
    if (texto) { memset(texto, 0, ntexto); free(texto); texto = NULL; ntexto = 0; }
    XDeleteProperty(d, raiz, TEXTO_ATOM);
    if (XGetSelectionOwner(d, CLIPBOARD) == w) XSetSelectionOwner(d, CLIPBOARD, None, CurrentTime);
    if (XGetSelectionOwner(d, XA_PRIMARY) == w) XSetSelectionOwner(d, XA_PRIMARY, None, CurrentTime);
}
static void hist_responde(Window quem, Atom prop) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    unsigned long tot = 32; for (int i = 0; i < nhist; i++) tot += hist_n[i] + 24;
    char *b = malloc(tot); if (!b) return;
    unsigned long n = snprintf(b, tot, "G%ld", hist_ger);
    for (int i = 0; i < nhist; i++) { n += snprintf(b + n, tot - n, "\x1e%ld\x1f", (long)ts.tv_sec - hist_t[i]); memcpy(b + n, hist[i], hist_n[i]); n += hist_n[i]; }
    XChangeProperty(d, quem, prop, UTF8, 8, PropModeReplace, (unsigned char *)b, n);
    if (getenv("BRISA_TEXTO_DEBUG")) fprintf(stderr, "%ld histórico pedido por 0x%lx: G%ld, %d itens, 1º «%.24s»\n", agora_ms(), (unsigned long)quem, hist_ger, nhist, nhist ? hist[0] : "");
    memset(b, 0, n); free(b);
}
static void assume(void);
static void hist_mensagem(XClientMessageEvent *c) {
    int i = (int)c->data.l[0];
    if (c->message_type == HIST_LIMPA) {
        int era = texto && nhist && hist_n[0] == ntexto && !memcmp(hist[0], texto, ntexto);
        while (nhist) hist_tira(0);
        if (era) esvazia_atual();
        return;
    }
    if (c->data.l[1] != hist_ger || i < 0 || i >= nhist) return;   /* a lista mudou desde que o painel leu */
    if (c->message_type == HIST_ESCOLHE) {
        unsigned long n = hist_n[i]; unsigned char *t = malloc(n + 1); if (!t) return;
        memcpy(t, hist[i], n); t[n] = 0;
        if (texto) { memset(texto, 0, ntexto); free(texto); }
        texto = t; ntexto = n; XChangeProperty(d, raiz, TEXTO_ATOM, UTF8, 8, PropModeReplace, texto, ntexto);
        assume(); hist_poe(texto, ntexto);
    } else if (c->message_type == HIST_APAGA) {
        int era = texto && hist_n[i] == ntexto && !memcmp(hist[i], texto, ntexto);
        hist_tira(i);
        if (era) esvazia_atual();
    }
}
static void mostra_aviso(const char *t);
static void atende(XSelectionRequestEvent *r) {
    XSelectionEvent s = {0};
    s.type = SelectionNotify; s.requestor = r->requestor; s.selection = r->selection;
    s.target = r->target; s.time = r->time; s.property = None;
    Atom prop = r->property != None ? r->property : r->target;
    if (r->selection == GERENTE && r->target == HIST_ATOM) { hist_responde(r->requestor, prop); s.property = prop; }
    else if (r->target == TARGETS) {
        Atom alvos[3] = {TARGETS, UTF8, XA_STRING};
        XChangeProperty(d, r->requestor, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)alvos, 3); s.property = prop;
    } else if ((r->target == UTF8 || r->target == XA_STRING) && texto) {
        XChangeProperty(d, r->requestor, prop, r->target, 8, PropModeReplace, texto, ntexto); s.property = prop;
    }
    XSendEvent(d, r->requestor, False, 0, (XEvent *)&s);
}
static void assume(void) { XSetSelectionOwner(d, CLIPBOARD, w, CurrentTime); XSetSelectionOwner(d, XA_PRIMARY, w, CurrentTime); }


/* ---------------- janelinhas: anel, aviso, alças, lupa, barra ---------------- */
static Window nova_janela(int x, int y, int ww, int hh) {
    /* 2.2: sem save_under: ao mover/esconder, o X devolvia a "foto" de quando a janela abriu (texto antigo por cima
       do novo, que a comparação de tela tomava por realce); agora o app redesenha (Expose) */
    XSetWindowAttributes a = {0}; a.override_redirect = True;
    Window j = XCreateWindow(d, raiz, x, y, ww, hh, 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect, &a);
    return j;
}
static Window app_win;   /* janela (com WM_CLASS) sob o dedo no disparo */
/* onde a barra já esteve desde a "foto de antes": o app redesenha ali (menu/barra de ferramentas do GTK com degradê
   parcial) com pixels um pouco diferentes; a comparação de tela ignora esses retângulos */
static int sujo[16][4], nsujo;
static void suja(int x, int y, int w_, int h_) {
    for (int i = 0; i < nsujo; i++) if (sujo[i][0] == x && sujo[i][1] == y && sujo[i][2] == w_ && sujo[i][3] == h_) return;
    if (nsujo < 16) { sujo[nsujo][0] = x; sujo[nsujo][1] = y; sujo[nsujo][2] = w_; sujo[nsujo][3] = h_; nsujo++; }
}
/* some uma janela nossa e manda o app redesenhar o que ela cobria (2.2: sem isso sobravam pedaços do anel/barra no
   menu do GTK, redesenhados só depois — e a comparação de tela os tomava por realce) */
static void some(Window j, int destroi) {
    XWindowAttributes a; int ok = j && XGetWindowAttributes(d, j, &a) && a.map_state == IsViewable;
    if (destroi) XDestroyWindow(d, j); else XUnmapWindow(d, j);
    if (ok && app_win) {
        int ax, ay; Window ch;
        if (XTranslateCoordinates(d, raiz, app_win, a.x, a.y, &ax, &ay, &ch)) XClearArea(d, app_win, ax, ay, a.width, a.height, True);
    }
    XFlush(d);
}
static void sem_toque(Window j) { XShapeCombineRectangles(d, j, ShapeInput, 0, 0, NULL, 0, ShapeSet, Unsorted); }   /* o toque passa direto */
/* anel "pode soltar" (recortado em forma de anel: só ele cobre a tela) */
static Window anel; static int anel_vis;
#define AN 64
static void mostra_anel(int x, int y) {
    if (!anel) {
        anel = nova_janela(0, 0, AN, AN); XStoreName(d, anel, "brisa-texto anel");
        Pixmap m = XCreatePixmap(d, anel, AN, AN, 1); GC g = XCreateGC(d, m, 0, NULL);
        XSetForeground(d, g, 0); XFillRectangle(d, m, g, 0, 0, AN, AN);
        XSetForeground(d, g, 1); XFillArc(d, m, g, 0, 0, AN, AN, 0, 360 * 64);
        XSetForeground(d, g, 0); XFillArc(d, m, g, 7, 7, AN - 14, AN - 14, 0, 360 * 64);
        XShapeCombineMask(d, anel, ShapeBounding, 0, 0, m, ShapeSet);
        sem_toque(anel);
        XFreeGC(d, g); XFreePixmap(d, m);
        XSelectInput(d, anel, ExposureMask);
    }
    XMoveWindow(d, anel, x - AN / 2, y - AN / 2); XMapRaised(d, anel); anel_vis = 1;
    cairo_surface_t *s = cairo_xlib_surface_create(d, anel, DefaultVisual(d, scr), AN, AN); cairo_t *c = cairo_create(s);
    tema_carrega(); est_cor(c, T.destaque, 1); cairo_paint(c); cairo_destroy(c); cairo_surface_destroy(s); XFlush(d);
}
static void esconde_anel(void) { if (anel_vis) { some(anel, 0); anel_vis = 0; } }

/* aviso curto ("Copiado") */
static Window aviso; static long aviso_ate;
static void mostra_aviso(const char *msg) {
    int W, H; tela(&W, &H);
    cairo_surface_t *ms = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1); cairo_t *mc = cairo_create(ms);
    cairo_select_font_face(mc, "DejaVu Sans", 0, CAIRO_FONT_WEIGHT_BOLD); cairo_set_font_size(mc, 15 * EST_FONTE);
    cairo_text_extents_t te; cairo_text_extents(mc, msg, &te); cairo_destroy(mc); cairo_surface_destroy(ms);
    int aw = (int)te.x_advance + 48, ah = 44, ax = (W - aw) / 2, ay = H - ah - 96;
    if (aviso) XDestroyWindow(d, aviso);
    aviso = nova_janela(ax, ay, aw, ah); XStoreName(d, aviso, "brisa-texto aviso");
    sem_toque(aviso);
    XMapRaised(d, aviso);
    cairo_surface_t *s = cairo_xlib_surface_create(d, aviso, DefaultVisual(d, scr), aw, ah); cairo_t *c = cairo_create(s);
    tema_carrega(); est_cor(c, "#1f2a36", 1); cairo_paint(c);
    est_cor(c, T.ok, 1); cairo_arc(c, 22, ah / 2.0, 6, 0, 2 * M_PI); cairo_fill(c);
    est_cor(c, "#ffffff", 1); est_texto(c, msg, 36, ah / 2.0 + 5.5, 15, 1, 0, 0);
    cairo_destroy(c); cairo_surface_destroy(s); XFlush(d);
    aviso_ate = agora_ms() + AVISO_MS;
}
static void fecha_aviso(void) { if (aviso) { XDestroyWindow(d, aviso); aviso = 0; XFlush(d); } aviso_ate = 0; }

/* alças: gota com a ponta para cima (mesmo desenho do est_alca dos nossos apps). Janela 44x30, ponta em (22, 0). */
#define AL_W 44
#define AL_H 30
static Window alca[2]; static int alca_vis;
static Window barra, lupa; static int aberta, lupa_vis;
static void desenha_alca(Window j) {
    cairo_surface_t *s = cairo_xlib_surface_create(d, j, DefaultVisual(d, scr), AL_W, AL_H); cairo_t *c = cairo_create(s);
    tema_carrega(); est_cor(c, T.destaque, 1); cairo_paint(c);
    est_cor(c, "#ffffff", 0.9); cairo_arc(c, AL_W / 2.0, 15, 4, 0, 2 * M_PI); cairo_fill(c);
    cairo_destroy(c); cairo_surface_destroy(s);
}
static void poe_alca(int k, int x, int y) {   /* ponta em (x, y) */
    if (!alca[k]) {
        alca[k] = nova_janela(0, 0, AL_W, AL_H); XStoreName(d, alca[k], k ? "brisa-texto alça 1" : "brisa-texto alça 0");
        Pixmap m = XCreatePixmap(d, alca[k], AL_W, AL_H, 1); GC g = XCreateGC(d, m, 0, NULL);
        XSetForeground(d, g, 0); XFillRectangle(d, m, g, 0, 0, AL_W, AL_H);
        XSetForeground(d, g, 1); XFillArc(d, m, g, AL_W / 2 - 11, 4, 22, 22, 0, 360 * 64);
        XPoint p[3] = {{AL_W / 2, 0}, {AL_W / 2 + 9, 10}, {AL_W / 2 - 9, 10}}; XFillPolygon(d, m, g, p, 3, Convex, CoordModeOrigin);
        XShapeCombineMask(d, alca[k], ShapeBounding, 0, 0, m, ShapeSet);
        sem_toque(alca[k]);
        XFreeGC(d, g); XFreePixmap(d, m);
        XSelectInput(d, alca[k], ExposureMask);
    }
    XMoveWindow(d, alca[k], x - AL_W / 2, y); XMapRaised(d, alca[k]); desenha_alca(alca[k]);
}
static void move_alca(int k, int x, int y) { if (alca[k]) { XMoveWindow(d, alca[k], x - AL_W / 2, y); XFlush(d); } }   /* o X copia o conteúdo */
static void esconde_alcas(void) { for (int k = 0; k < 2; k++) if (alca[k]) some(alca[k], 0); alca_vis = 0; }

/* lupa 2×: copia da tela em volta de (cx, cy) (XGetImage só durante o arrasto) */
static long lupa_t;
static void atualiza_lupa(int cx, int cy, int forca) {
    long t = agora_ms(); if (!forca && t - lupa_t < 33) return; lupa_t = t;   /* até ~30 quadros/s */
    int W, H; tela(&W, &H);
    int sw = LUPA_W / 2, sh = LUPA_H / 2, sx = cx - sw / 2, sy = cy - sh / 2;
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    if (sx + sw > W) sx = W - sw;
    if (sy + sh > H) sy = H - sh;
    int lx = cx - LUPA_W / 2, ly = sy - LUPA_H - 34;   /* acima do dedo, sem cobrir a área copiada */
    if (ly < 2) { ly = cy - LUPA_H / 2; lx = cx + sw / 2 + 24 + LUPA_W <= W - 2 ? cx + sw / 2 + 24 : cx - sw / 2 - 24 - LUPA_W; }   /* no alto: ao lado */
    if (lx < 2) lx = 2;
    if (lx + LUPA_W > W - 2) lx = W - 2 - LUPA_W;
    if (ly < 2) ly = 2;
    if (ly + LUPA_H > H - 2) ly = H - 2 - LUPA_H;
    if (!lupa) { lupa = nova_janela(lx, ly, LUPA_W, LUPA_H); sem_toque(lupa); XStoreName(d, lupa, "brisa-texto lupa"); }
    XImage *im = XGetImage(d, raiz, sx, sy, sw, sh, AllPlanes, ZPixmap);
    if (!im) return;
    cairo_format_t f = im->bits_per_pixel == 16 ? CAIRO_FORMAT_RGB16_565 : im->bits_per_pixel == 32 ? CAIRO_FORMAT_RGB24 : CAIRO_FORMAT_INVALID;
    if (f == CAIRO_FORMAT_INVALID || cairo_format_stride_for_width(f, sw) != im->bytes_per_line) { XDestroyImage(im); return; }
    XMoveWindow(d, lupa, lx, ly);
    if (!lupa_vis) { XMapRaised(d, lupa); lupa_vis = 1; } else XRaiseWindow(d, lupa);
    cairo_surface_t *src = cairo_image_surface_create_for_data((unsigned char *)im->data, f, sw, sh, im->bytes_per_line);
    cairo_surface_t *s = cairo_xlib_surface_create(d, lupa, DefaultVisual(d, scr), LUPA_W, LUPA_H); cairo_t *c = cairo_create(s);
    cairo_save(c); cairo_scale(c, 2, 2); cairo_set_source_surface(c, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(c), CAIRO_FILTER_FAST); cairo_paint(c); cairo_restore(c);
    tema_carrega();
    double mx = (cx - sx) * 2.0;   /* o ponto do dedo dentro da lupa */
    est_cor(c, T.destaque, 0.9); cairo_rectangle(c, mx - 1, 6, 2, LUPA_H - 12); cairo_fill(c);
    est_cor(c, T.destaque, 1); cairo_set_line_width(c, 3); cairo_rectangle(c, 1.5, 1.5, LUPA_W - 3, LUPA_H - 3); cairo_stroke(c);
    cairo_destroy(c); cairo_surface_destroy(s); cairo_surface_destroy(src); XDestroyImage(im); XFlush(d);
}
static void esconde_lupa(void) { if (lupa_vis) { some(lupa, 0); lupa_vis = 0; } }

/* ---------------- a barra ---------------- */
enum { A_PALAVRA, A_TUDO, A_COPIAR, A_RECORTAR, A_COLAR, A_MAIS };
static const char *ROT[] = {N_("Selecionar palavra"), N_("Selecionar tudo"), N_("Copiar"), N_("Recortar"), N_("Colar"), N_("Mais…")};
static int com_palavra;   /* app que não está em TEXTO_APPS e o dedo não arrastou: a palavra é um botão da barra */
static cairo_surface_t *bsup; static cairo_t *bcr;
static int pegou, terminal, nb, acoes[6], bx, by, bw, bh, ox, oy;
static const char *brot[6], *bcor[6];
static int bmax, ja_tudo;   /* largura máxima usada na medida (a mesma no desenho); "Selecionar tudo" acabou de ser feito */
static void desenha_barra(int apertado) {
    tema_carrega();
    /* 25/12 (menu de texto): a pílula do est_barra desenha o próprio fundo; os cantos fora dela são recortados (XShape) */
    cairo_set_operator(bcr, CAIRO_OPERATOR_SOURCE); est_cor(bcr, EST_98 ? T.cartao : T.escuro ? T.cartao : T.barra, 1); cairo_paint(bcr); cairo_set_operator(bcr, CAIRO_OPERATOR_OVER);
    zonas_limpa();
    int ids[6]; for (int i = 0; i < nb; i++) ids[i] = i;
    est_barra(bcr, bcr, 0, 0, bmax, nb, brot, bcor, ids, apertado, NULL, NULL);
    cairo_surface_flush(bsup); XFlush(d);
}
static void recorta_pilula(Window j, int w_, int h_) {   /* forma da janela = retângulo de cantos redondos (raio do tema) */
    int r = EST_RAIO < 0.05 ? 0 : (int)(12 * EST_RAIO + 0.5);
    if (r > h_ / 2) r = h_ / 2;
    if (r < 1) return;
    Pixmap m = XCreatePixmap(d, j, w_, h_, 1); GC g = XCreateGC(d, m, 0, NULL);
    XSetForeground(d, g, 0); XFillRectangle(d, m, g, 0, 0, w_, h_);
    XSetForeground(d, g, 1);
    XFillRectangle(d, m, g, r, 0, w_ - 2 * r, h_); XFillRectangle(d, m, g, 0, r, w_, h_ - 2 * r);
    XFillArc(d, m, g, 0, 0, 2 * r, 2 * r, 0, 360 * 64); XFillArc(d, m, g, w_ - 2 * r - 1, 0, 2 * r, 2 * r, 0, 360 * 64);
    XFillArc(d, m, g, 0, h_ - 2 * r - 1, 2 * r, 2 * r, 0, 360 * 64); XFillArc(d, m, g, w_ - 2 * r - 1, h_ - 2 * r - 1, 2 * r, 2 * r, 0, 360 * 64);
    XShapeCombineMask(d, j, ShapeBounding, 0, 0, m, ShapeSet);
    XFreeGC(d, g); XFreePixmap(d, m);
}
/* cx = centro; topo = alto da seleção (a barra fica acima); baixo = embaixo das alças (se não couber em cima).
   25/12 (menu de texto, docs/36): só as ações possíveis — sem seleção não há Recortar/Copiar; sem nada para colar
   não há Colar; logo depois de "Selecionar tudo" ele some. Ordem do Android/iOS: Recortar · Copiar · Colar ·
   Selecionar tudo · Mais…. Lugar: acima; sem espaço, abaixo das alças — nunca na faixa física de baixo nem além da
   janela do app (que encolhe acima do teclado virtual). */
static void abre_barra(int cx, int topo, int baixo, int term) {
    terminal = term; nb = 0;
    int colar = (texto && ntexto) || XGetSelectionOwner(d, CLIPBOARD) != None;
    if (com_palavra) acoes[nb++] = A_PALAVRA;
    else { if (!term) acoes[nb++] = A_RECORTAR; acoes[nb++] = A_COPIAR; }
    if (colar) acoes[nb++] = A_COLAR;
    if (!term && !ja_tudo) acoes[nb++] = A_TUDO;
    acoes[nb++] = A_MAIS;
    tema_carrega();
    for (int i = 0; i < nb; i++) { brot[i] = _(ROT[acoes[i]]); bcor[i] = T.destaque; }
    int W, H; tela(&W, &H); est_tela(W, H);
    bmax = W - 8;
    cairo_surface_t *ms = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1); cairo_t *mc = cairo_create(ms);
    double fw, fh; est_barra(NULL, mc, 0, 0, bmax, nb, brot, bcor, NULL, -1, &fw, &fh); cairo_destroy(mc); cairo_surface_destroy(ms);
    bw = (int)fw; bh = (int)fh;
    int lim_cima = 2, lim_baixo = H - 4;
    if (app_win) {   /* a janela do app (encolhe acima do teclado virtual): a barra não passa do fim dela */
        XWindowAttributes a; int ax, ay; Window ch;
        if (XGetWindowAttributes(d, app_win, &a) && XTranslateCoordinates(d, app_win, raiz, 0, 0, &ax, &ay, &ch) && ay + a.height < lim_baixo && ay + a.height > H / 3)
            lim_baixo = ay + a.height;
    }
    int faixa = !strcmp(EST_ROTACAO, "normal") || !EST_ROTACAO[0] ? H - est_faixa_px() : H;   /* faixa física de baixo */
    bx = cx - bw / 2; by = topo - bh - 12;   /* acima da seleção (o dedo e as alças ficam embaixo) */
    if (by < lim_cima) {
        int b2 = baixo + 10;
        by = b2 + bh <= lim_baixo && b2 + bh <= faixa ? b2 : lim_cima;   /* abaixo das alças; sem lugar: no alto, por cima */
    }
    if (bx < 4) bx = 4;
    if (bx + bw > W - 4) bx = W - 4 - bw;
    if (by + bh > lim_baixo) by = lim_baixo - bh;
    if (by < lim_cima) by = lim_cima;
    barra = nova_janela(bx, by, bw, bh); XStoreName(d, barra, "brisa-texto barra");
    recorta_pilula(barra, bw, bh);
    suja(bx, by, bw, bh);
    XSelectInput(d, barra, ExposureMask | ButtonPressMask | ButtonReleaseMask);
    XMapRaised(d, barra);
    bsup = cairo_xlib_surface_create(d, barra, DefaultVisual(d, scr), bw, bh); bcr = cairo_create(bsup);
    desenha_barra(-1); aberta = 1; pegou = 0;
    {   /* botões na tela (para o brisa-texto-teste): "ação x y w h" por linha, coordenadas da tela; a zona de toque
           (o item + 6 px de folga do zona()) cortada pela janela da barra, que é o que o dedo alcança de fato */
        char b[512]; int n = 0;
        for (int i = 0; i < est_nz && n < (int)sizeof b - 48; i++) {
            int x0 = (int)est_z[i].x, y0 = (int)est_z[i].y, x1 = (int)(est_z[i].x + est_z[i].w), y1 = (int)(est_z[i].y + est_z[i].h);
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 > bw) x1 = bw;
            if (y1 > bh) y1 = bh;
            n += snprintf(b + n, sizeof b - n, "%d %d %d %d %d\n", acoes[est_z[i].id], bx + x0, by + y0, x1 - x0, y1 - y0);
        }
        XChangeProperty(d, barra, BOTOES_ATOM, XA_STRING, 8, PropModeReplace, (unsigned char *)b, n);
    }
}
static void fecha_barra(void) {
    if (!aberta) return;
    if (pegou) XUngrabPointer(d, CurrentTime);
    cairo_destroy(bcr); cairo_surface_destroy(bsup); some(barra, 1);
    aberta = pegou = 0;
}
static void tecla(KeySym mod, KeySym k) {
    KeyCode cm = mod ? XKeysymToKeycode(d, mod) : 0, ck = XKeysymToKeycode(d, k);
    if (!ck) return;
    if (cm) XTestFakeKeyEvent(d, cm, True, 0);
    XTestFakeKeyEvent(d, ck, True, 0); XTestFakeKeyEvent(d, ck, False, 0);
    if (cm) XTestFakeKeyEvent(d, cm, False, 0);
    XFlush(d);
}
static void clique(int b, int x, int y, int vezes) {
    XTestFakeMotionEvent(d, scr, x, y, 0);
    for (int i = 0; i < vezes; i++) { XTestFakeButtonEvent(d, b, True, 0); XTestFakeButtonEvent(d, b, False, 0); }
    XFlush(d);
}
static int botoes_soltos(int ms) {   /* espera o X processar o soltar do dedo (até ms) */
    for (int i = 0; i < ms / 10; i++) {
        Window r, f; int rx, ry, wx, wy; unsigned m;
        if (!XQueryPointer(d, raiz, &r, &f, &rx, &ry, &wx, &wy, &m) || !(m & (Button1Mask | Button2Mask | Button3Mask))) return 1;
        usleep(10000);
    }
    return 0;
}

/* ---------------- toque: leitura direta, mapa para a tela, posse exclusiva ---------------- */
static char nome_toque[128] = "silead";   /* nome do dispositivo aberto (para achar as matrizes dele no X) */
static int abre_touch(void) {
    {   /* teste automatizado: outro dispositivo (brisa-texto-teste), indicado na raiz; some se não abrir */
        Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
        if (XGetWindowProperty(d, raiz, TOQUE_ATOM, 0, 64, False, XA_STRING, &tipo, &fmt, &n, &resto, &v) == Success && v) {
            char cam[256]; snprintf(cam, sizeof cam, "%.*s", (int)n, (char *)v); XFree(v);
            int f = open(cam, O_RDONLY | O_CLOEXEC);
            if (f >= 0) {
                if (ioctl(f, EVIOCGNAME(sizeof nome_toque), nome_toque) < 0) snprintf(nome_toque, sizeof nome_toque, "?");
                fprintf(stderr, "brisa-texto: toque de teste %s (%s)\n", cam, nome_toque); return f;
            }
            XDeleteProperty(d, raiz, TOQUE_ATOM);
        }
    }
    snprintf(nome_toque, sizeof nome_toque, "silead");
    DIR *dir = opendir("/sys/class/input"); struct dirent *e; char p[300], nome[128];
    if (!dir) return -1;
    while ((e = readdir(dir))) {
        if (strncmp(e->d_name, "event", 5)) continue;
        snprintf(p, sizeof p, "/sys/class/input/%s/device/name", e->d_name);
        FILE *f = fopen(p, "r"); if (!f) continue;
        if (fgets(nome, sizeof nome, f) && strstr(nome, "silead")) { fclose(f); snprintf(p, sizeof p, "/dev/input/%s", e->d_name); closedir(dir); return open(p, O_RDONLY | O_CLOEXEC); }
        fclose(f);
    }
    closedir(dir); return -1;
}
/* bruto → tela: normaliza pela faixa do eixo, aplica a "libinput Calibration Matrix" (calibração do SD) e a
   "Coordinate Transformation Matrix" (rotação do gira-tela), como o libinput e o X fazem; mdx/mdy = ajuste fino
   pela conferência com o ponteiro do X. */
static double CAL[9], CTM[9]; static int ax0, ax1 = 1, ay0, ay1 = 1, mdx, mdy, mapa_ok = -1;
static int le_prop9(int dev, const char *nome, double *m) {
    Atom a = XInternAtom(d, nome, True); if (a == None) return 0;
    Atom tipo; int fmt; unsigned long n, resto; unsigned char *dados = NULL;
    if (XIGetProperty(d, dev, a, 0, 9, False, AnyPropertyType, &tipo, &fmt, &n, &resto, &dados) != Success || !dados) return 0;
    int ok = fmt == 32 && n == 9; if (ok) for (int i = 0; i < 9; i++) m[i] = ((float *)dados)[i];
    XFree(dados); return ok;
}
static void le_mapa(int fd) {
    static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    memcpy(CAL, I, sizeof CAL); memcpy(CTM, I, sizeof CTM);
    struct input_absinfo ai;
    if (!ioctl(fd, EVIOCGABS(ABS_X), &ai) && ai.maximum > ai.minimum) { ax0 = ai.minimum; ax1 = ai.maximum; }
    if (!ioctl(fd, EVIOCGABS(ABS_Y), &ai) && ai.maximum > ai.minimum) { ay0 = ai.minimum; ay1 = ai.maximum; }
    int maj = 2, min = 0; if (XIQueryVersion(d, &maj, &min) != Success) return;
    int n; XIDeviceInfo *di = XIQueryDevice(d, XIAllDevices, &n);
    for (int i = 0; di && i < n; i++)
        if (strstr(di[i].name, nome_toque) && di[i].use != XIMasterPointer) {
            le_prop9(di[i].deviceid, "libinput Calibration Matrix", CAL);
            le_prop9(di[i].deviceid, "Coordinate Transformation Matrix", CTM);
            break;
        }
    if (di) XIFreeDeviceInfo(di);
}
static void mapeia(int rx, int ry, int *sx, int *sy) {
    double nx = (rx - ax0) / (double)(ax1 - ax0), ny = (ry - ay0) / (double)(ay1 - ay0);
    double x1 = CAL[0] * nx + CAL[1] * ny + CAL[2], y1 = CAL[3] * nx + CAL[4] * ny + CAL[5];
    double x2 = CTM[0] * x1 + CTM[1] * y1 + CTM[2], y2 = CTM[3] * x1 + CTM[4] * y1 + CTM[5];
    int W, H; tela(&W, &H);
    *sx = (int)lround(x2 * W) + mdx; *sy = (int)lround(y2 * H) + mdy;
}
/* confere o mapa com o ponteiro do X (dedo acabou de soltar em (rx, ry) brutos): 1 = dá para prender o toque */
static int confere_mapa(int fd, int rx, int ry) {
    Window r, f; int px, py, wx, wy; unsigned m;
    if (!XQueryPointer(d, raiz, &r, &f, &px, &py, &wx, &wy, &m)) return 0;
    le_mapa(fd); mdx = mdy = 0;
    int sx, sy; mapeia(rx, ry, &sx, &sy);
    int ex = px - sx, ey = py - sy;
    fprintf(stderr, "brisa-texto: mapa bruto %d,%d → %d,%d; ponteiro %d,%d (erro %d,%d)\n", rx, ry, sx, sy, px, py, ex, ey);
    if (abs(ex) > 40 || abs(ey) > 40) return mapa_ok = 0;
    mdx = ex; mdy = ey; return mapa_ok = 1;
}

/* nossos apps (têm a seleção própria do estacao.h, ou não têm texto): botão 3 com o dedo na tela */
static const char *NATIVOS[] = {"lancador", "menu-iniciar", "alternador", "configuracoes", "arquivos", "vpn-fortinet",
    "armazenamento", "sobre", "loja", "calculadora", "captura", "calibra-toque", "botoes-tela", "standby-tela",
    "svkbd", "brisa-teclado", "teclas", "galeria", "tocador", "videos", "controle", "teste-toque", "monitor",
    "brisa-monitor", "brisa-texto-teste", "relogio", "calendario", "notas", "tarefas", "senhas", "senhas-escolher",
    "tempo", "radio", "noticias", "conversor", "contatos", "gravador", "qr", "livros", "avisos", "copiados", "ponte", "backup-nas", "tela", "vnc", "vnc-servidor", "yt",
    "lbreakout2", "ltris", "mpv", "feh", "mupdf", "mupdf-x11", "imagens",
    "corsix-th", "CorsixTH", "opendune", "freeciv", "freeciv-sdl2", "freeciv-client", "vcmiclient", "prboom", "chocolate-doom", "opentyrian", "stella", "scummvm", "dosbox", "retroarch", NULL};
/* janelas IGNORADAS (20/12): jogos com controle de toque próprio, em que segurar o dedo é jogar (o controle virtual
   do Diablo fica apertado por muito tempo): nada de anel, barra ou botão 3. Jogos de mouse em que segurar deve
   ser o botão direito vão em NATIVOS (corsix-th, opendune, freeciv, vcmiclient). */
static const char *IGNORADOS[] = {"devilutionx", "diablo", "7kaa", "stratagus", "wargus", "heroes-remoto", NULL};   /* 7kaa e stratagus: o próprio jogo faz segurar = botão direito; heroes-remoto (21/12): segurar = botão direito APERTADO até soltar, feito pelo próprio app */
static const char *TERMINAIS[] = {"xterm", "uxterm", "urxvt", "st", "st-256color", "painel", NULL};
/* apps de texto: soltar o toque longo seleciona a palavra na hora (toque duplo). Nos outros o toque duplo podia
   apertar um botão duas vezes: lá a palavra fica como botão da barra. */
static const char *TEXTO_APPS[] = {"leafpad", "netsurf", "netsurf-gtk", "netsurf-gtk2", "mousepad", "geany", "xedit",
    "abiword", "gnumeric", "sc-im", "weston-editor", NULL};
/* editores GTK: a seleção (palavra e alças) vai por teclado (2.2). NetSurf fica no mouse (o texto da página não
   tem cursor) e o xterm no botão 3. */
static const char *TECLAS_APPS[] = {"leafpad", "mousepad", "geany", "abiword", "gnumeric", NULL};
static int na_lista(const char *s, const char **l) { for (int i = 0; l[i]; i++) if (!strcasecmp(s, l[i])) return 1; return 0; }
static void classe_sob_ponteiro(char *nome, size_t n, int *px, int *py) {
    Window r, filho, j = raiz; int rx, ry, wx, wy; unsigned m;
    nome[0] = 0; *px = *py = 0; app_win = 0;
    if (!XQueryPointer(d, raiz, &r, &filho, &rx, &ry, &wx, &wy, &m)) return;
    *px = rx; *py = ry;
    for (int i = 0; i < 8 && filho; i++) {
        j = filho; XClassHint ch = {0};
        if (XGetClassHint(d, j, &ch)) {
            if (ch.res_name) { snprintf(nome, n, "%s", ch.res_name); app_win = j; }
            if (ch.res_name) XFree(ch.res_name);
            if (ch.res_class) XFree(ch.res_class);
            if (nome[0]) return;
        }
        if (!XQueryPointer(d, j, &r, &filho, &rx, &ry, &wx, &wy, &m)) return;
    }
}

/* ---------------- onde está a seleção: compara a janela do app antes e depois ---------------- */
static XImage *base; static int jx, jy, jw, jh;
static void captura_base(void) {   /* no disparo do toque longo, antes do anel */
    if (base) { XDestroyImage(base); base = NULL; }
    nsujo = 0;
    int W, H; tela(&W, &H); jx = 0; jy = 0; jw = W; jh = H;
    /* 2.2: a janela MAIS FUNDA sob o dedo (a área do texto: no GTK 2 o GtkTextView tem janela X própria; no xterm a
       vt100), não a do app inteiro: menu, barra de rolagem e o que a nossa barra cobriu ficam fora da comparação */
    Window r, f, j = raiz, boa = 0; int rx, ry, wx, wy; unsigned m;
    for (int i = 0; i < 12 && XQueryPointer(d, j, &r, &f, &rx, &ry, &wx, &wy, &m) && f; i++) {
        if (f == anel || f == lupa || f == barra || f == alca[0] || f == alca[1] || f == aviso) break;
        XWindowAttributes a; if (!XGetWindowAttributes(d, f, &a) || a.map_state != IsViewable) break;
        if (a.width >= 60 && a.height >= 24) boa = f;
        j = f;
    }
    XWindowAttributes a; int ox, oy; Window ch;
    if (boa && XGetWindowAttributes(d, boa, &a) && XTranslateCoordinates(d, boa, raiz, 0, 0, &ox, &oy, &ch)) {
        jx = ox < 0 ? 0 : ox; jy = oy < 0 ? 0 : oy;
        jw = ox + a.width > W ? W - jx : ox + a.width - jx; jh = oy + a.height > H ? H - jy : oy + a.height - jy;
    }
    fprintf(stderr, "brisa-texto: base %dx%d+%d+%d\n", jw, jh, jx, jy);
    if (jw > 0 && jh > 0) base = XGetImage(d, raiz, jx, jy, jw, jh, AllPlanes, ZPixmap);
}
/* copia a "foto de antes" por cima das nossas janelas visíveis (2.2: o arrasto mede com as alças na tela) */
static void tapa_nossas(XImage *a, int bpp) {
    Window js[4] = {alca[0], alca[1], lupa, barra}; int vis[4] = {alca_vis, alca_vis, lupa_vis, aberta};
    for (int k = 0; k < 4 + nsujo; k++) {
        XWindowAttributes at;
        if (k >= 4) { at.x = sujo[k - 4][0]; at.y = sujo[k - 4][1]; at.width = sujo[k - 4][2]; at.height = sujo[k - 4][3]; }
        else if (!js[k] || !vis[k] || !XGetWindowAttributes(d, js[k], &at) || at.map_state != IsViewable) continue;
        int x0 = at.x - jx, y0 = at.y - jy, x1 = x0 + at.width, y1 = y0 + at.height;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > jw) x1 = jw;
        if (y1 > jh) y1 = jh;
        for (int r = y0; r < y1 && x1 > x0; r++)
            memcpy(a->data + r * a->bytes_per_line + x0 * bpp, base->data + r * base->bytes_per_line + x0 * bpp, (x1 - x0) * bpp);
    }
}
/* pontas da seleção: 1ª linha que mudou (de largura ≥ 6 px: o cursor piscando não conta) → início (x à esquerda,
   base da linha); última → fim (x à direita). Linhas de uma "faixa de texto" = fileiras seguidas com a mesma extensão. */
static int p0x, p0y, p0h, p1x, p1y, p1h;   /* ponta: x, y logo abaixo da linha, altura da linha */
static int alt_linha = 18; static double larg_letra = 8;   /* medidas na própria seleção */
static int faixa0, faixa1;   /* se faixa1: só as fileiras de tela [faixa0, faixa1) contam (arrasto por teclado) */
static int acha_pontas(void) {
    if (!base) return 0;
    /* tela parada: duas fotos iguais seguidas (o app ainda redesenhando o que as nossas janelas cobriam deixava
       restos que viravam "realce"); até ~0,2 s */
    XSync(d, False);
    XImage *a = XGetImage(d, raiz, jx, jy, jw, jh, AllPlanes, ZPixmap);
    if (!a) return 0;
    for (int t = 0; t < 5; t++) {
        usleep(70000);
        XImage *b2 = XGetImage(d, raiz, jx, jy, jw, jh, AllPlanes, ZPixmap);
        if (!b2) break;
        int igual = b2->bytes_per_line == a->bytes_per_line && !memcmp(a->data, b2->data, (size_t)a->bytes_per_line * jh);
        XDestroyImage(a); a = b2;
        if (igual) break;
    }
    int bpp = a->bits_per_pixel / 8, ok = 0;
    if ((bpp == 2 || bpp == 4) && a->bits_per_pixel == base->bits_per_pixel && a->bytes_per_line == base->bytes_per_line) {
        tapa_nossas(a, bpp);   /* alças, lupa e barra visíveis não contam como realce */
        short *mn = malloc(jh * sizeof *mn), *mx = malloc(jh * sizeof *mx);
        int prim = -1, ult = -1;
        for (int r = 0; mn && mx && r < jh; r++) {
            const unsigned char *pa = (unsigned char *)a->data + r * a->bytes_per_line, *pb = (unsigned char *)base->data + r * base->bytes_per_line;
            /* 2.2: a MAIOR faixa contínua de pixels diferentes (falhas de até 2 px): o realce é uma faixa cheia;
               cursor piscando e restos de redesenho em outro ponto da fileira não contam */
            int e = -1, dd = -1, ce = -1, cd = -1;
            if (faixa1 && (jy + r < faixa0 || jy + r >= faixa1)) { mn[r] = -1; mx[r] = -1; continue; }
            if (memcmp(pa, pb, jw * bpp))
                for (int x = 0; x < jw; x++) {
                    if (!memcmp(pa + x * bpp, pb + x * bpp, bpp)) continue;
                    if (ce >= 0 && x - cd <= 3) cd = x; else { ce = cd = x; }
                    if (cd - ce > dd - e) { e = ce; dd = cd; }
                }
            mn[r] = e; mx[r] = dd;
            if (!(e >= 0 && dd - e >= 5)) mn[r] = -1;
        }
        /* só blocos de fileiras com a MESMA faixa e altura de linha de texto contam (o realce de uma linha é um
           retângulo; restos de alça/lupa têm formato de gota e altura menor) */
        int min_h = alt_linha * 6 / 10; if (min_h < 6) min_h = 6;
        for (int r = 0; mn && mx && r < jh; ) {
            if (mn[r] < 0) { r++; continue; }
            int f = r + 1; while (f < jh && mn[f] >= 0 && abs(mn[f] - mn[f - 1]) <= 2 && abs(mx[f] - mx[f - 1]) <= 2) f++;
            if (f - r < min_h) for (int k = r; k < f; k++) mn[k] = -1;
            else { if (prim < 0) prim = r; ult = f - 1; }
            r = f;
        }
        if (prim >= 0) {
            int f0 = prim; while (f0 + 1 <= ult && mn[f0 + 1] >= 0 && abs(mn[f0 + 1] - mn[prim]) <= 2 && abs(mx[f0 + 1] - mx[prim]) <= 2) f0++;
            int i1 = ult; while (i1 - 1 >= prim && mn[i1 - 1] >= 0 && abs(mn[i1 - 1] - mn[ult]) <= 2 && abs(mx[i1 - 1] - mx[ult]) <= 2) i1--;
            p0x = jx + mn[prim]; p0y = jy + f0 + 1; p0h = f0 - prim + 1;
            p1x = jx + mx[ult] + 1; p1y = jy + ult + 1; p1h = ult - i1 + 1;
            if (p0h < 8) p0h = 8;
            if (p1h < 8) p1h = 8;
            ok = 1;
        }
        free(mn); free(mx);
    }
    XDestroyImage(a);
    return ok;
}

/* ---------------- a seleção na tela (alças + barra; toque preso) ---------------- */
static int sel_ativa, presa, fd_toque = -1, sel_term, sel_teclas, tec_arr, tec_pend; static long sel_ate;
static void poe_selecao(void) {   /* alças nas pontas + barra acima */
    int baixo = (p0y > p1y ? p0y : p1y) + AL_H;
    if (presa) { poe_alca(0, p0x, p0y); poe_alca(1, p1x, p1y); alca_vis = 1; }
    int cx = p0y == p1y ? (p0x + p1x) / 2 : (jx + jw / 2);
    ox = p0x + 2; oy = p0y - p0h / 2;
    abre_barra(cx, p0y - p0h, baixo, sel_term);
    sel_ate = agora_ms() + SEL_MS;
}
#define termina_selecao() termina_selecao_(__LINE__)
static void termina_selecao_(int linha) {
    if (getenv("BRISA_TEXTO_DEBUG")) fprintf(stderr, "%ld termina_selecao (linha %d)\n", agora_ms(), linha);
    esconde_alcas(); esconde_lupa(); fecha_barra();
    if (presa && fd_toque >= 0) ioctl(fd_toque, EVIOCGRAB, 0);
    presa = sel_ativa = 0; sel_ate = 0; com_palavra = 0; tec_arr = 0; ja_tudo = 0;
    if (base) { XDestroyImage(base); base = NULL; }
    XFlush(d);
}
/* depois do toque longo (dedo já solto) ou de "Selecionar tudo": acha as pontas e mostra alças/barra.
   (fx0,fy0)-(fx1,fy1): pontas de reserva se a comparação não achar nada (o app não realçou). */
static void entra_selecao(int fx0, int fy0, int fx1, int fy1, int pode_prender) {
    if (!acha_pontas()) {
        if (fx1 < fx0 && fy1 <= fy0) { int t = fx0; fx0 = fx1; fx1 = t; t = fy0; fy0 = fy1; fy1 = t; }
        p0x = fx0; p0y = fy0 + 9; p0h = 18; p1x = fx1; p1y = fy1 + 9; p1h = 18;
    }
    if (pode_prender && fd_toque >= 0 && !presa) presa = ioctl(fd_toque, EVIOCGRAB, 1) == 0;
    sel_ativa = 1;
    poe_selecao();
}
/* ---------------- 2.2: seleção por teclado (editores GTK) ---------------- */
/* texto selecionado agora (PRIMARY do app), sem mexer no texto guardado; -1 = sem seleção (dono é o daemon) */
static int le_sel(char *buf, int max) {
    Window dono = XGetSelectionOwner(d, XA_PRIMARY);
    if (dono == None || dono == w) return -1;
    XConvertSelection(d, XA_PRIMARY, UTF8, LE_ATOM, w, CurrentTime); XFlush(d);
    XEvent e;
    for (int i = 0; i < 60; i++) {
        if (XCheckTypedWindowEvent(d, w, SelectionNotify, &e)) {
            if (e.xselection.property == None) return -1;
            Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
            if (XGetWindowProperty(d, w, LE_ATOM, 0, max / 4, True, AnyPropertyType, &tipo, &fmt, &n, &resto, &v) != Success || !v) return -1;
            int k = (int)n < max - 1 ? (int)n : max - 1; memcpy(buf, v, k); buf[k] = 0; XFree(v); return k;
        }
        usleep(10000);
    }
    return -1;
}
/* espera o app processar as teclas: o pedido do PRIMARY entra na fila DEPOIS delas, então a resposta só vem com
   tudo processado (sem isso a tela era medida no meio do caminho: ← já feito, Shift+→ ainda não). Sem seleção (sem
   dono) não há a quem perguntar: espera um pouco. */
static char barr_txt[16384];
/* _NET_WM_PING ao app (o GTK responde na raiz): a resposta só sai depois das teclas que estavam na fila */
static int ping(void) {
    if (!app_win) return 0;
    static long serie = 1000; static Atom WMP, PING; if (!WMP) { WMP = XInternAtom(d, "WM_PROTOCOLS", False); PING = XInternAtom(d, "_NET_WM_PING", False); }
    long ts = ++serie;
    XSelectInput(d, raiz, SubstructureNotifyMask);
    XEvent e; memset(&e, 0, sizeof e);
    e.xclient.type = ClientMessage; e.xclient.window = app_win; e.xclient.message_type = WMP; e.xclient.format = 32;
    e.xclient.data.l[0] = PING; e.xclient.data.l[1] = ts; e.xclient.data.l[2] = app_win;
    XSendEvent(d, app_win, False, NoEventMask, &e); XFlush(d);
    int ok = 0;
    for (int i = 0; i < 60 && !ok; i++) {   /* até ~0,6 s */
        while (XCheckTypedWindowEvent(d, raiz, ClientMessage, &e))
            if (e.xclient.message_type == WMP && (Atom)e.xclient.data.l[0] == PING && e.xclient.data.l[1] == ts) ok = 1;
        if (!ok) usleep(10000);
    }
    XSelectInput(d, raiz, NoEventMask);
    return ok;
}
static int barreira(void) {
    int pg = ping();
    char *b = barr_txt; int n = le_sel(b, sizeof barr_txt); if (n < 0) b[0] = 0;
    if (n < 0 && !pg) usleep(120000);
    return n;
}
static int conta_letras(const char *t) { int n = 0; for (; *t; t++) if (((unsigned char)*t & 0xC0) != 0x80) n++; return n; }
/* tecla k n vezes com os modificadores m1/m2 apertados (XTest) */
static void teclas(KeySym m1, KeySym m2, KeySym k, int n) {
    KeyCode c1 = m1 ? XKeysymToKeycode(d, m1) : 0, c2 = m2 ? XKeysymToKeycode(d, m2) : 0, ck = XKeysymToKeycode(d, k);
    if (!ck || n <= 0) return;
    if (c1) XTestFakeKeyEvent(d, c1, True, 0);
    if (c2) XTestFakeKeyEvent(d, c2, True, 0);
    for (int i = 0; i < n; i++) { XTestFakeKeyEvent(d, ck, True, 0); XTestFakeKeyEvent(d, ck, False, 0); if (i % 64 == 63) XFlush(d); }
    if (c2) XTestFakeKeyEvent(d, c2, False, 0);
    if (c1) XTestFakeKeyEvent(d, c1, False, 0);
    XFlush(d);
}
/* foco na janela do app (a do dedo) antes das teclas */
static void foca_app(void) {
    if (!app_win) return;
    Window f; int rv; XGetInputFocus(d, &f, &rv);
    for (Window j = f; j && j != raiz && j != PointerRoot; ) {   /* já está no app (ou numa filha dele)? */
        if (j == app_win) return;
        Window r, pai, *filhos = NULL; unsigned nf;
        if (!XQueryTree(d, j, &r, &pai, &filhos, &nf)) break;
        if (filhos) XFree(filhos);
        j = pai;
    }
    XWindowAttributes a;
    if (XGetWindowAttributes(d, app_win, &a) && a.map_state == IsViewable) { XSetInputFocus(d, app_win, RevertToParent, CurrentTime); XSync(d, False); usleep(30000); }
}
static int contem(int x, int y) {   /* o realce da palavra (uma linha: a da ponta final) cobre o ponto do dedo? */
    int ini = p0y == p1y ? p0x : p1x - (int)(conta_letras(barr_txt) * larg_letra) - 2;
    return y >= p1y - p1h - 6 && y <= p1y + 6 && x >= ini - 6 && x <= p1x + 6;
}
/* palavra sob o dedo por teclado. 1 = marcou e cobre o dedo; 2 = marcou outra coisa; 0 = nada realçou */
static int eh_letra(unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80; }
static int palavra_teclado(int x, int y) {
    foca_app();
    clique(1, x, y, 1); usleep(150000);   /* cursor no ponto (o toque longo pode ter arrastado uma ou duas letras) */
    /* 2.4 (25/12): SONDA — o que vem depois do cursor (Shift+→ e lê o PRIMARY). Letra: o cursor está no começo ou no
       meio da palavra → Ctrl+→ Ctrl+← Ctrl+Shift+→. Espaço/fim de linha/nada: está no FIM da palavra → Ctrl+←
       Ctrl+Shift+→. Antes tentava sempre o 1º jeito e, no fim da palavra, ele marcava a palavra SEGUINTE; a 2ª
       tentativa (com 0,3 s de espera contra o clique duplo) levava a seleção a ~1,6 s depois de soltar o dedo. */
    teclas(XK_Shift_L, 0, XK_Right, 1); barreira();
    int dentro = barr_txt[0] && eh_letra((unsigned char)barr_txt[0]);
    if (barr_txt[0]) { teclas(0, 0, XK_Left, 1); ping(); }   /* ← sem Shift: o GTK volta à ponta da seleção = o ponto */
    for (int k = 0; k < 2; k++) {
        int jeito_a = (k == 0) == dentro;   /* 1º o jeito da sonda; o outro só se ele não cobrir o dedo */
        if (k) { usleep(300000); clique(1, x, y, 1); usleep(150000); }   /* o novo clique não pode virar clique duplo */
        captura_base();                       /* "antes" sem seleção e sem o anel (restos do anel viravam "realce") */
        if (jeito_a) { teclas(XK_Control_L, 0, XK_Right, 1); teclas(XK_Control_L, 0, XK_Left, 1); }
        else teclas(XK_Control_L, 0, XK_Left, 1);
        teclas(XK_Control_L, XK_Shift_L, XK_Right, 1);
        barreira();
        int ok = acha_pontas(), palavra = barr_txt[0] && !strchr(barr_txt, '\n');   /* palavra não tem quebra de linha */
        fprintf(stderr, "brisa-texto: palavra %s%s (%d,%d): «%.30s» %s %d,%d–%d,%d\n", jeito_a ? "A" : "B", k ? " (2ª)" : "", x, y, barr_txt,
                ok ? "realce" : "nada", p0x, p0y, p1x, p1y);
        if (ok && palavra && contem(x, y)) return 1;
        if (k) return ok ? (contem(x, y) ? 1 : 2) : 0;
    }
    return 0;
}
/* medidas para converter o arrasto em teclas: altura da linha e largura média da letra da seleção atual */
static void mede_letras(void) {
    if (p0y == p1y && p0h >= 8 && p0h <= 60) alt_linha = p0h;
    char b[512]; int n = le_sel(b, sizeof b);
    if (n > 0 && p0y == p1y && !strchr(b, '\n')) {
        int L = conta_letras(b); double lw = L > 0 ? (p1x - p0x) / (double)L : 0;
        if (lw >= 3 && lw <= 40) larg_letra = lw;
    }
}
/* arrasto de alça por teclado: estado */
static int tec_k, anc_x, anc_y, bloq, bloq_v, ty_bloq; static double ex, ey; static long tec_t, med_t;
/* pegou a alça k: refaz a seleção com a âncora na outra ponta (o cursor do GTK fica na ponta que o dedo segura) */
static int tec_pega(int k) {
    static char b[MAXTEXTO / 16]; int n = le_sel(b, sizeof b);
    int L = n > 0 ? conta_letras(b) : -1;
    fprintf(stderr, "brisa-texto: alça %d por teclado: %d letras\n", k, L);
    if (L <= 0 || L > 4000) return 0;
    foca_app();
    if (k) { teclas(0, 0, XK_Left, 1); teclas(XK_Shift_L, 0, XK_Right, L); }    /* ← vai ao início; Shift+→ até o fim */
    else { teclas(0, 0, XK_Right, 1); teclas(XK_Shift_L, 0, XK_Left, L); }      /* → vai ao fim; Shift+← até o início */
    barreira();
    anc_x = k ? p0x : p1x; anc_y = k ? p0y : p1y; tec_k = k;
    ex = k ? p1x : p0x; ey = (k ? p1y : p0y) - alt_linha / 2.0;
    tec_t = med_t = 0; bloq = bloq_v = 0; return tec_arr = 1;
}
/* confere na tela onde está a ponta que se mexe (a outra é a âncora) */
/* A LINHA da ponta vem do texto (quantas quebras de linha a seleção tem: exato, não depende de restos na tela); a
   COLUNA vem da tela, só na faixa daquela linha. Seleção vazia = ponta na âncora. k = alça que se mexe. */
static int margem_x = -1;
static int tec_mede(int *hx, int *hy) {
    int nl = 0; for (const char *c = barr_txt; *c; c++) nl += *c == '\n';
    int yb = anc_y + (tec_k ? nl : -nl) * alt_linha, x;
    if (!barr_txt[0]) { x = anc_x; yb = anc_y; }
    else {
        faixa0 = yb - alt_linha - 3; faixa1 = yb + 3;
        int ok = acha_pontas(); faixa0 = faixa1 = 0;
        if (ok) {
            x = tec_k ? p1x : p0x;
            if (tec_k && nl) margem_x = p0x;          /* a última linha de uma seleção de várias começa na margem */
        } else if (tec_k && nl) x = margem_x >= 0 ? margem_x : jx + 4;   /* ponta logo depois da quebra: coluna 0 */
        else return 0;
    }
    *hx = x; *hy = yb;
    /* as pontas da seleção inteira (alças e barra) */
    if (tec_k) { p0x = anc_x; p0y = anc_y; p1x = x; p1y = yb; } else { p0x = x; p0y = yb; p1x = anc_x; p1y = anc_y; }
    p0h = p1h = alt_linha;
    ex = *hx; ey = *hy - alt_linha / 2.0; return 1;
}
/* o dedo (com o deslocamento da alça) está em (tx, ty): manda só a diferença em Shift+setas e confere na tela.
   Andar na horizontal não pode trocar de linha (passar do fim da linha joga a ponta para a próxima e o ↑ seguinte
   voltaria ao começo: vai-e-volta): se trocou, desfaz e trava aquele sentido até o dedo voltar ou mudar de linha. */
static int tec_move(int tx, int ty, int k) {
    long t = agora_ms(); if (t - tec_t < 45) return 0;
    if (bloq_v && abs(ty - ty_bloq) > alt_linha / 2) bloq_v = 0;
    int dl = bloq_v ? 0 : (int)lround((ty - ey) / alt_linha), env = 0, hor = 0;
    double ex0 = ex, ey0 = ey;
    if (dl) { int n = abs(dl) > 2 ? 2 : abs(dl); bloq = 0; teclas(XK_Shift_L, 0, dl > 0 ? XK_Down : XK_Up, n); ey += (dl > 0 ? n : -n) * alt_linha; env = 1; }
    else {
        double dc = (tx - ex) / larg_letra; int n = (int)(fabs(dc) + 0.5), dir = dc > 0 ? 1 : -1;   /* o limite de letra mais perto */
        if (n && dir == -bloq) bloq = 0;                 /* o dedo voltou: destrava */
        if (n && dir != bloq) { if (n > 4) n = 4; teclas(XK_Shift_L, 0, dir > 0 ? XK_Right : XK_Left, n); ex += dir * n * larg_letra; env = 1; hor = dir; }
    }
    if (!env) return 0;
    tec_t = t;
    barreira(); med_t = agora_ms();   /* confere a ponta real a cada envio (app em dia + tela parada) */
    int hx, hy;
    int med = tec_mede(&hx, &hy);
    fprintf(stderr, "brisa-texto: tec %s%d alvo %d,%d → ponta %s %.0f,%.0f (antes %.0f,%.0f) sel %d,%d–%d,%d\n", dl ? "lin" : "col",
            dl ? dl : hor, tx, ty, med ? "medida" : "estimada", ex, ey, ex0, ey0, p0x, p0y, p1x, p1y);
    if (!med) return 1;                          /* sem realce (seleção vazia): segue pela estimativa */
    if (dl && fabs(ey - ey0) < 1) { bloq_v = 1; ty_bloq = ty; }   /* ↑/↓ não andou (primeira/última linha) */
    if (hor && fabs(ey - ey0) > alt_linha / 2.0) {   /* trocou de linha: volta uma a uma até a linha de antes */
        for (int i = 0; i < 6 && fabs(ey - ey0) > alt_linha / 2.0; i++) {
            teclas(XK_Shift_L, 0, hor > 0 ? XK_Left : XK_Right, 1); barreira();
            if (!tec_mede(&hx, &hy)) break;
        }
        bloq = hor; fprintf(stderr, "brisa-texto: fim da linha (%+d)\n", hor);
    } else if (hor && fabs(ex - ex0) < 1 && fabs(ey - ey0) < 1) bloq = hor;   /* não andou: começo/fim do texto */
    (void)k;
    return 1;
}
static void executa(int acao) {
    int term = terminal;
    if (acao == A_TUDO || acao == A_PALAVRA) {   /* Ctrl+A / toque duplo e as alças vão para as pontas (o toque continua preso) */
        esconde_alcas(); fecha_barra(); usleep(60000); com_palavra = 0;
        if (acao == A_TUDO) tecla(XK_Control_L, XK_a); else clique(1, ox, oy, 2);
        ja_tudo = acao == A_TUDO;
        usleep(150000);
        if (acao == A_PALAVRA) { entra_selecao(ox, oy, ox + 24, oy, mapa_ok == 1); return; }
        entra_selecao(jx + 8, jy + 8, jx + jw - 8, jy + jh - 30, mapa_ok == 1);
        return;
    }
    termina_selecao();   /* solta o toque antes das teclas */
    usleep(60000);       /* o foco volta ao app antes das teclas */
    switch (acao) {
    case A_COPIAR:
        if (term) { if (XGetSelectionOwner(d, XA_PRIMARY) != None) { if (XGetSelectionOwner(d, XA_PRIMARY) != w) busca(XA_PRIMARY); hist_poe(texto, ntexto); mostra_aviso(_("Copiado")); } }   /* já está copiado */
        else tecla(XK_Control_L, XK_c);   /* o aviso sai quando a CLIPBOARD mudar de dono */
        break;
    case A_RECORTAR: tecla(XK_Control_L, XK_x); break;
    case A_COLAR: tecla(XK_Shift_L, XK_Insert); break;
    case A_MAIS: clique(3, ox, oy, 1); break;
    }
}
/* ---------------- modos de linha de comando (compatíveis com o area-transf) ---------------- */
static int modo_mostra(void) {
    Atom tipo; int fmt; unsigned long n, resto; unsigned char *dados = NULL;
    if (XGetWindowProperty(d, raiz, TEXTO_ATOM, 0, MAXTEXTO / 4, False, AnyPropertyType, &tipo, &fmt, &n, &resto, &dados) == Success && dados) { fwrite(dados, 1, n, stdout); XFree(dados); }
    return 0;
}
static int modo_historico(void) {   /* teste: pede ao daemon e escreve um texto por linha (\n → "\\n") */
    Window dono = XGetSelectionOwner(d, GERENTE); if (dono == None) return 1;
    w = XCreateSimpleWindow(d, raiz, -10, -10, 1, 1, 0, 0, 0);
    XConvertSelection(d, GERENTE, HIST_ATOM, PROP, w, CurrentTime); XFlush(d);
    XEvent e;
    for (int i = 0; i < 200; i++) {
        if (XCheckTypedWindowEvent(d, w, SelectionNotify, &e)) {
            if (e.xselection.property == None) return 1;
            Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
            if (XGetWindowProperty(d, w, PROP, 0, 1 << 22, True, AnyPropertyType, &tipo, &fmt, &n, &resto, &v) != Success || !v) return 1;
            for (unsigned long k = 0; k < n; k++) {
                if (v[k] == 0x1e) putchar('\n'); else if (v[k] == 0x1f) putchar('\t'); else if (v[k] == '\n') fputs("\\n", stdout); else putchar(v[k]);
            }
            putchar('\n'); XFree(v); return 0;
        }
        usleep(10000);
    }
    return 1;
}
static int modo_copia(int secreto) {
    size_t cap = 4096, n = 0; unsigned char *t = malloc(cap); int ch;
    while ((ch = getchar()) != EOF && n < MAXTEXTO) { if (n + 1 >= cap) t = realloc(t, cap *= 2); t[n++] = ch; }
    while (n && t[n - 1] == '\n') n--;
    XChangeProperty(d, raiz, TEXTO_ATOM, UTF8, 8, PropModeReplace, t, n);
    Window dono = XGetSelectionOwner(d, GERENTE);
    if (dono != None) {   /* o daemon assume (sem precisar deste processo ficar vivo) */
        XEvent e; memset(&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = dono; e.xclient.format = 32; e.xclient.message_type = COPIA_MSG;
        e.xclient.data.l[0] = secreto;
        XSendEvent(d, dono, False, NoEventMask, &e); XFlush(d); return 0;
    }
    /* sem daemon: segura a seleção por até 5 s (como o antigo) */
    texto = t; ntexto = n; w = XCreateSimpleWindow(d, raiz, -10, -10, 1, 1, 0, 0, 0); assume(); XFlush(d);
    long ini = agora_ms(); XEvent e;
    while (agora_ms() - ini < 5000) {
        while (XPending(d)) { XNextEvent(d, &e); if (e.type == SelectionRequest) atende(&e.xselectionrequest); }
        usleep(20000);
    }
    return 0;
}


/* há outro aviso de dono novo do PRIMARY na fila? (o predicado nunca tira nada da fila) */
static int ev_fx, ev_tem;
static Bool tem_outro_primary(Display *dp, XEvent *e, XPointer a) {
    (void)dp; (void)a;
    if (e->type == ev_fx + XFixesSelectionNotify) {
        XFixesSelectionNotifyEvent *n = (XFixesSelectionNotifyEvent *)e;
        if (n->selection == XA_PRIMARY && n->owner != None && n->owner != w) ev_tem = 1;
    }
    return False;
}
static void xt_mov(int x, int y) { XTestFakeMotionEvent(d, scr, x, y, 0); }
static void xt_bot(int b, int apertado) { XTestFakeButtonEvent(d, b, apertado ? True : False, 0); }
static void xt_shift(int apertado) { KeyCode k = XKeysymToKeycode(d, XK_Shift_L); if (k) XTestFakeKeyEvent(d, k, apertado ? True : False, 0); }

int main(int argc, char **argv) {
    if (!(d = XOpenDisplay(NULL))) return 1;
    scr = DefaultScreen(d); raiz = RootWindow(d, scr);
    CLIPBOARD = XInternAtom(d, "CLIPBOARD", False); UTF8 = XInternAtom(d, "UTF8_STRING", False);
    TARGETS = XInternAtom(d, "TARGETS", False); PROP = XInternAtom(d, "_AREA_TRANSF", False);
    TEXTO_ATOM = XInternAtom(d, "_ESTACAO_AREA_TRANSF", False); GERENTE = XInternAtom(d, "_BRISA_TEXTO", False);
    COPIA_MSG = XInternAtom(d, "_BRISA_TEXTO_COPIA", False); LE_ATOM = XInternAtom(d, "_BRISA_TEXTO_LE", False);
    TOQUE_ATOM = XInternAtom(d, "_BRISA_TEXTO_TOQUE", False); REABRE_MSG = XInternAtom(d, "_BRISA_TEXTO_REABRE", False);
    BOTOES_ATOM = XInternAtom(d, "_BRISA_TEXTO_BOTOES", False);
    GER_ATOM = XInternAtom(d, "_BRISA_TEXTO_GERACAO", False);
    HIST_ATOM = XInternAtom(d, "_BRISA_TEXTO_HIST", False); HIST_ESCOLHE = XInternAtom(d, "_BRISA_TEXTO_HIST_ESCOLHE", False);
    HIST_APAGA = XInternAtom(d, "_BRISA_TEXTO_HIST_APAGA", False); HIST_LIMPA = XInternAtom(d, "_BRISA_TEXTO_HIST_LIMPA", False);
    if (argc > 1 && !strcmp(argv[1], "--mostra")) return modo_mostra();
    if (argc > 1 && !strcmp(argv[1], "--copia")) return modo_copia(argc > 2 && !strcmp(argv[2], "--secreto"));
    if (argc > 1 && !strcmp(argv[1], "--historico")) return modo_historico();
    if (XGetSelectionOwner(d, GERENTE) != None) { fprintf(stderr, "brisa-texto: já está rodando\n"); return 0; }
    XSetErrorHandler(erro_x);   /* janela que fechou no meio (foco, atributos): não derruba o daemon */
    int fx, fe; if (!XFixesQueryExtension(d, &fx, &fe)) { fprintf(stderr, "brisa-texto: sem XFixes\n"); return 1; }
    int tx, te_, tma, tmi; int tem_xtest = XTestQueryExtension(d, &tx, &te_, &tma, &tmi);
    w = XCreateSimpleWindow(d, raiz, -10, -10, 1, 1, 0, 0, 0);
    XSetSelectionOwner(d, GERENTE, w, CurrentTime);
    XFixesSelectSelectionInput(d, raiz, XA_PRIMARY, XFixesSetSelectionOwnerNotifyMask | XFixesSelectionClientCloseNotifyMask | XFixesSelectionWindowDestroyNotifyMask);
    XFixesSelectSelectionInput(d, raiz, CLIPBOARD, XFixesSetSelectionOwnerNotifyMask | XFixesSelectionClientCloseNotifyMask | XFixesSelectionWindowDestroyNotifyMask);
    signal(SIGHUP, hup); signal(SIGPIPE, SIG_IGN);
    idioma_inicia("brisa-texto");
    int ligado = 1, tocando = 0, disparou = 0, cancelado = 0, arrastou = 0, x0 = 0, y0 = 0, x = 0, y = 0, aperto = -1;
    int fxr = 0, fyr = 0;                       /* ponto bruto do disparo */
    int empurra = 0, alc_pend = 0, lupa_pend = 0;                            /* 2.4: quadros que faltam para soltar o Shift do arrasto (GTK 2) */
    int px = 0, py = 0, nativo = 0, term = 0, txt = 0;   /* ponto (tela) e tipo do app no disparo */
    int modo = 0, alc = 0, ofx = 0, ofy = 0, tpx = 0, tpy = 0, sx = 0, sy = 0;   /* toque preso: 1 barra, 2 alça, 3 repasse */
    long t0 = 0, t_soltou = 0;
    for (;;) {
        if (reler) { reler = 0; ligado = conf_le_int("clique_longo", 1); }
        if (fd_toque < 0 && tem_xtest) fd_toque = abre_touch();
        while (XPending(d)) {
            XEvent e; XNextEvent(d, &e);
            if (e.type == fx + XFixesSelectionNotify) {
                XFixesSelectionNotifyEvent *n = (XFixesSelectionNotifyEvent *)&e;
                if (n->owner == w) continue;
                /* dono sumiu: só assume se o app FECHOU (janela destruída / cliente saiu) e o dono continua vago. Seleção
                   apenas desmarcada não: o aviso chega atrasado e assumir aí roubava o PRIMARY que o app já tinha
                   pego de novo — e o GTK 2, ao perder o PRIMARY, DESMARCA a seleção (era o "pula"/"some" do 2.1). */
                if (n->owner == None) {
                    if (texto && n->subtype != XFixesSetSelectionOwnerNotify && XGetSelectionOwner(d, n->selection) == None)
                        XSetSelectionOwner(d, n->selection, w, CurrentTime);
                    continue;
                }
                /* 2.4 (25/12): PRIMARY só pelo ÚLTIMO aviso da fila. O GTK reafirma o PRIMARY a cada mudança da seleção:
                   refazer a seleção por teclado (alça por teclado: Shift+→ × nº de letras) gerava dezenas de avisos e uma
                   busca (ida e volta ao app) para cada um; o daemon ficava ~0,5 s sem ler o toque e o arrasto da alça só
                   andava depois de soltar. A CLIPBOARD não: cada Copiar entra no histórico. */
                if (n->selection == XA_PRIMARY) {
                    XEvent tmp; ev_fx = fx; ev_tem = 0; XCheckIfEvent(d, &tmp, tem_outro_primary, NULL);
                    if (ev_tem) continue;
                }
                if (busca(n->selection)) {
                    XSetSelectionOwner(d, n->selection == XA_PRIMARY ? CLIPBOARD : XA_PRIMARY, w, CurrentTime);
                    if (n->selection == CLIPBOARD) { hist_poe(texto, ntexto); mostra_aviso(_("Copiado")); }   /* Copiar/Recortar de qualquer app */
                }
            } else if (e.type == SelectionRequest) atende(&e.xselectionrequest);
            else if (e.type == ClientMessage && e.xclient.message_type == COPIA_MSG) {   /* est_copia_dp / --copia */
                Atom tipo; int fmt; unsigned long n, resto; unsigned char *dados = NULL;
                if (XGetWindowProperty(d, raiz, TEXTO_ATOM, 0, MAXTEXTO / 4, False, AnyPropertyType, &tipo, &fmt, &n, &resto, &dados) == Success && dados) {
                    if (getenv("BRISA_TEXTO_DEBUG"))   /* (22/12, C7) diagnóstico: o que cada pedido de cópia leu da raiz */
                        fprintf(stderr, "%ld copia: %lu bytes «%.24s» secreto=%ld hist=%d\n", agora_ms(), n, n < 70000 ? (char *)dados : "(grande)", e.xclient.data.l[0], nhist);
                    if (n) { if (texto) { memset(texto, 0, ntexto); free(texto); } texto = malloc(n + 1); memcpy(texto, dados, n); texto[n] = 0; ntexto = n; assume(); mostra_aviso(_("Copiado"));
                             if (e.xclient.data.l[0] == 1) XChangeProperty(d, raiz, TEXTO_ATOM, UTF8, 8, PropModeReplace, (unsigned char *)"", 0);   /* secreto: nem na raiz */
                             else hist_poe(texto, ntexto); }
                    else if (e.xclient.data.l[0] == 1) {   /* secreto vazio (21/12, C16): o Senhas limpando a senha copiada */
                        if (texto) { memset(texto, 0, ntexto); free(texto); texto = NULL; ntexto = 0; }
                        if (XGetSelectionOwner(d, CLIPBOARD) == w) XSetSelectionOwner(d, CLIPBOARD, None, CurrentTime);
                        if (XGetSelectionOwner(d, XA_PRIMARY) == w) XSetSelectionOwner(d, XA_PRIMARY, None, CurrentTime);
                    }
                    XFree(dados);
                }
            } else if (e.type == ClientMessage && (e.xclient.message_type == HIST_ESCOLHE || e.xclient.message_type == HIST_APAGA || e.xclient.message_type == HIST_LIMPA)) {
                hist_mensagem(&e.xclient);
                if (e.xclient.message_type == HIST_ESCOLHE) mostra_aviso(_("Copiado"));
            } else if (e.type == ClientMessage && e.xclient.message_type == REABRE_MSG) {   /* brisa-texto-teste: trocar o toque */
                if (sel_ativa || aberta) termina_selecao();
                if (fd_toque >= 0) { close(fd_toque); fd_toque = -1; }
                tocando = disparou = 0; mapa_ok = -1; esconde_anel();
                fd_toque = abre_touch();   /* já (senão o poll dormia só no X e o toque ficava sem dono) */
            } else if (e.type == Expose && (e.xany.window == alca[0] || e.xany.window == alca[1])) desenha_alca(e.xany.window);
            else if (aberta && e.xany.window == barra) {   /* (sem o toque preso: a barra recebe o toque pelo X) */
                if (e.type == Expose) desenha_barra(-1);
                else if (e.type == ButtonPress) { aperto = zona_em(e.xbutton.x, e.xbutton.y); desenha_barra(aperto); }
                else if (e.type == ButtonRelease) {
                    int b = zona_em(e.xbutton.x, e.xbutton.y);
                    if (b >= 0 && b == aperto) executa(acoes[b]); else termina_selecao();   /* toque fora: fecha */
                    aperto = -1;
                }
            } else if (aberta && !presa && e.type == ButtonRelease) termina_selecao();   /* toque fora (ponteiro preso na barra) */
        }
        /* sem o toque preso: depois que o dedo sobe a barra pega o ponteiro (toque fora = fecha) */
        if (aberta && !presa && !pegou && !tocando)
            pegou = XGrabPointer(d, barra, False, ButtonPressMask | ButtonReleaseMask, GrabModeAsync, GrabModeAsync, None, None, CurrentTime) == GrabSuccess;
        /* prazo do poll: nenhum em repouso */
        int espera = -1; long t = agora_ms();
        if (tocando && !disparou && !cancelado && ligado && !aberta && !presa) { long r = ESPERA_MS - (t - t0); espera = r > 0 ? (int)r : 0; }
        if (aviso_ate) { long r = aviso_ate - t; if (r <= 0) { fecha_aviso(); } else if (espera < 0 || r < espera) espera = (int)r; }
        if (sel_ate && !tocando) { long r = sel_ate - t; if (r <= 0) termina_selecao(); else if (espera < 0 || r < espera) espera = (int)r; }
        /* 22/12 (C7 do copiados-teste): o histórico mudou → _BRISA_TEXTO_GERACAO na raiz. O painel "copiados" relia a lista
           no PropertyNotify do _ESTACAO_AREA_TRANSF, que o app que copia grava ANTES de este daemon ler a mensagem: com o
           daemon ocupado (texto grande, tablet lento) o painel pegava a lista velha e não era avisado de novo */
        { static long pub = -1; if (hist_ger != pub) { pub = hist_ger; long g = hist_ger; XChangeProperty(d, raiz, GER_ATOM, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&g, 1); } }
        XFlush(d);
        struct pollfd pf[2] = {{ConnectionNumber(d), POLLIN, 0}, {fd_toque, POLLIN, 0}};
        if (presa && tocando && (espera < 0 || espera > 1500)) espera = 1500;
        if (fd_toque < 0 && tem_xtest && (espera < 0 || espera > 3000)) espera = 3000;   /* sem toque aberto: tenta de novo */   /* toque preso: confere se ainda está apertado */
        int n = poll(pf, fd_toque >= 0 ? 2 : 1, espera);
        if (reler) continue;
        int falso = 0;   /* 1,5 s sem nada com o dedo "na tela": se o dispositivo diz solto, o soltar se perdeu */
        if (n == 0 && presa && tocando && fd_toque >= 0) {
            unsigned long kb[KEY_MAX / (8 * sizeof(long)) + 1]; memset(kb, 0, sizeof kb);
            if (ioctl(fd_toque, EVIOCGKEY(sizeof kb), kb) >= 0 && !((kb[BTN_TOUCH / (8 * sizeof(long))] >> (BTN_TOUCH % (8 * sizeof(long)))) & 1)) {
                falso = 1; fprintf(stderr, "brisa-texto: soltar perdido, recuperado\n");
            }
        }
        if (n == 0 && tocando && !disparou && !cancelado && ligado && !aberta && !presa && agora_ms() - t0 >= ESPERA_MS) {   /* segurou parado */
            disparou = 1; arrastou = 0; fxr = x; fyr = y;
            char cl[64]; classe_sob_ponteiro(cl, sizeof cl, &px, &py);
            if (cl[0] && na_lista(cl, IGNORADOS)) { cancelado = 1; disparou = 0; continue; }   /* jogo com toque próprio */
            nativo = !cl[0] || na_lista(cl, NATIVOS); term = na_lista(cl, TERMINAIS); txt = term || na_lista(cl, TEXTO_APPS);
            if (!nativo) { captura_base(); mostra_anel(px, py); }   /* a "foto" de antes vem antes do anel */
            else { XTestFakeButtonEvent(d, 3, True, 0); XTestFakeButtonEvent(d, 3, False, 0); XFlush(d); }   /* nossos apps: na hora */
            continue;
        }
        struct input_event ev[32]; ssize_t r;
        if (falso) { memset(&ev[0], 0, 2 * sizeof ev[0]); ev[0].type = EV_KEY; ev[0].code = BTN_TOUCH; ev[0].value = 0; ev[1].type = EV_SYN; ev[1].code = SYN_REPORT; r = 2 * sizeof ev[0]; }
        else {
            if (fd_toque < 0 || n <= 0 || !(pf[1].revents & (POLLIN | POLLERR | POLLHUP))) continue;
            if (pf[1].revents & (POLLERR | POLLHUP)) { fprintf(stderr, "brisa-texto: toque sumiu (%x)\n", pf[1].revents); if (presa) termina_selecao(); close(fd_toque); fd_toque = -1; continue; }
            r = read(fd_toque, ev, sizeof ev);
            if (r <= 0) { if (r == 0 || errno == ENODEV) { fprintf(stderr, "brisa-texto: toque fechou\n"); if (presa) termina_selecao(); close(fd_toque); fd_toque = -1; } continue; }
        }
        static int desceu, subiu;
        for (int k = 0; k < (int)(r / sizeof ev[0]); k++) {
            struct input_event *v = &ev[k];
            if (v->type == EV_ABS && v->code == ABS_X) x = v->value;
            else if (v->type == EV_ABS && v->code == ABS_Y) y = v->value;
            else if (v->type == EV_KEY && v->code == BTN_TOUCH) { if (v->value) desceu = 1; else subiu = 1; }
            if (v->type == EV_SYN && v->code == SYN_DROPPED) {   /* fila cheia: relê o estado do dispositivo */
                unsigned long kb[KEY_MAX / (8 * sizeof(long)) + 1]; memset(kb, 0, sizeof kb);
                struct input_absinfo ai;
                if (!ioctl(fd_toque, EVIOCGABS(ABS_X), &ai)) x = ai.value;
                if (!ioctl(fd_toque, EVIOCGABS(ABS_Y), &ai)) y = ai.value;
                if (ioctl(fd_toque, EVIOCGKEY(sizeof kb), kb) >= 0) {
                    int no = (kb[BTN_TOUCH / (8 * sizeof(long))] >> (BTN_TOUCH % (8 * sizeof(long)))) & 1;
                    if (no && !tocando) desceu = 1; else if (!no && tocando) subiu = 1;
                }
                fprintf(stderr, "brisa-texto: SYN_DROPPED (toque %s)\n", subiu ? "solto" : "apertado");
                while (k + 1 < (int)(r / sizeof ev[0]) && !(ev[k + 1].type == EV_SYN && ev[k + 1].code == SYN_REPORT)) k++;   /* até o próximo quadro */
                v = &ev[k]; (void)v;
            } else if (v->type != EV_SYN || v->code != SYN_REPORT) continue;
            /* ---- um quadro do toque ---- */
            if (presa) {   /* alças na tela: o toque é nosso */
                if (desceu) {
                    tocando = 1; mapeia(x, y, &sx, &sy); sel_ate = agora_ms() + SEL_MS;
                    int m = -1;
                    if (aberta && sx >= bx && sx < bx + bw && sy >= by && sy < by + bh) { modo = 1; aperto = zona_em(sx - bx, sy - by); desenha_barra(aperto); }
                    else {
                        long d0 = (long)(sx - p0x) * (sx - p0x) + (long)(sy - p0y - 15) * (sy - p0y - 15);
                        long d1 = (long)(sx - p1x) * (sx - p1x) + (long)(sy - p1y - 15) * (sy - p1y - 15);
                        if (d0 <= 40 * 40 || d1 <= 40 * 40) m = d1 < d0 ? 1 : 0;
                        if (m >= 0) {   /* arrastar a alça m: o app estende a seleção */
                            modo = 2; alc = m; fecha_barra(); ja_tudo = 0;
                            int hx = m ? p1x : p0x, hy = m ? p1y : p0y, hh = m ? p1h : p0h;
                            ofx = hx - sx; ofy = hy - hh / 2 - 1 - sy;   /* o ponto do texto fica acima da alça */
                            tpx = sx + ofx; tpy = sy + ofy;
                            tec_arr = 0;
                            if (sel_teclas && !sel_term) tec_pega(m);   /* 2.2: editores GTK, por teclado */
                            if (tec_arr) {   /* por teclado: o realce do app é o retorno; nada se mexe por cima do texto
                                                (janelas que andam deixam restos que a comparação de tela confundia) */
                                if (alca[m]) some(alca[m], 0);
                                XSync(d, False); usleep(80000);
                            }
                            else if (sel_term) { xt_mov(tpx, tpy); xt_bot(3, 1); }   /* xterm: botão 3 = estender */
                            else { xt_shift(1); xt_mov(tpx, tpy); xt_bot(1, 1); }   /* Shift+botão 1 = estender */
                            XFlush(d); if (!tec_arr) atualiza_lupa(tpx, tpy, 1);
                        } else {   /* fora: some tudo e o toque vai para o X ao vivo */
                            modo = 3; esconde_alcas(); fecha_barra(); sel_ativa = 0;
                            xt_mov(sx, sy); xt_bot(1, 1); XFlush(d);
                        }
                    }
                } else if (tocando) {
                    mapeia(x, y, &sx, &sy);
                    if (modo == 1) { static int ult = -2; int z = zona_em(sx - bx, sy - by) == aperto ? aperto : -1; if (z != ult) { ult = z; desenha_barra(z); } }
                    else if (modo == 2) {
                        tpx = sx + ofx; tpy = sy + ofy;
                        if (tec_arr) tec_pend = 1;   /* as teclas vão depois de ler tudo o que chegou (tec_move é lento) */
                        else alc_pend = 1;   /* 2.4: o ponteiro, a alça e a lupa vão depois de ler tudo o que chegou */
                    } else if (modo == 3) { xt_mov(sx, sy); XFlush(d); }
                }
                if (subiu) {
                    tocando = 0;
                    if (modo == 1) { int z = zona_em(sx - bx, sy - by); if (z >= 0 && z == aperto) executa(acoes[z]); else if (aberta) desenha_barra(-1); aperto = -1; }
                    else if (modo == 2) {
                        if (tec_arr) { fprintf(stderr, "brisa-texto: soltou a alça %d em %d,%d\n", alc, tpx, tpy); for (int i = 0; i < 16; i++) { tec_t = med_t = 0; if (!tec_move(tpx, tpy, alc)) break; } }   /* até chegar ao dedo */
                        else { alc_pend = 0; xt_mov(tpx, tpy); if (sel_term) xt_bot(3, 0); else { xt_bot(1, 0); xt_shift(0); } }
                        XFlush(d); esconde_lupa(); esconde_alcas(); usleep(120000);
                        int q0x = p0x, q0y = p0y, q1x = p1x, q1y = p1y; long tq = agora_ms();
                        int achou = acha_pontas();
                        if (!achou) {   /* o app não mostrou: a alça fica onde o dedo soltou */
                            p0x = q0x; p0y = q0y; p1x = q1x; p1y = q1y;
                            if (alc) { p1x = tpx; p1y = tpy + p1h / 2 + 1; } else { p0x = tpx; p0y = tpy + p0h / 2 + 1; }
                        }
                        poe_selecao(); tec_arr = 0;
                        fprintf(stderr, "brisa-texto: alça %d solta: pontas %s %d,%d–%d,%d (%ld ms)\n", alc, achou ? "medidas" : "estimadas", p0x, p0y, p1x, p1y, agora_ms() - tq);
                    } else if (modo == 3) { xt_bot(1, 0); XFlush(d); termina_selecao(); }
                    modo = 0;
                }
                desceu = subiu = 0;
                continue;
            }
            if (desceu) { tocando = 1; disparou = cancelado = arrastou = 0; x0 = x; y0 = y; t0 = agora_ms(); }
            else if (tocando) {
                if (!disparou && !cancelado && (abs(x - x0) > TOLERANCIA || abs(y - y0) > TOLERANCIA)) cancelado = 1;   /* arrastou antes: não é toque longo */
                if (disparou && !nativo && ligado) {
                    if (!arrastou && (abs(x - fxr) > TOLERANCIA / 2 || abs(y - fyr) > TOLERANCIA / 2)) {
                        arrastou = 1; esconde_anel();
                        /* 2.4 (25/12): o GTK 2 só seleciona arrastando o PRIMEIRO toque da vida da janela. Ele imita o
                           PointerMotionHint no próprio cliente (gdkwindow.c: depois de um movimento "hint" descarta os
                           seguintes até o estado do ponteiro ou o botão mudarem) e, no toque, o X manda o movimento com
                           Button1 ANTES do aperto: no aperto nada muda (botão 1 de novo, Button1 já no estado) e todo o
                           arrasto é descartado — o cursor fica onde o dedo desceu. Um Shift apertado por alguns quadros
                           muda o estado do ponteiro no próximo movimento: o GTK volta a entregar e o arrasto seleciona. */
                        if (txt && !term) { xt_shift(1); XSync(d, False); empurra = 6; }
                    } else if (empurra > 0 && --empurra == 0) { xt_shift(0); XFlush(d); }
                    if (arrastou) lupa_pend = 1;   /* o app seleciona arrastando; a lupa (depois de ler a fila) mostra o que está sob o dedo */
                }
            }
            if (subiu) {
                tocando = 0; t_soltou = agora_ms();
                if (empurra > 0) { empurra = 0; xt_shift(0); XFlush(d); }
                if (disparou && !nativo && ligado) {   /* soltou depois do toque longo: palavra (sem arrasto), alças e barra */
                    esconde_anel(); esconde_lupa();
                    botoes_soltos(300);
                    int qx, qy; char cl[64]; classe_sob_ponteiro(cl, sizeof cl, &qx, &qy);
                    int ok = confere_mapa(fd_toque, x, y);
                    sel_term = term; sel_teclas = !term && na_lista(cl, TECLAS_APPS);
                    if (!arrastou && !txt) {   /* app que não é de texto: só a barra (com "Selecionar palavra") */
                        com_palavra = 1; sel_ativa = 1; ox = px; oy = py; abre_barra(px, py - 30, py + 34, term); sel_ate = agora_ms() + SEL_MS;
                    } else {
                        com_palavra = 0;
                        int marcou = 0;
                        if (!arrastou && sel_teclas) {   /* 2.2: palavra por teclado (editores GTK) */
                            marcou = palavra_teclado(px, py);
                            if (!marcou) { sel_teclas = 0; usleep(300000); }   /* não realçou: toque duplo, como no 2.1 */
                        }
                        if (!arrastou && !marcou) {   /* palavra: toque duplo no ponto ("antes" de novo: sem o anel) */
                            /* longe do soltar do dedo: o xterm conta o intervalo desde o último clique e virava
                               clique TRIPLO (linha inteira) */
                            long falta = 450 - (agora_ms() - t_soltou); if (falta > 0) usleep(falta * 1000);
                            XSync(d, False); captura_base(); clique(1, px, py, 2); usleep(150000);
                        }
                        else if (arrastou) usleep(60000);
                        entra_selecao(px, py, arrastou ? qx : px + 24, arrastou ? qy : py, ok);
                        if (sel_teclas) mede_letras();
                        fprintf(stderr, "brisa-texto: seleção na tela %ld ms depois de soltar (%s)\n", agora_ms() - t_soltou, arrastou ? "arrasto" : marcou ? "palavra por teclado" : "toque duplo");
                    }
                }
                disparou = 0;
            }
            desceu = subiu = 0;
        }
        /* arrasto por teclado: só com a fila do toque vazia (medir na tela leva dezenas de ms; senão a fila do
           evdev enchia, o "soltou" se perdia e a alça ficava presa) */
        /* 2.4 (25/12): alça do xterm/NetSurf e lupa do arrasto também só com a fila vazia. Antes cada quadro do toque
           (~60/s) fazia XGetImage + cairo da lupa (dezenas de ms no A13): o daemon ficava 1–2 s atrás do dedo e o
           "soltou" chegava tarde (X2: alças e barra só apareciam depois que o teste já tinha olhado) */
        if ((alc_pend || lupa_pend) && fd_toque >= 0) {
            struct pollfd q = {fd_toque, POLLIN, 0};
            if (poll(&q, 1, 0) == 0) {
                if (alc_pend && presa && modo == 2 && tocando && !tec_arr) {
                    xt_mov(tpx, tpy); move_alca(alc, tpx, tpy + (alc ? p1h : p0h) / 2 + 1); atualiza_lupa(tpx, tpy, 0);
                }
                if (lupa_pend && tocando && disparou && arrastou && !presa) {
                    Window rr, ff; int qx, qy, wx, wy; unsigned mm;
                    if (XQueryPointer(d, raiz, &rr, &ff, &qx, &qy, &wx, &wy, &mm)) atualiza_lupa(qx, qy, 0);
                }
                alc_pend = lupa_pend = 0;
            }
        }
        if (tec_pend && presa && modo == 2 && tocando && tec_arr) {
            struct pollfd q = {fd_toque, POLLIN, 0};
            if (poll(&q, 1, 0) == 0) { tec_pend = 0; tec_move(tpx, tpy, alc); }
        } else tec_pend = 0;
    }
}
