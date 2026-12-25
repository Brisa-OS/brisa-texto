/*
 * copiados — painel do histórico do copiar/colar (C13 do docs/28, 21/12/2026; brisa-texto 2.3).
 *   - mostra os últimos 10 textos copiados (o mais novo em cima), com "há 2 min" e o texto atual marcado;
 *   - tocar num texto → ele volta a ser o que o Colar cola (aviso "Copiado") e o painel fecha;
 *   - lixeira em cada texto e "Limpar tudo" (com confirmação). Apagar o texto atual esvazia a área de transferência.
 * O histórico mora SÓ na memória do brisa-texto (nunca no disco): este painel só pede a lista e manda as escolhas
 * (seleção _BRISA_TEXTO, alvo _BRISA_TEXTO_HIST; ClientMessages _BRISA_TEXTO_HIST_*; ver brisa-texto.c).
 * Leveza: sem temporizador; acorda só com evento do X (PropertyNotify da raiz quando alguém copia → relê).
 * Teste: COPIADOS_ESTADO=<arquivo> (estado + zonas), COPIADOS_FICA=1 (não fecha ao escolher). Ver copiados-teste.c.
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#include <signal.h>
#include <sys/select.h>
#include <time.h>
#include "estacao.h"
#include "idioma.h"
#include "texto-util.h"

static Display *d; static Window win; static int W = 800, H = 451, scr;
static cairo_surface_t *sup; static cairo_t *cr;
static volatile sig_atomic_t sair;
static Atom GERENTE, HIST, ESCOLHE, APAGA, LIMPA, PROP, UTF8, ATUAL, GERACAO;

enum { Z_LIMPAR = 1, Z_SIM, Z_NAO, Z_LISTA = 90, Z_ITEM = 100, Z_LIXO = 200 };
#define MAXH 10
static char *txt[MAXH]; static long idade[MAXH]; static int n, sem_daemon; static long ger = -1;
static char *atual; static double rol; static int dlg, fica, escolhido = -1;

static void zera_lista(void) {
    for (int i = 0; i < n; i++) { memset(txt[i], 0, strlen(txt[i])); free(txt[i]); txt[i] = NULL; }
    n = 0;
}
/* pede a lista ao brisa-texto (até ~1 s) */
static void carrega(void) {
    zera_lista(); sem_daemon = 0;
    Window dono = XGetSelectionOwner(d, GERENTE);
    if (dono == None) { sem_daemon = 1; return; }
    XConvertSelection(d, GERENTE, HIST, PROP, win, CurrentTime); XFlush(d);
    XEvent e; int ok = 0;
    for (int i = 0; i < 100 && !ok; i++) {
        if (XCheckTypedWindowEvent(d, win, SelectionNotify, &e)) { ok = 1; break; }
        usleep(10000);
    }
    if (!ok || e.xselection.property == None) { sem_daemon = 1; return; }
    Atom tipo; int fmt; unsigned long nb, resto; unsigned char *v = NULL;
    if (XGetWindowProperty(d, win, PROP, 0, 1 << 22, True, AnyPropertyType, &tipo, &fmt, &nb, &resto, &v) != Success || !v) { sem_daemon = 1; return; }
    char *s = (char *)v, *fim = s + nb;
    if (*s == 'G') ger = atol(s + 1);
    char *p = memchr(s, 0x1e, nb);
    while (p && p < fim && n < MAXH) {
        p++; char *sep = memchr(p, 0x1f, fim - p); if (!sep) break;
        idade[n] = atol(p);
        char *t = sep + 1, *prox = memchr(t, 0x1e, fim - t); if (!prox) prox = fim;
        txt[n] = strndup(t, prox - t); n++;
        p = prox < fim ? prox : NULL;
    }
    memset(v, 0, nb); XFree(v);
    /* texto atual (para marcar "em uso") */
    free(atual); atual = NULL;
    unsigned char *a = NULL;
    if (XGetWindowProperty(d, DefaultRootWindow(d), ATUAL, 0, 1 << 22, False, AnyPropertyType, &tipo, &fmt, &nb, &resto, &a) == Success && a) {
        atual = strndup((char *)a, nb); XFree(a);
    }
}
static void manda(Atom tipo, int i) {
    Window dono = XGetSelectionOwner(d, GERENTE); if (dono == None) return;
    XEvent e; memset(&e, 0, sizeof e);
    e.xclient.type = ClientMessage; e.xclient.window = dono; e.xclient.format = 32; e.xclient.message_type = tipo;
    e.xclient.data.l[0] = i; e.xclient.data.l[1] = ger;
    XSendEvent(d, dono, False, NoEventMask, &e); XSync(d, False);
}

/* ---------------------------------------------------------------- desenho */
static void quando(long s, char *o, size_t k) {
    if (s < 60) snprintf(o, k, "%s", _("agora"));
    else if (s < 3600) snprintf(o, k, _("há %ld min"), s / 60);
    else if (s < 86400) snprintf(o, k, _("há %ld h"), s / 3600);
    else snprintf(o, k, _n("há %ld dia", "há %ld dias", s / 86400), s / 86400);
}
/* prévia: até 2 linhas, quebras como " ⏎ ", espaços repetidos juntos */
static void previa(const char *t, char *o, size_t k) {
    size_t j = 0;
    for (const char *s = t; *s && j + 8 < k; s++) {
        if (*s == '\n') { if (j && o[j - 1] != ' ') o[j++] = ' '; memcpy(o + j, "⏎ ", 4); j += 4; continue; }
        if (*s == '\t' || *s == '\r') { if (j && o[j - 1] != ' ') o[j++] = ' '; continue; }
        if (*s == ' ' && j && o[j - 1] == ' ') continue;
        o[j++] = *s;
    }
    while (j && ((unsigned char)o[j - 1] & 0xC0) == 0x80) j--;
    if (j && ((unsigned char)o[j - 1] & 0xC0) == 0xC0) j--;
    o[j] = 0;
}
/* quebra a prévia em até 2 linhas na largura (corta a 2ª com …) */
static void duas_linhas(const char *p, double tam, double maxw, char *l1, char *l2, size_t k) {
    cairo_save(cr); cairo_select_font_face(cr, "DejaVu Sans", 0, 0); cairo_set_font_size(cr, tam * EST_FONTE);
    size_t n_ = strlen(p), corte = n_, ult_esp = 0; l1[0] = l2[0] = 0;
    char b[1024];
    for (size_t i = 0; i < n_; ) {
        size_t j = tu_prox(p, (int)i, (int)n_);
        snprintf(b, sizeof b, "%.*s", (int)j, p); cairo_text_extents_t te; cairo_text_extents(cr, b, &te);
        if (te.x_advance > maxw) { corte = ult_esp > 0 ? ult_esp : i; break; }
        if (p[i] == ' ') ult_esp = i + 1;
        i = j;
    }
    cairo_restore(cr);
    snprintf(l1, k, "%.*s", (int)corte, p);
    if (corte < n_) snprintf(l2, k, "%s", p + corte);
}
static void icone_lixeira(double cx, double cy, double s, const char *c) {
    cairo_save(cr); est_cor(cr, c, 1); cairo_set_line_width(cr, 2.2); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    double k = s / 24;
    cairo_move_to(cr, cx - 9 * k, cy - 6 * k); cairo_line_to(cr, cx + 9 * k, cy - 6 * k);
    cairo_move_to(cr, cx - 3 * k, cy - 6 * k); cairo_line_to(cr, cx - 3 * k, cy - 9 * k); cairo_line_to(cr, cx + 3 * k, cy - 9 * k); cairo_line_to(cr, cx + 3 * k, cy - 6 * k);
    cairo_move_to(cr, cx - 7 * k, cy - 6 * k); cairo_line_to(cr, cx - 6 * k, cy + 9 * k); cairo_line_to(cr, cx + 6 * k, cy + 9 * k); cairo_line_to(cr, cx + 7 * k, cy - 6 * k);
    cairo_move_to(cr, cx - 2 * k, cy - 2 * k); cairo_line_to(cr, cx - 2 * k, cy + 5 * k); cairo_move_to(cr, cx + 2 * k, cy - 2 * k); cairo_line_to(cr, cx + 2 * k, cy + 5 * k);
    cairo_stroke(cr); cairo_restore(cr);
}
static double zc0 = -1e9, zc1 = 1e9;
static void zona_l(double x, double y, double w, double h, int id) {
    double a = y > zc0 ? y : zc0, b = y + h < zc1 ? y + h : zc1;
    if (b - a >= 16) zona(x, a, w, b - a, id);
}
static void publica(void) {
    if (!tu_estado_abre("COPIADOS_ESTADO")) return;
    FILE *f = tu_est_f;
    { int ox = 0, oy = 0; Window ch; if (d) XTranslateCoordinates(d, win, DefaultRootWindow(d), 0, 0, &ox, &oy, &ch); fprintf(f, "origem=%d %d\n", ox, oy); }
    fprintf(f, "W=%d\nH=%d\nitens=%d\nsem_daemon=%d\ndialogo=%d\nrol=%.0f\ngeracao=%ld\nescolhido=%d\nteclado=0\n", W, H, n, sem_daemon, dlg, rol, ger, escolhido);
    for (int i = 0; i < n; i++) { char p[200]; previa(txt[i], p, sizeof p); fprintf(f, "item %d %s\n", i, p); }
    tu_estado_fecha();
}
/* F6 (24/12): frase que quebra em até maxl linhas, linha de base da 1ª em "base"; devolve a altura EXTRA (0 = uma linha) */
static double frase(const char *s, double x, double base, double w, double tam, int neg, int maxl, int alinh) {
    double px = tam * EST_FONTE, x0 = alinh == 1 ? x - w / 2 : x;
    return est_texto_caixa(cr, s, x0, base - px * 0.95, w, tam, neg, maxl, alinh) - est_entrelinha(tam);
}
static int linhas_de(const char *s, double w, double tam, int neg, int maxl) { char l[8][160]; return est_quebra(cr, s, w, tam, neg, l, maxl); }
static void desenha(void) {
    if (!cr) return;
    double kf = EST_FONTE > 1 ? EST_FONTE : 1;   /* F6: cartões crescem com o texto */
    if (idioma_confere() && d) est_janela_app(d, win, _("Copiados"), "copiados");
    cairo_push_group(cr); zonas_limpa(); tema_carrega(); est_fundo(cr, W, H);
    double m = 10, bh = 52, y = 8;
    est_cor(cr, T.barra, 1); cairo_rectangle(cr, 0, 0, W, bh + 16); cairo_fill(cr);
    double lw = W < 600 ? 150 : 170;
    est_cor(cr, T.barra_txt, 1);
    est_texto(cr, _("Últimos textos copiados"), m + 6, y + 22, 16, 1, 0, W - 3 * m - lw - 6);
    est_cor(cr, T.barra_txt, 0.75);
    est_texto(cr, _("Só na memória: somem ao desligar."), m + 6, y + 44, 12.5, 0, 0, W - 3 * m - lw - 6);
    if (n) { est_pilula(cr, W - m - lw, y, lw, bh, _("Limpar tudo"), T.perigo, 0, 15); zona(W - m - lw, y, lw, bh, Z_LIMPAR); }
    y = bh + 16 + 8;
    double area = H - y, ih = 92 * kf;
    double maxrol = n * ih - area + 8; if (maxrol < 0) maxrol = 0;
    if (rol > maxrol) rol = maxrol;
    if (rol < 0) rol = 0;
    cairo_save(cr); cairo_rectangle(cr, 0, y, W, area); cairo_clip(cr);
    zona(0, y, W, area, Z_LISTA); zc0 = y; zc1 = y + area;
    if (!n) {
        est_cor(cr, T.texto2, 1);
        frase(sem_daemon ? _("O serviço de copiar e colar não está rodando.") : _("Nada copiado ainda. Copie um texto em qualquer app."), W / 2.0, y + 60, W - 40, 16, 0, 3, 1);
    }
    for (int k = 0; k < n; k++) {
        double iy = y + k * ih - rol;
        if (iy + ih < y || iy > y + area) continue;
        double cw = W - 2 * m - 64;
        est_cartao(cr, m, iy, cw, ih - 8, 0);
        char p[1100], l1[600], l2[600]; previa(txt[k], p, sizeof p);
        char q[40]; quando(idade[k], q, sizeof q);
        int eh_atual = atual && !strcmp(atual, txt[k]);
        est_cor(cr, T.texto2, 1); double qw = est_rotulo(cr, q, m + cw - 14, iy + 24 * kf, 140, 12, 0, 2);
        if (eh_atual) { est_cor(cr, T.ok, 1); est_rotulo(cr, _("no Colar"), m + cw - 22 - qw, iy + 24 * kf, 140, 12, 1, 2); }
        duas_linhas(p, 15, cw - 32 - (eh_atual ? 110 : 0) - qw, l1, l2, sizeof l1);
        est_cor(cr, T.texto, 1); est_rotulo(cr, l1, m + 16, iy + 30 * kf, cw - 40 - qw - (eh_atual ? 90 : 0), 15, 0, 0);
        if (l2[0]) { est_cor(cr, T.texto2, 1); est_rotulo(cr, l2, m + 16, iy + 58 * kf, cw - 32, 15, 0, 0); }
        zona_l(m, iy, cw, ih - 8, Z_ITEM + k);
        double lx = m + cw + 8;
        est_ret(cr, lx, iy, 56, ih - 8, 14); est_cor(cr, T.lateral, 1); cairo_fill(cr); icone_lixeira(lx + 28, iy + (ih - 8) / 2, 26, T.perigo);
        zona_l(lx, iy, 56, ih - 8, Z_LIXO + k);
    }
    cairo_restore(cr);
    if (dlg) {
        cairo_rectangle(cr, 0, 0, W, H); cairo_set_source_rgba(cr, 0, 0, 0, 0.5); cairo_fill(cr);
        if (est_tlog_ok) est_tlog(cr, "⧉camada", 0, 0, 0, 0, 0, 0, 0);   /* F6: o diálogo cobre a lista (texto-apps) */
        zonas_limpa();
        double cw = W - 40 < 520 ? W - 40 : 520;
        char t[120]; snprintf(t, sizeof t, _n("Apagar %d texto do histórico?", "Apagar os %d textos do histórico?", n), n);
        const char *sub = _("A área de transferência também fica vazia.");
        double e1 = (linhas_de(t, cw - 40, 18, 1, 3) - 1) * est_entrelinha(18), e2 = (linhas_de(sub, cw - 40, 14, 0, 3) - 1) * est_entrelinha(14);
        double chh = 190 + (kf - 1) * 70 + e1 + e2, cx = (W - cw) / 2, cy = (H - chh) / 2;   /* F6: o cartão cresce com o texto */
        est_cartao(cr, cx, cy, cw, chh, 0);
        est_cor(cr, T.texto, 1); frase(t, cx + 20, cy + 42 * kf, cw - 40, 18, 1, 3, 0);
        est_cor(cr, T.texto2, 1); frase(sub, cx + 20, cy + 70 * kf + e1, cw - 40, 14, 0, 3, 0);
        double bw = (cw - 3 * 16) / 2, yb = cy + chh - 76;
        est_botao(cr, cx + 16, yb, bw, 58, _("Apagar"), T.perigo, 16); zona(cx + 16, yb, bw, 58, Z_SIM);
        est_botao(cr, cx + 32 + bw, yb, bw, 58, _("Cancelar"), T.texto2, 16); zona(cx + 32 + bw, yb, bw, 58, Z_NAO);
    }
    cairo_pop_group_to_source(cr); cairo_paint(cr); cairo_surface_flush(sup); if (d) XFlush(d);
    publica();
}

static int toque(int z) {   /* 1 = fechar o painel */
    if (dlg) {
        if (z == Z_SIM) { manda(LIMPA, 0); carrega(); }
        dlg = 0; return 0;
    }
    if (z == Z_LIMPAR) { dlg = 1; return 0; }
    if (z >= Z_ITEM && z < Z_ITEM + n) { escolhido = z - Z_ITEM; manda(ESCOLHE, escolhido); carrega(); return !fica; }
    if (z >= Z_LIXO && z < Z_LIXO + n) { manda(APAGA, z - Z_LIXO); carrega(); return 0; }
    return 0;
}

static void ao_sinal(int s) { (void)s; sair = 1; }
int main(void) {
    EST_TEXTO_RESPONSIVO = 1;   /* F6 (24/12): rótulos com limite abreviam / "…" em vez de encolher sem fim */
    if (getenv("COPIADOS_PNG")) {   /* prévia sem X (F6, 24/12): COPIADOS_TELA=0 lista | 1 confirmação | 2 vazio */
        tema_carrega(); idioma_inicia("copiados");
        if (getenv("COPIADOS_W")) W = atoi(getenv("COPIADOS_W"));
        if (getenv("COPIADOS_H")) H = atoi(getenv("COPIADOS_H"));
        sup = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H); cr = cairo_create(sup);
        int t = getenv("COPIADOS_TELA") ? atoi(getenv("COPIADOS_TELA")) : 0;
        static const char *ex[] = {"Rua das Laranjeiras, 1234, apto 56 — Bairro Jardim Botânico, Rio de Janeiro, RJ, CEP 22240-003", "https://brisa.app/ajuda", "Lembrar de comprar pão\ne leite"};
        if (t != 2) for (int i = 0; i < 3; i++) { txt[n] = strdup(ex[i]); idade[n] = 30 + i * 4000; n++; }
        if (n) atual = strdup(ex[0]);
        dlg = t == 1;
        desenha(); cairo_surface_write_to_png(sup, getenv("COPIADOS_PNG")); return 0;
    }
    if (!(d = XOpenDisplay(NULL))) { fprintf(stderr, "copiados: sem DISPLAY\n"); return 1; }
    tema_carrega();
    if (est_ja_aberto(d, "copiados")) return 0;
    idioma_inicia("copiados");
    fica = getenv("COPIADOS_FICA") && *getenv("COPIADOS_FICA") == '1';
    struct sigaction sg; memset(&sg, 0, sizeof sg); sg.sa_handler = ao_sinal; sigaction(SIGTERM, &sg, NULL); sigaction(SIGINT, &sg, NULL); sigaction(SIGHUP, &sg, NULL);
    signal(SIGCHLD, SIG_IGN);
    GERENTE = XInternAtom(d, "_BRISA_TEXTO", False); HIST = XInternAtom(d, "_BRISA_TEXTO_HIST", False);
    ESCOLHE = XInternAtom(d, "_BRISA_TEXTO_HIST_ESCOLHE", False); APAGA = XInternAtom(d, "_BRISA_TEXTO_HIST_APAGA", False);
    LIMPA = XInternAtom(d, "_BRISA_TEXTO_HIST_LIMPA", False); PROP = XInternAtom(d, "_COPIADOS", False);
    UTF8 = XInternAtom(d, "UTF8_STRING", False); ATUAL = XInternAtom(d, "_ESTACAO_AREA_TRANSF", False);
    GERACAO = XInternAtom(d, "_BRISA_TEXTO_GERACAO", False);   /* 22/12: o daemon publica quando o histórico muda */
    scr = DefaultScreen(d); W = DisplayWidth(d, scr); H = DisplayHeight(d, scr);
    win = XCreateSimpleWindow(d, RootWindow(d, scr), 0, 0, W, H, 0, 0, BlackPixel(d, scr));
    est_janela_app(d, win, _("Copiados"), "copiados");
    { long pid = getpid(); XChangeProperty(d, win, XInternAtom(d, "_NET_WM_PID", False), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&pid, 1); }
    XSelectInput(d, win, ExposureMask | ButtonPressMask | ButtonReleaseMask | ButtonMotionMask | StructureNotifyMask | KeyPressMask);
    XSelectInput(d, DefaultRootWindow(d), PropertyChangeMask);   /* alguém copiou: relê */
    XMapRaised(d, win);
    sup = cairo_xlib_surface_create(d, win, DefaultVisual(d, scr), W, H); cr = cairo_create(sup);
    carrega();
    int alvo = -1, py0 = 0, arrastou = 0; double rol0 = 0; XEvent e; EstGesto gst = {0}; int fechar = 0;
    while (!sair && !fechar) {
        while (!XPending(d) && !sair) {
            fd_set fs; FD_ZERO(&fs); FD_SET(ConnectionNumber(d), &fs);
            select(ConnectionNumber(d) + 1, &fs, NULL, NULL, NULL);
        }
        if (sair) break;
        XNextEvent(d, &e);
        if (est_pediu_fechar(&e)) break;
        if (e.type == PropertyNotify && e.xproperty.window == DefaultRootWindow(d) && (e.xproperty.atom == ATUAL || e.xproperty.atom == GERACAO)) {
            while (XCheckTypedWindowEvent(d, DefaultRootWindow(d), PropertyNotify, &e)) ;
            carrega(); desenha();
        } else if (e.type == Expose && e.xexpose.count == 0) desenha();
        else if (e.type == ConfigureNotify && (e.xconfigure.width != W || e.xconfigure.height != H)) {
            W = e.xconfigure.width; H = e.xconfigure.height; cairo_xlib_surface_set_size(sup, W, H); desenha();
        } else if (e.type == KeyPress) {
            KeySym ks = XLookupKeysym(&e.xkey, 0);
            if (ks == XK_Escape) { if (dlg) { dlg = 0; desenha(); } else break; }
        } else if (e.type == ButtonPress && (e.xbutton.button == 4 || e.xbutton.button == 5)) {
            rol += e.xbutton.button == 4 ? -60 : 60; desenha();
        } else if (e.type == ButtonPress && e.xbutton.button == 1) {
            alvo = zona_em(e.xbutton.x, e.xbutton.y); py0 = e.xbutton.y; arrastou = 0; rol0 = rol;
            est_gesto_aperta(&gst, &e.xbutton);   /* 23/12 (NO6): toque × rolagem */
            if (alvo != Z_LISTA && alvo >= 0) { est_realca(cr, sup, e.xbutton.x, e.xbutton.y); XFlush(d); }
        } else if (e.type == MotionNotify && alvo >= 0) {
            while (XCheckTypedWindowEvent(d, win, MotionNotify, &e)) ;
            est_gesto_move(&gst, e.xmotion.x, e.xmotion.y);
            int dy = e.xmotion.y - py0;
            if (!dlg && (arrastou || abs(dy) > 14)) { arrastou = 1; rol = rol0 - dy; desenha(); }
        } else if (e.type == ButtonRelease && e.xbutton.button == 1) {
            int z = zona_em(e.xbutton.x, e.xbutton.y);
            int gclique = est_gesto_clique(&gst, &e.xbutton);   /* 23/12 (NO6): item da lista só com toque curto e parado */
            if (!arrastou && alvo != -1 && (dlg || (alvo >= Z_ITEM ? gclique : z == alvo))) fechar = toque(dlg ? z : alvo);
            alvo = -1; arrastou = 0;
            if (fechar) { desenha(); usleep(250000); break; }
            desenha();
        }
    }
    zera_lista(); free(atual);
    cairo_destroy(cr); cairo_surface_destroy(sup);
    XDestroyWindow(d, win); XCloseDisplay(d);
    return 0;
}
