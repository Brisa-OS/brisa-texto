/*
 * brisa-texto-teste (19/12/2026) — teste automatizado do Selecionar (brisa-texto 2.2) NO TABLET.
 *
 * Cria um touchscreen virtual pelo uinput ("brisa-teste-toque": mesmas faixas e propriedades do silead), pede ao
 * brisa-texto para ler DELE (propriedade _BRISA_TEXTO_TOQUE + ClientMessage _BRISA_TEXTO_REABRE; o toque de verdade
 * continua indo para o X) e faz os gestos de verdade: toque longo, arrastar as alças, tocar a barra, tocar fora.
 * Depois de cada passo confere:
 *   - a seleção real (PRIMARY do app; se o dono for o brisa-texto = seleção vazia);
 *   - o realce na tela (diferença da janela antes/depois, sem as nossas janelinhas) contra a caixa esperada;
 *   - alças e barra visíveis (janelas "brisa-texto alça 0/1" e "brisa-texto barra").
 * Apps: leafpad (texto conhecido em /tmp/brisa-texto-teste/texto.txt; as caixas das palavras são achadas
 * selecionando cada uma pelo teclado), xterm (caixas pela tinta na tela) e um campo nativo (estacao.h; a própria
 * janela de teste, classe "brisa-texto-teste", publica a seleção e as caixas).
 * Saída: relatório /tmp/brisa-texto-teste.txt (PASSOU/FALHOU por passo) + capturas PNG em /tmp/brisa-texto-teste/.
 * Uso (por SSH, com o tablet parado e ninguém tocando a tela; leva ~1–2 min):
 *   DISPLAY=:0 brisa-texto-teste [tudo|leafpad|xterm|nativo]
 * Nada é gravado fora do /tmp; ao sair (ou se morrer) o brisa-texto volta ao silead sozinho.
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/XInput2.h>
#include <cairo/cairo-xlib.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include "estacao.h"

#define DIRT "/tmp/brisa-texto-teste"
#define NOME_DEV "brisa-teste-toque"
static Display *d; static Window raiz; static int W, H, scr;
static FILE *rel; static int n_ok, n_falha, passo_n;
static Atom UTF8, PROP, TOQUE_ATOM, REABRE_MSG, GERENTE, BOTOES_ATOM, SEL_ATOM, INFO_ATOM;

static void ms(int t) { usleep(t * 1000); }
static void anota(const char *fmt, ...) {
    va_list a; va_start(a, fmt); vfprintf(rel, fmt, a); va_end(a); fflush(rel);
    va_start(a, fmt); vfprintf(stdout, fmt, a); va_end(a); fflush(stdout);
}
static int erro_x(Display *dp, XErrorEvent *e) { (void)dp; (void)e; return 0; }

/* ---------------- toque virtual ---------------- */
static int ui = -1, ax0, ax1 = 4095, ay0, ay1 = 4095, tid = 100;
static char evpath[300];
static double C[6], Ci[6];   /* tela = C · (nx, ny, 1) (normalizado 0–1, já em pixels); Ci = inversa */
static int cx_corr, cy_corr; /* ajuste fino medido com o ponteiro */
static void le_faixas_silead(void) {
    DIR *dir = opendir("/sys/class/input"); struct dirent *e; char p[300], nome[128];
    if (!dir) return;
    while ((e = readdir(dir))) {
        if (strncmp(e->d_name, "event", 5)) continue;
        snprintf(p, sizeof p, "/sys/class/input/%s/device/name", e->d_name);
        FILE *f = fopen(p, "r"); if (!f) continue;
        int eh = fgets(nome, sizeof nome, f) && strstr(nome, "silead"); fclose(f);
        if (!eh) continue;
        snprintf(p, sizeof p, "/dev/input/%s", e->d_name);
        int fd = open(p, O_RDONLY); if (fd < 0) break;
        struct input_absinfo ai;
        if (!ioctl(fd, EVIOCGABS(ABS_X), &ai) && ai.maximum > ai.minimum) { ax0 = ai.minimum; ax1 = ai.maximum; }
        if (!ioctl(fd, EVIOCGABS(ABS_Y), &ai) && ai.maximum > ai.minimum) { ay0 = ai.minimum; ay1 = ai.maximum; }
        close(fd); break;
    }
    closedir(dir);
}
static void abs_setup(int code, int mn, int mx) {
    struct uinput_abs_setup s; memset(&s, 0, sizeof s); s.code = code; s.absinfo.minimum = mn; s.absinfo.maximum = mx;
    ioctl(ui, UI_SET_ABSBIT, code); ioctl(ui, UI_ABS_SETUP, &s);
}
static int cria_toque(void) {
    le_faixas_silead();
    ui = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (ui < 0) { anota("ERRO: /dev/uinput: %s (módulo uinput carregado?)\n", strerror(errno)); return 0; }
    ioctl(ui, UI_SET_EVBIT, EV_KEY); ioctl(ui, UI_SET_KEYBIT, BTN_TOUCH);
    ioctl(ui, UI_SET_EVBIT, EV_ABS); ioctl(ui, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
    abs_setup(ABS_X, ax0, ax1); abs_setup(ABS_Y, ay0, ay1);
    abs_setup(ABS_MT_SLOT, 0, 9); abs_setup(ABS_MT_POSITION_X, ax0, ax1); abs_setup(ABS_MT_POSITION_Y, ay0, ay1);
    abs_setup(ABS_MT_TRACKING_ID, 0, 65535);
    struct uinput_setup us; memset(&us, 0, sizeof us);
    us.id.bustype = BUS_VIRTUAL; us.id.vendor = 0x1209; us.id.product = 0xb7e4; us.id.version = 1;
    snprintf(us.name, sizeof us.name, NOME_DEV);
    if (ioctl(ui, UI_DEV_SETUP, &us) < 0 || ioctl(ui, UI_DEV_CREATE) < 0) { anota("ERRO: UI_DEV_CREATE: %s\n", strerror(errno)); return 0; }
    char sys[64] = ""; ioctl(ui, UI_GET_SYSNAME(sizeof sys), sys);
    for (int i = 0; i < 50 && !evpath[0]; i++) {   /* /sys/class/input/inputN/eventM */
        char p[128]; snprintf(p, sizeof p, "/sys/class/input/%s", sys);
        DIR *dd = opendir(p); struct dirent *e;
        if (dd) { while ((e = readdir(dd))) if (!strncmp(e->d_name, "event", 5)) snprintf(evpath, sizeof evpath, "/dev/input/%s", e->d_name); closedir(dd); }
        if (!evpath[0]) ms(100);
    }
    anota("toque virtual: %s (%s), faixa X %d–%d, Y %d–%d\n", evpath, sys, ax0, ax1, ay0, ay1);
    return evpath[0] != 0;
}
static int le_prop9(int dev, const char *nome, double *m) {
    Atom a = XInternAtom(d, nome, True); if (a == None) return 0;
    Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
    if (XIGetProperty(d, dev, a, 0, 9, False, AnyPropertyType, &tipo, &fmt, &n, &resto, &v) != Success || !v) return 0;
    int ok = fmt == 32 && n == 9; if (ok) for (int i = 0; i < 9; i++) m[i] = ((float *)v)[i];
    XFree(v); return ok;
}
/* espera o X adotar o dispositivo e monta o mapa normalizado → tela com as matrizes DELE (calibração do udev e rotação) */
static int espera_x(void) {
    double CAL[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, CTM[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; int achou = 0;
    for (int t = 0; t < 80 && !achou; t++) {
        int n; XIDeviceInfo *di = XIQueryDevice(d, XIAllDevices, &n);
        for (int i = 0; di && i < n; i++)
            if (!strcmp(di[i].name, NOME_DEV) && di[i].use != XIMasterPointer) {
                le_prop9(di[i].deviceid, "libinput Calibration Matrix", CAL);
                le_prop9(di[i].deviceid, "Coordinate Transformation Matrix", CTM); achou = 1; break;
            }
        if (di) XIFreeDeviceInfo(di);
        if (!achou) ms(100);
    }
    if (!achou) { anota("ERRO: o X não adotou o %s em 8 s\n", NOME_DEV); return 0; }
    /* tela = W,H × CTM · CAL · n */
    double M[6];
    M[0] = CTM[0] * CAL[0] + CTM[1] * CAL[3]; M[1] = CTM[0] * CAL[1] + CTM[1] * CAL[4]; M[2] = CTM[0] * CAL[2] + CTM[1] * CAL[5] + CTM[2];
    M[3] = CTM[3] * CAL[0] + CTM[4] * CAL[3]; M[4] = CTM[3] * CAL[1] + CTM[4] * CAL[4]; M[5] = CTM[3] * CAL[2] + CTM[4] * CAL[5] + CTM[5];
    C[0] = M[0] * W; C[1] = M[1] * W; C[2] = M[2] * W; C[3] = M[3] * H; C[4] = M[4] * H; C[5] = M[5] * H;
    double det = C[0] * C[4] - C[1] * C[3];
    if (fabs(det) < 1e-9) { anota("ERRO: matriz do toque não inversível\n"); return 0; }
    Ci[0] = C[4] / det; Ci[1] = -C[1] / det; Ci[3] = -C[3] / det; Ci[4] = C[0] / det;
    Ci[2] = -(Ci[0] * C[2] + Ci[1] * C[5]); Ci[5] = -(Ci[3] * C[2] + Ci[4] * C[5]);
    anota("mapa: calibração %.4f %.4f %.4f %.4f %.4f %.4f; rotação %.0f %.0f %.0f %.0f\n", CAL[0], CAL[1], CAL[2], CAL[3], CAL[4], CAL[5], CTM[0], CTM[1], CTM[3], CTM[4]);
    return 1;
}
static void bruto(int sx, int sy, int *rx, int *ry) {
    double x = sx - cx_corr, y = sy - cy_corr;
    double nx = Ci[0] * x + Ci[1] * y + Ci[2], ny = Ci[3] * x + Ci[4] * y + Ci[5];
    *rx = ax0 + (int)lround(nx * (ax1 - ax0)); *ry = ay0 + (int)lround(ny * (ay1 - ay0));
    if (*rx < ax0) *rx = ax0;
    if (*rx > ax1) *rx = ax1;
    if (*ry < ay0) *ry = ay0;
    if (*ry > ay1) *ry = ay1;
}
static void emite(int t, int c, int v) { struct input_event e; memset(&e, 0, sizeof e); e.type = t; e.code = c; e.value = v; if (write(ui, &e, sizeof e) < 0) {} }
static void syn(void) { emite(EV_SYN, SYN_REPORT, 0); }
static void t_baixa(int x, int y) {
    int rx, ry; bruto(x, y, &rx, &ry);
    emite(EV_ABS, ABS_MT_SLOT, 0); emite(EV_ABS, ABS_MT_TRACKING_ID, ++tid);
    emite(EV_ABS, ABS_MT_POSITION_X, rx); emite(EV_ABS, ABS_MT_POSITION_Y, ry);
    emite(EV_KEY, BTN_TOUCH, 1); emite(EV_ABS, ABS_X, rx); emite(EV_ABS, ABS_Y, ry); syn();
}
static void t_move(int x, int y) {
    int rx, ry; bruto(x, y, &rx, &ry);
    emite(EV_ABS, ABS_MT_POSITION_X, rx); emite(EV_ABS, ABS_MT_POSITION_Y, ry); emite(EV_ABS, ABS_X, rx); emite(EV_ABS, ABS_Y, ry); syn();
}
static void t_sobe(void) { emite(EV_ABS, ABS_MT_TRACKING_ID, -1); emite(EV_KEY, BTN_TOUCH, 0); syn(); }
static void toque(int x, int y) { t_baixa(x, y); ms(90); t_sobe(); ms(350); }
static void segura(int x, int y, int t) { t_baixa(x, y); ms(t); t_sobe(); }
/* arrasta de (x0,y0) até (x1,y1) em t ms (passos de ~16 ms), com pausas no começo e no fim */
static void arrasto(int x0, int y0, int x1, int y1, int t, int segura_antes) {
    t_baixa(x0, y0); ms(segura_antes);
    int n = t / 16; if (n < 1) n = 1;
    for (int i = 1; i <= n; i++) { t_move(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n); ms(16); }
    ms(250); t_sobe();
}

/* ---------------- X: teclas, janelas, seleção, imagens ---------------- */
static void teclas(KeySym m1, KeySym m2, KeySym k, int n) {
    KeyCode c1 = m1 ? XKeysymToKeycode(d, m1) : 0, c2 = m2 ? XKeysymToKeycode(d, m2) : 0, ck = XKeysymToKeycode(d, k);
    if (!ck) return;
    if (c1) XTestFakeKeyEvent(d, c1, True, 0);
    if (c2) XTestFakeKeyEvent(d, c2, True, 0);
    for (int i = 0; i < n; i++) { XTestFakeKeyEvent(d, ck, True, 0); XTestFakeKeyEvent(d, ck, False, 0); }
    if (c2) XTestFakeKeyEvent(d, c2, False, 0);
    if (c1) XTestFakeKeyEvent(d, c1, False, 0);
    XSync(d, False);
}
static Window w_eu;   /* janela invisível para receber seleções */
/* seleção PRIMARY agora; devolve 0 e "" se vazia (sem dono ou dono = brisa-texto) */
static int le_primary(char *b, int max) {
    b[0] = 0;
    Window dono = XGetSelectionOwner(d, XA_PRIMARY), bt = XGetSelectionOwner(d, GERENTE);
    if (dono == None || dono == bt) return 0;
    XConvertSelection(d, XA_PRIMARY, UTF8, PROP, w_eu, CurrentTime); XFlush(d);
    for (int i = 0; i < 100; i++) {
        XEvent e;
        if (XCheckTypedWindowEvent(d, w_eu, SelectionNotify, &e)) {
            if (e.xselection.property == None) return 0;
            Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
            if (XGetWindowProperty(d, w_eu, PROP, 0, 65536, True, AnyPropertyType, &tipo, &fmt, &n, &resto, &v) != Success || !v) return 0;
            int k = (int)n < max - 1 ? (int)n : max - 1; memcpy(b, v, k); b[k] = 0; XFree(v); return 1;
        }
        ms(10);
    }
    return 0;
}
/* janelas de primeiro nível (filhas da raiz e, com o Matchbox, netas) */
typedef struct { Window w; int x, y, wd, ht, vis; char nome[96], classe[64]; } Jan;
static int lista_janelas(Jan *v, int max) {
    int n = 0; Window r, p, *f = NULL; unsigned nf;
    if (!XQueryTree(d, raiz, &r, &p, &f, &nf)) return 0;
    for (unsigned i = 0; i < nf && n < max; i++) {
        Window cand[16]; int nc = 0; cand[nc++] = f[i];
        Window r2, p2, *f2 = NULL; unsigned nf2;
        if (XQueryTree(d, f[i], &r2, &p2, &f2, &nf2)) { for (unsigned k = 0; k < nf2 && nc < 16; k++) cand[nc++] = f2[k]; if (f2) XFree(f2); }
        for (int k = 0; k < nc && n < max; k++) {
            XWindowAttributes a; if (!XGetWindowAttributes(d, cand[k], &a)) continue;
            Jan *j = &v[n]; memset(j, 0, sizeof *j); j->w = cand[k]; j->wd = a.width; j->ht = a.height; j->vis = a.map_state == IsViewable;
            Window ch; XTranslateCoordinates(d, cand[k], raiz, 0, 0, &j->x, &j->y, &ch);
            char *nm = NULL; if (XFetchName(d, cand[k], &nm) && nm) { snprintf(j->nome, sizeof j->nome, "%s", nm); XFree(nm); }
            XClassHint chh = {0}; if (XGetClassHint(d, cand[k], &chh)) { if (chh.res_name) { snprintf(j->classe, sizeof j->classe, "%s", chh.res_name); XFree(chh.res_name); } if (chh.res_class) XFree(chh.res_class); }
            if (j->nome[0] || j->classe[0]) n++;
        }
    }
    if (f) XFree(f);
    return n;
}
static int acha_nome(const char *nome, Jan *out) {   /* janela visível com esse nome */
    Jan v[160]; int n = lista_janelas(v, 160);
    for (int i = 0; i < n; i++) if (v[i].vis && !strcmp(v[i].nome, nome)) { if (out) *out = v[i]; return 1; }
    return 0;
}
static int acha_classe(const char *classe, Window *ja, int nja, Jan *out) {   /* janela nova da classe */
    Jan v[160]; int n = lista_janelas(v, 160);
    for (int i = 0; i < n; i++) {
        if (!v[i].vis || strcasecmp(v[i].classe, classe) || v[i].wd < 100) continue;
        int velha = 0; for (int k = 0; k < nja; k++) if (ja[k] == v[i].w) velha = 1;
        if (!velha) {   /* só a parte dentro da tela (XGetImage fora dela falha) */
            *out = v[i];
            if (out->x < 0) { out->wd += out->x; out->x = 0; }
            if (out->y < 0) { out->ht += out->y; out->y = 0; }
            if (out->x + out->wd > W) out->wd = W - out->x;
            if (out->y + out->ht > H) out->ht = H - out->y;
            return 1;
        }
    }
    return 0;
}
static int janelas_da_classe(const char *classe, Window *ja, int max) {
    Jan v[160]; int n = lista_janelas(v, 160), k = 0;
    for (int i = 0; i < n && k < max; i++) if (!strcasecmp(v[i].classe, classe)) ja[k++] = v[i].w;
    return k;
}
static pid_t lanca(char *const argv[]) {
    pid_t p = fork();
    if (p == 0) { setsid(); int nul = open("/dev/null", O_RDWR); if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); } execvp(argv[0], argv); _exit(127); }
    return p;
}
static int espera_janela(const char *classe, Window *ja, int nja, Jan *out, int t) {
    for (int i = 0; i < t / 100; i++) { if (acha_classe(classe, ja, nja, out)) { ms(1200); acha_classe(classe, ja, nja, out); return 1; } ms(100); }
    return 0;
}
static void fecha_janela(Window j, pid_t pid) {
    if (pid > 0) { kill(-pid, SIGTERM); kill(pid, SIGTERM); ms(300); kill(-pid, SIGKILL); kill(pid, SIGKILL); waitpid(pid, NULL, 0); }
    else if (j) { XKillClient(d, j); XSync(d, False); }
    ms(500);
}
/* imagem de um retângulo da tela, com as janelas do brisa-texto tapadas pela imagem "base" */
static XImage *foto(int x, int y, int w, int h) { return XGetImage(d, raiz, x, y, w, h, AllPlanes, ZPixmap); }
static void tapa_brisa(XImage *a, XImage *base, int ox, int oy) {
    Jan v[160]; int n = lista_janelas(v, 160), bpp = a->bits_per_pixel / 8;
    for (int i = 0; i < n; i++) {
        if (!v[i].vis || strncmp(v[i].nome, "brisa-texto ", 12)) continue;
        int x0 = v[i].x - ox, y0 = v[i].y - oy, x1 = x0 + v[i].wd, y1 = y0 + v[i].ht;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > a->width) x1 = a->width;
        if (y1 > a->height) y1 = a->height;
        for (int r = y0; r < y1 && x1 > x0; r++) memcpy(a->data + r * a->bytes_per_line + x0 * bpp, base->data + r * base->bytes_per_line + x0 * bpp, (x1 - x0) * bpp);
    }
}
typedef struct { int x0, y0, x1, y1, ok; } Caixa;   /* x1/y1 exclusivos */
/* caixa do que mudou: por fileira, a maior faixa contínua de pixels diferentes (≥ 6 px; o cursor de 1 px e restos
   soltos não contam); só = 1 fica com o maior bloco de fileiras seguidas (uma linha de texto) */
static int dif_larg;   /* > 0: só as colunas [0, dif_larg) contam (leafpad: sem a barra de rolagem) */
static Caixa diferenca2(XImage *a, XImage *b, int ox, int oy, int so) {
    Caixa c = {1 << 30, 1 << 30, -1, -1, 0}; int bpp = a->bits_per_pixel / 8, larg = dif_larg > 0 && dif_larg < a->width ? dif_larg : a->width;
    if (a->bytes_per_line != b->bytes_per_line) return c;
    int *e0 = calloc(a->height, sizeof *e0), *e1 = calloc(a->height, sizeof *e1);
    for (int r = 0; r < a->height; r++) {
        e0[r] = -1;
        const unsigned char *pa = (unsigned char *)a->data + r * a->bytes_per_line, *pb = (unsigned char *)b->data + r * b->bytes_per_line;
        if (!memcmp(pa, pb, larg * bpp)) continue;
        int e = -1, dd = -1, ce = -1, cd = -1;
        for (int x = 0; x < larg; x++) {
            if (!memcmp(pa + x * bpp, pb + x * bpp, bpp)) continue;
            if (ce >= 0 && x - cd <= 3) cd = x; else ce = cd = x;
            if (cd - ce > dd - e) { e = ce; dd = cd; }
        }
        if (e >= 0 && dd - e >= 5) { e0[r] = e; e1[r] = dd + 1; }
    }
    int bi = -1, bf = -1;
    if (so) { for (int r = 0; r < a->height; ) { if (e0[r] < 0) { r++; continue; } int f = r; while (f < a->height && e0[f] >= 0) f++; if (f - r > bf - bi) { bi = r; bf = f; } r = f; } }
    else { bi = 0; bf = a->height; }
    for (int r = bi < 0 ? 0 : bi; r < bf && bi >= 0; r++) {
        if (e0[r] < 0) continue;
        if (e0[r] < c.x0) c.x0 = e0[r];
        if (e1[r] > c.x1) c.x1 = e1[r];
        if (r < c.y0) c.y0 = r;
        c.y1 = r + 1; c.ok = 1;
    }
    free(e0); free(e1);
    if (c.ok) { c.x0 += ox; c.x1 += ox; c.y0 += oy; c.y1 += oy; }
    return c;
}
static void salva_png(const char *nome) {
    XImage *im = foto(0, 0, W, H); if (!im) return;
    cairo_format_t f = im->bits_per_pixel == 16 ? CAIRO_FORMAT_RGB16_565 : CAIRO_FORMAT_RGB24;
    cairo_surface_t *s = cairo_image_surface_create_for_data((unsigned char *)im->data, f, W, H, im->bytes_per_line);
    char p[256]; snprintf(p, sizeof p, DIRT "/%02d-%s.png", passo_n, nome);
    cairo_surface_write_to_png(s, p); cairo_surface_destroy(s); XDestroyImage(im);
}

/* ---------------- passos e relatório ---------------- */
static void escapa(char *o, int max, const char *s) {   /* «texto» numa linha */
    int k = 0;
    for (; *s && k < max - 4; s++) { if (*s == '\n') { o[k++] = '\\'; o[k++] = 'n'; } else o[k++] = *s; }
    o[k] = 0;
}
static int caixa_perto(Caixa a, Caixa e, int tol) {
    return a.ok && abs(a.x0 - e.x0) <= tol && abs(a.x1 - e.x1) <= tol && a.y0 <= e.y1 && a.y1 >= e.y0;
}
/* resultado de um passo: sel = esperado exato (NULL = não confere), vazio = espera seleção vazia,
   realce = caixa esperada do realce (ok=0: não confere), alcas = 1 espera alças e barra / 0 espera sem / -1 não confere */
static void confere(const char *id, const char *desc, const char *esperado, int vazio, Caixa realce, Caixa visto, int alcas,
                    int (*extra)(const char *), const char *extra_desc) {
    char s[4096]; le_primary(s, sizeof s);
    int ok = 1; char motivo[512] = "";
    if (esperado && strcmp(s, esperado)) { ok = 0; char e1[300]; escapa(e1, sizeof e1, esperado); snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " esperado «%s»;", e1); }
    if (vazio && s[0]) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " esperada seleção vazia;"); }
    if (extra && !extra(s)) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " %s;", extra_desc); }
    if (realce.ok && !caixa_perto(visto, realce, 5)) {
        ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " realce %s (esperado x %d–%d, y %d–%d; visto %d–%d, %d–%d);",
                         visto.ok ? "fora do lugar" : "NÃO APARECEU", realce.x0, realce.x1, realce.y0, realce.y1, visto.x0, visto.x1, visto.y0, visto.y1);
    }
    int a0 = acha_nome("brisa-texto alça 0", NULL), a1 = acha_nome("brisa-texto alça 1", NULL), b = acha_nome("brisa-texto barra", NULL);
    if (alcas == 1 && !(a0 && a1 && b)) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " faltam alças/barra (alças %d+%d, barra %d);", a0, a1, b); }
    if (alcas == 0 && (a0 || a1 || b)) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " alças/barra ainda na tela;"); }
    char se[600]; escapa(se, sizeof se, s);
    anota("%-4s %s  %s: seleção «%s»%s%s\n", id, ok ? "PASSOU" : "FALHOU", desc, se, ok ? "" : " —", motivo);
    if (ok) n_ok++; else n_falha++;
    char nm[64]; snprintf(nm, sizeof nm, "%s-%s", id, ok ? "ok" : "falha"); salva_png(nm); passo_n++;
}
static Caixa nenhuma = {0, 0, 0, 0, 0};
static Caixa une(Caixa a, Caixa b) { Caixa c = a; if (b.x0 < c.x0) c.x0 = b.x0; if (b.y0 < c.y0) c.y0 = b.y0; if (b.x1 > c.x1) c.x1 = b.x1; if (b.y1 > c.y1) c.y1 = b.y1; return c; }
static int centro_x(Caixa c) { return (c.x0 + c.x1) / 2; }
static int centro_y(Caixa c) { return (c.y0 + c.y1) / 2; }
/* alça k do brisa-texto: centro da gota e ponta */
static int alca(int k, int *cx, int *cy, int *px, int *py) {
    Jan j; char nm[32]; snprintf(nm, sizeof nm, "brisa-texto alça %d", k);
    if (!acha_nome(nm, &j)) return 0;
    *px = j.x + j.wd / 2; *py = j.y; *cx = j.x + j.wd / 2; *cy = j.y + 16; return 1;
}
/* arrasta a alça k para que a ponta fique em (tx, ty) (ty = base da linha) */
static int arrasta_alca(int k, int tx, int ty) {
    int cx, cy, px, py; if (!alca(k, &cx, &cy, &px, &py)) return 0;
    arrasto(cx, cy, cx + (tx - px), cy + (ty - py), 700, 150);
    /* 25/12: espera as alças e a barra voltarem (até 3 s) em vez de 0,9 s fixos: na alça por teclado o daemon ainda
       anda com a ponta até o dedo depois de soltar (Shift+setas conferidas na tela, ~0,2–0,3 s cada) e, com o tablet
       ocupado, passava de 0,9 s; o teste olhava antes e dava "faltam alças" com a seleção certa (L5, X2) */
    ms(300);
    for (int t = 0; t < 30; t++) {
        if (acha_nome("brisa-texto alça 0", NULL) && acha_nome("brisa-texto alça 1", NULL) && acha_nome("brisa-texto barra", NULL)) break;
        ms(100);
    }
    ms(400); return 1;
}
/* toca um botão da barra pela ação (A_TUDO = 1 no brisa-texto) */
static int toca_barra(int acao) {
    Jan j; if (!acha_nome("brisa-texto barra", &j)) return 0;
    Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
    if (XGetWindowProperty(d, j.w, BOTOES_ATOM, 0, 256, False, XA_STRING, &tipo, &fmt, &n, &resto, &v) != Success || !v) return 0;
    char *s = (char *)v; int a, x, y, w, h, ok = 0;
    while (s && *s) { if (sscanf(s, "%d %d %d %d %d", &a, &x, &y, &w, &h) == 5 && a == acao) { toque(x + w / 2, y + h / 2); ok = 1; break; } s = strchr(s, '\n'); if (s) s++; }
    XFree(v); return ok;
}
/* 25/12 (menu de texto, docs/36): confere a barra — ações certas para o estado (Recortar/Selecionar tudo só fora do
   terminal; Selecionar tudo some depois de feito; Colar só com algo na área de transferência), alvos ≥ 36 px, tudo
   dentro da tela, sem cobrir a seleção (acima dela; abaixo só quando não cabe em cima). sel = caixa da seleção na tela
   (sem caixa: não confere a posição). Ações do brisa-texto: 0 palavra, 1 tudo, 2 copiar, 3 recortar, 4 colar, 5 mais. */
static void confere_barra(const char *id, const char *desc, int term, int ja_tudo, Caixa sel) {
    char motivo[400] = ""; int ok = 1, tem[6] = {0}, nb = 0, menor = 999;
    Jan j; int achou = acha_nome("brisa-texto barra", &j);
    Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL;
    int W = DisplayWidth(d, DefaultScreen(d)), H = DisplayHeight(d, DefaultScreen(d));
    int colar = XGetSelectionOwner(d, XInternAtom(d, "CLIPBOARD", False)) != None;
    if (!achou || XGetWindowProperty(d, j.w, BOTOES_ATOM, 0, 256, False, XA_STRING, &tipo, &fmt, &n, &resto, &v) != Success || !v) {
        ok = 0; snprintf(motivo, sizeof motivo, " barra ou botões não achados;");
    } else {
        char *l = (char *)v; int a, x, y, w, h;
        while (l && *l) {
            if (sscanf(l, "%d %d %d %d %d", &a, &x, &y, &w, &h) == 5) {
                nb++; if (a >= 0 && a < 6) tem[a] = 1;
                if (w < menor) menor = w;
                if (h < menor) menor = h;
                if (x < 0 || y < 0 || x + w > W || y + h > H) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " botão %d fora da tela (%d,%d %dx%d);", a, x, y, w, h); }
            }
            l = strchr(l, '\n'); if (l) l++;
        }
        XFree(v);
        if (menor < 36) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " alvo de %d px (< 36);", menor); }
        if (!tem[2]) { ok = 0; strncat(motivo, " sem Copiar;", sizeof motivo - strlen(motivo) - 1); }
        if (tem[3] == term) { ok = 0; strncat(motivo, term ? " Recortar no terminal;" : " sem Recortar;", sizeof motivo - strlen(motivo) - 1); }
        if (tem[1] != (!term && !ja_tudo)) { ok = 0; strncat(motivo, tem[1] ? " Selecionar tudo sobrando;" : " sem Selecionar tudo;", sizeof motivo - strlen(motivo) - 1); }
        if (tem[4] != colar) { ok = 0; strncat(motivo, colar ? " sem Colar (há o que colar);" : " Colar sem nada para colar;", sizeof motivo - strlen(motivo) - 1); }
        if (sel.ok) {
            int acima = j.y + j.ht <= sel.y0 + 2, abaixo = j.y >= sel.y1 - 2;
            if (!acima && !abaixo) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " barra cobre a seleção (barra y %d–%d, seleção y %d–%d);", j.y, j.y + j.ht, sel.y0, sel.y1); }
            else if (!acima && sel.y0 - j.ht - 12 >= 2) { ok = 0; snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), " abaixo com espaço em cima (seleção y %d);", sel.y0); }
            snprintf(motivo + strlen(motivo), sizeof motivo - strlen(motivo), "%s", ok ? (acima ? " acima" : " abaixo") : "");
        }
    }
    anota("%-4s %s  %s: %d botões, menor alvo %d px, barra %dx%d em %d,%d (tela %dx%d; colar %s)%s%s\n", id, ok ? "PASSOU" : "FALHOU", desc,
          nb, menor == 999 ? 0 : menor, achou ? j.wd : 0, achou ? j.ht : 0, achou ? j.x : 0, achou ? j.y : 0, W, H, colar ? "sim" : "não", ok ? "" : " —", motivo);
    if (ok) n_ok++; else n_falha++;
    char nm[64]; snprintf(nm, sizeof nm, "%s-%s", id, ok ? "ok" : "falha"); salva_png(nm); passo_n++;
}
/* mede o desvio do toque virtual: toca (x, y) e lê o ponteiro do X */
static void calibra_em(int x, int y) {
    toque(x, y);
    Window r, f; int px, py, wx, wy; unsigned m;
    if (XQueryPointer(d, raiz, &r, &f, &px, &py, &wx, &wy, &m)) {
        anota("ajuste do toque: pedi %d,%d, o X pôs em %d,%d\n", x, y, px, py);
        if (abs(px - x) < 40 && abs(py - y) < 40) { cx_corr += px - x; cy_corr += py - y; }
    }
}

/* ---------------- leafpad ---------------- */
static const char *TXT = "alfa beta gama delta\nepsilon zeta eta teta\niota kapa lambda mi";
enum { ALFA, BETA, GAMA, DELTA, ZETA, TETA, KAPA, LAMBDA, NPAL };
static const struct { const char *p; int lin, col; } PAL[NPAL] = {
    {"alfa", 0, 0}, {"beta", 0, 5}, {"gama", 0, 10}, {"delta", 0, 15}, {"zeta", 1, 8}, {"teta", 1, 17}, {"kapa", 2, 5}, {"lambda", 2, 10}};
static Caixa cx_pal[NPAL];
static int sel_completa(const char *s) { return !strcmp(s, TXT) || (strlen(s) == strlen(TXT) + 1 && !strncmp(s, TXT, strlen(TXT))); }
static int sel_kapa_lambda(const char *s) { return s[0] && strchr(s, ' ') && strstr("kapa lambda", s) != NULL; }
static void teste_leafpad(void) {
    anota("\n== leafpad (editor GTK: seleção por teclado no 2.2)\n");
    mkdir(DIRT, 0755);
    FILE *f = fopen(DIRT "/texto.txt", "w"); if (!f) return;
    fputs(TXT, f); fclose(f);
    Window ja[16]; int nja = janelas_da_classe("leafpad", ja, 16);
    char *av[] = {"leafpad", DIRT "/texto.txt", NULL}; pid_t pid = lanca(av);
    Jan jl; if (!espera_janela("leafpad", ja, nja, &jl, 15000)) { anota("ERRO: o leafpad não abriu\n"); n_falha++; return; }
    anota("leafpad: janela %dx%d em %d,%d\n", jl.wd, jl.ht, jl.x, jl.y);
    /* 25/12: a barra de rolagem (~20 px à direita) muda de desenho entre a foto de antes e a de depois (retrato): na
       mesma faixa de fileiras do realce ela esticava a caixa até a borda (L9 em retrato: «visto 88–473») */
    dif_larg = jl.wd - 32;
    XSetInputFocus(d, jl.w, RevertToParent, CurrentTime); XSync(d, False); ms(300);
    /* ajuste do toque: um toque na parte vazia do texto (só põe o cursor lá) */
    calibra_em(jl.x + jl.wd / 2, jl.y + jl.ht - 40);
    /* caixas das palavras: seleciona cada uma pelo teclado e vê onde o realce aparece */
    teclas(XK_Control_L, 0, XK_Home, 1); ms(400);
    XImage *base = foto(jl.x, jl.y, jl.wd, jl.ht); if (!base) return;
    int falhou_mapa = 0;
    for (int i = 0; i < NPAL; i++) {
      char s[256] = "";
      for (int tent = 0; tent < 3; tent++) {   /* foco e tempo: tenta de novo se o PRIMARY não bater */
        XSetInputFocus(d, jl.w, RevertToParent, CurrentTime); XSync(d, False); ms(80 + 200 * tent);
        teclas(XK_Control_L, 0, XK_Home, 1); ms(60); teclas(0, 0, XK_Down, PAL[i].lin); teclas(0, 0, XK_Home, 1); ms(60);
        teclas(0, 0, XK_Right, PAL[i].col); ms(40); teclas(XK_Shift_L, 0, XK_Right, (int)strlen(PAL[i].p)); ms(400 + 300 * tent);
        XImage *a = foto(jl.x, jl.y, jl.wd, jl.ht); tapa_brisa(a, base, jl.x, jl.y);
        cx_pal[i] = diferenca2(a, base, jl.x, jl.y, 1); XDestroyImage(a);
        le_primary(s, sizeof s);
        if (cx_pal[i].ok && !strcmp(s, PAL[i].p)) break;
      }
        anota("  palavra %-6s caixa x %d–%d y %d–%d (PRIMARY «%s»)\n", PAL[i].p, cx_pal[i].x0, cx_pal[i].x1, cx_pal[i].y0, cx_pal[i].y1, s);
        if (!cx_pal[i].ok || strcmp(s, PAL[i].p)) falhou_mapa = 1;
    }
    teclas(XK_Control_L, 0, XK_Home, 1); ms(400);
    XDestroyImage(base); base = foto(jl.x, jl.y, jl.wd, jl.ht);   /* "antes" sem seleção */
    if (falhou_mapa) { anota("ERRO: não deu para achar as palavras pelo teclado (foco no leafpad?)\n"); n_falha++; }
    #define VISTO() ({ XImage *_a = foto(jl.x, jl.y, jl.wd, jl.ht); tapa_brisa(_a, base, jl.x, jl.y); Caixa _c = diferenca2(_a, base, jl.x, jl.y, 1); XDestroyImage(_a); _c; })
    #define BASE_Y(c) ((c).y1)
    if (!falhou_mapa) {
        /* L1: toque longo na palavra («gama»: longe da borda esquerda, que o toque não alcança com a alça) */
        segura(centro_x(cx_pal[GAMA]), centro_y(cx_pal[GAMA]), 1100); ms(1400);
        confere("L1", "toque longo em «gama»", "gama", 0, cx_pal[GAMA], VISTO(), 1, NULL, NULL);
        confere_barra("B1", "barra depois do toque longo (editor)", 0, 0, cx_pal[GAMA]);
        /* L2: alça do fim até o fim de «delta» (alvo 1 px dentro da última letra) */
        arrasta_alca(1, cx_pal[DELTA].x1 - 1, BASE_Y(cx_pal[DELTA]));
        confere("L2", "alça do fim → fim de «delta»", "gama delta", 0, une(cx_pal[GAMA], cx_pal[DELTA]), VISTO(), 1, NULL, NULL);
        /* L3: alça do início até o início de «beta» */
        arrasta_alca(0, cx_pal[BETA].x0 + 1, BASE_Y(cx_pal[BETA]));
        confere("L3", "alça do início → início de «beta»", "beta gama delta", 0, une(cx_pal[BETA], cx_pal[DELTA]), VISTO(), 1, NULL, NULL);
        /* L4: alça do fim desce uma linha, até o fim de «teta» */
        arrasta_alca(1, cx_pal[TETA].x1 - 1, BASE_Y(cx_pal[TETA]));
        confere("L4", "alça do fim → linha de baixo, fim de «teta»", "beta gama delta\nepsilon zeta eta teta", 0, nenhuma, VISTO(), 1, NULL, NULL);
        /* L5: alça do fim volta para dentro (sobe e encolhe: era o "pulo" do 2.1) */
        arrasta_alca(1, cx_pal[GAMA].x1 - 1, BASE_Y(cx_pal[GAMA]));
        confere("L5", "alça do fim volta → fim de «gama» (encolher)", "beta gama", 0, une(cx_pal[BETA], cx_pal[GAMA]), VISTO(), 1, NULL, NULL);
        /* L6: Selecionar tudo pela barra */
        int tb = toca_barra(1); ms(900);
        confere("L6", tb ? "barra → Selecionar tudo" : "barra → Selecionar tudo (botão não achado)", NULL, 0, nenhuma, VISTO(), 1, sel_completa, "esperado o texto todo");
        confere_barra("B2", "barra depois de Selecionar tudo (sem «Selecionar tudo»)", 0, 1, nenhuma);
        /* L7: tocar fora (abaixo do texto) */
        toque(jl.x + jl.wd / 2, jl.y + jl.ht - 40); ms(700);
        confere("L7", "tocar fora", NULL, 1, nenhuma, VISTO(), 0, NULL, NULL);
        /* L8: toque longo na última letra da palavra (cursor cai no fim da palavra) */
        segura(cx_pal[DELTA].x1 - 2, centro_y(cx_pal[DELTA]), 1100); ms(1400);
        confere("L8", "toque longo no fim de «delta»", "delta", 0, cx_pal[DELTA], VISTO(), 1, NULL, NULL);
        toque(jl.x + jl.wd / 2, jl.y + jl.ht - 40); ms(700);
        /* L9: toque longo na primeira letra */
        segura(cx_pal[KAPA].x0 + 2, centro_y(cx_pal[KAPA]), 1100); ms(1400);
        confere("L9", "toque longo no começo de «kapa»", "kapa", 0, cx_pal[KAPA], VISTO(), 1, NULL, NULL);
        toque(jl.x + jl.wd / 2, jl.y + jl.ht - 40); ms(700);
        /* L10: toque longo e arrastar sem soltar (o próprio app seleciona) */
        t_baixa(centro_x(cx_pal[KAPA]), centro_y(cx_pal[KAPA])); ms(1100);
        for (int i = 1; i <= 30; i++) { t_move(centro_x(cx_pal[KAPA]) + (centro_x(cx_pal[LAMBDA]) - centro_x(cx_pal[KAPA])) * i / 30, centro_y(cx_pal[KAPA])); ms(20); }
        ms(250); t_sobe(); ms(1400);
        confere("L10", "toque longo + arrastar de «kapa» a «lambda»", NULL, 0, nenhuma, VISTO(), 1, sel_kapa_lambda, "esperado um trecho de «kapa lambda» com o espaço");
        toque(jl.x + jl.wd / 2, jl.y + jl.ht - 40); ms(700);
    }
    XDestroyImage(base); dif_larg = 0;
    fecha_janela(jl.w, pid);
}

/* ---------------- xterm ---------------- */
static int escuro(XImage *im, int x, int y) {   /* tinta = pixel escuro (texto preto no fundo branco do xterm) */
    unsigned long p = XGetPixel(im, x, y); int rr, gg, bb;
    if (im->bits_per_pixel == 16) { rr = (p >> 11 & 31) * 255 / 31; gg = (p >> 5 & 63) * 255 / 63; bb = (p & 31) * 255 / 31; }
    else { rr = p >> 16 & 255; gg = p >> 8 & 255; bb = p & 255; }
    return rr * 3 + gg * 6 + bb < 1200;   /* luminância < ~120 */
}
static int palavras_tinta(Jan j, Caixa *pal, int max) {   /* 1ª linha de texto: caixas pelas colunas com tinta */
    XImage *im = foto(j.x, j.y, j.wd, j.ht); if (!im) return 0;
    int y0 = -1, y1 = -1, xm = im->width - 6;
    for (int r = 4; r < im->height - 4; r++) {
        int tinta = 0; for (int x = 4; x < xm; x++) if (escuro(im, x, r)) { tinta = 1; break; }
        if (tinta && y0 < 0) y0 = r;
        if (!tinta && y0 >= 0) { y1 = r; break; }
    }
    int n = 0;
    if (y0 >= 0 && y1 > y0) {
        int gap = (y1 - y0) / 2 + 2, x0 = -1, ult = -100;
        for (int x = 4; x < xm; x++) {
            int tinta = 0; for (int r = y0; r < y1; r++) if (escuro(im, x, r)) { tinta = 1; break; }
            if (!tinta) continue;
            if (x0 >= 0 && x - ult > gap) { if (n < max) pal[n++] = (Caixa){j.x + x0, j.y + y0, j.x + ult + 1, j.y + y1, 1}; x0 = -1; }
            if (x0 < 0) x0 = x;
            ult = x;
        }
        if (x0 >= 0 && n < max) pal[n++] = (Caixa){j.x + x0, j.y + y0, j.x + ult + 1, j.y + y1, 1};
    }
    anota("xterm: tinta na faixa y %d–%d\n", y0, y1);
    XDestroyImage(im); return n;
}
static void teste_xterm(void) {
    anota("\n== xterm (terminal: botão 3 estende)\n");
    Window ja[16]; int nja = janelas_da_classe("xterm", ja, 16);
    char *av[] = {"xterm", "+sb", "-bg", "white", "-fg", "black", "-e", "sh", "-c", "printf 'alfa  beta  gama\\n'; exec sleep 600", NULL}; pid_t pid = lanca(av);
    Jan jx; if (!espera_janela("xterm", ja, nja, &jx, 15000)) { anota("ERRO: o xterm não abriu\n"); n_falha++; return; }
    Caixa p[8]; int n = palavras_tinta(jx, p, 8);
    anota("xterm: janela %dx%d em %d,%d; %d palavras na 1ª linha\n", jx.wd, jx.ht, jx.x, jx.y, n);
    if (n != 3) { anota("ERRO: esperava 3 palavras (alfa beta gama)\n"); n_falha++; fecha_janela(jx.w, pid); return; }
    XImage *base = foto(jx.x, jx.y, jx.wd, jx.ht);
    #define VISTOX() ({ XImage *_a = foto(jx.x, jx.y, jx.wd, jx.ht); tapa_brisa(_a, base, jx.x, jx.y); Caixa _c = diferenca2(_a, base, jx.x, jx.y, 1); XDestroyImage(_a); _c; })
    segura(centro_x(p[1]), centro_y(p[1]), 1100); ms(1400);
    confere("X1", "toque longo em «beta»", "beta", 0, nenhuma, VISTOX(), 1, NULL, NULL);
    confere_barra("B3", "barra no terminal (sem Recortar/Selecionar tudo)", 1, 0, p[1]);
    arrasta_alca(1, p[2].x1, p[2].y1);
    confere("X2", "alça do fim → fim de «gama»", "beta  gama", 0, nenhuma, VISTOX(), 1, NULL, NULL);
    toque(jx.x + jx.wd / 2, jx.y + jx.ht - 30); ms(700);
    confere("X3", "tocar fora", NULL, 0, nenhuma, VISTOX(), 0, NULL, NULL);
    XDestroyImage(base);
    fecha_janela(jx.w, pid);
}

/* ---------------- campo nativo (estacao.h): a própria janela de teste ---------------- */
static char campo[256] = "alfa beta gama"; static Window jw; static cairo_surface_t *js; static cairo_t *jc; static int JW, JH;
static void publica(void) {   /* seleção e caixas (coordenadas da tela) para o processo de teste */
    char b[512]; int n = 0, ox, oy; Window ch; XTranslateCoordinates(d, jw, raiz, 0, 0, &ox, &oy, &ch);
    n += snprintf(b + n, sizeof b - n, "sel %.*s\n", est_mt.tudo ? est_mt.fim - est_mt.ini : 0, est_mt.tudo ? campo + est_mt.ini : "");
    const char *pal[3] = {"alfa", "beta", "gama"};
    for (int i = 0; i < 3; i++) {
        int a = (int)(strstr(campo, pal[i]) - campo), z = a + 4;
        n += snprintf(b + n, sizeof b - n, "%s %d %d %d %d\n", pal[i], ox + (int)est_mt_xde(a), oy + (int)(est_mt.topo), ox + (int)est_mt_xde(z), oy + (int)(est_mt.topo + est_mt.alt));
    }
    n += snprintf(b + n, sizeof b - n, "alca0 %d %d\nalca1 %d %d\n", ox + (int)est_mt_xde(est_mt.ini), oy + (int)(est_mt.base + 5), ox + (int)est_mt_xde(est_mt.fim), oy + (int)(est_mt.base + 5));
    XChangeProperty(d, jw, INFO_ATOM, XA_STRING, 8, PropModeReplace, (unsigned char *)b, n);
}
static void desenha_j(void) {
    zonas_limpa(); est_cor(jc, T.fundo1, 1); cairo_paint(jc);
    est_cor(jc, T.texto, 1); est_texto(jc, "brisa-texto-teste: campo nativo", 20, 40, 15, 1, 0, JW - 40);
    est_cor(jc, T.escuro ? "#0e151d" : "#eef3f8", 1); est_ret(jc, 20, 80, JW - 40, 46, 8); cairo_fill(jc);
    zona(20, 80, JW - 40, 46, 1);
    est_mt_campo(jc, campo, campo, 32, 110, 17, JW - 64, 88, 30);
    est_cor(jc, T.texto, 1); est_texto(jc, campo, 32, 110, 17, 0, 0, JW - 64);
    est_mt_desenha(jc, JW, JH); cairo_surface_flush(js); XFlush(d); publica();
}
static int modo_janela(void) {
    tema_carrega(); scr = DefaultScreen(d); JW = DisplayWidth(d, scr); JH = DisplayHeight(d, scr);
    jw = XCreateSimpleWindow(d, raiz, 0, 0, JW, JH, 0, 0, BlackPixel(d, scr));
    est_janela_app(d, jw, "brisa-texto-teste", "brisa-texto-teste");
    XSelectInput(d, jw, ExposureMask | ButtonPressMask | ButtonReleaseMask | StructureNotifyMask);
    XMapRaised(d, jw); est_mt_liga(d, jw, desenha_j);
    js = cairo_xlib_surface_create(d, jw, DefaultVisual(d, scr), JW, JH); jc = cairo_create(js);
    int alvo = -1; XEvent e;
    for (;;) {
        XNextEvent(d, &e);
        if (est_pediu_fechar(&e)) break;
        if (e.type == Expose && !e.xexpose.count) desenha_j();
        else if (e.type == ConfigureNotify && (e.xconfigure.width != JW || e.xconfigure.height != JH)) { JW = e.xconfigure.width; JH = e.xconfigure.height; cairo_xlib_surface_set_size(js, JW, JH); desenha_j(); }
        else if (e.type == ButtonPress && e.xbutton.button == 3 && !est_mt.aberto && zona_em(e.xbutton.x, e.xbutton.y) == 1) { est_mt_abre(e.xbutton.x, e.xbutton.y, 0); desenha_j(); alvo = -2; }
        else if (e.type == ButtonPress && e.xbutton.button == 1) { if (est_mt_aperta(e.xbutton.x, e.xbutton.y)) { alvo = -2; desenha_j(); continue; } alvo = zona_em(e.xbutton.x, e.xbutton.y); }
        else if (e.type == ButtonRelease && e.xbutton.button == 1) {
            int z = zona_em(e.xbutton.x, e.xbutton.y);
            if (alvo == -2) { alvo = -1; desenha_j(); continue; }
            if (est_mt.aberto) est_mt_toque(z, d, jw, campo, sizeof campo);
            alvo = -1; desenha_j();
        }
    }
    return 0;
}
static int info_nativo(Window j, char *b, int max) {
    Atom tipo; int fmt; unsigned long n, resto; unsigned char *v = NULL; b[0] = 0;
    if (XGetWindowProperty(d, j, INFO_ATOM, 0, 1024, False, XA_STRING, &tipo, &fmt, &n, &resto, &v) != Success || !v) return 0;
    int k = (int)n < max - 1 ? (int)n : max - 1; memcpy(b, v, k); b[k] = 0; XFree(v); return 1;
}
static int info_campo(Window j, const char *chave, int *a, int *b, int *c, int *dd) {
    char s[1024]; if (!info_nativo(j, s, sizeof s)) return 0;
    char *l = s; size_t n = strlen(chave);
    while (l && *l) { if (!strncmp(l, chave, n) && l[n] == ' ') return sscanf(l + n + 1, "%d %d %d %d", a, b, c, dd); l = strchr(l, '\n'); if (l) l++; }
    return 0;
}
static void confere_nativo(Window j, const char *id, const char *desc, const char *esperado) {
    char s[1024], sel[256] = ""; info_nativo(j, s, sizeof s);
    if (!strncmp(s, "sel ", 4)) { char *f = strchr(s, '\n'); snprintf(sel, sizeof sel, "%.*s", f ? (int)(f - s - 4) : (int)strlen(s + 4), s + 4); }
    int ok = !strcmp(sel, esperado);
    anota("%-4s %s  %s: seleção do campo «%s»%s%s%s\n", id, ok ? "PASSOU" : "FALHOU", desc, sel, ok ? "" : " — esperado «", ok ? "" : esperado, ok ? "" : "»");
    if (ok) n_ok++; else n_falha++;
    char nm[64]; snprintf(nm, sizeof nm, "%s-%s", id, ok ? "ok" : "falha"); salva_png(nm); passo_n++;
}
static void teste_nativo(const char *eu) {
    anota("\n== campo nativo (estacao.h: o app faz a seleção; o brisa-texto só manda o botão 3)\n");
    Window ja[4]; int nja = janelas_da_classe("brisa-texto-teste", ja, 4);
    char *av[] = {(char *)eu, "--janela", NULL}; pid_t pid = lanca(av);
    Jan jn; if (!espera_janela("brisa-texto-teste", ja, nja, &jn, 10000)) { anota("ERRO: a janela de teste não abriu\n"); n_falha++; return; }
    int x0, y0, x1, y1;
    if (!info_campo(jn.w, "beta", &x0, &y0, &x1, &y1)) { anota("ERRO: a janela de teste não publicou as caixas\n"); n_falha++; fecha_janela(jn.w, pid); return; }
    segura((x0 + x1) / 2, (y0 + y1) / 2, 1100); ms(1000);
    confere_nativo(jn.w, "N1", "toque longo em «beta»", "beta");
    int gx0, gy0, gx1, gy1, ax, ay, bb, cc;
    if (info_campo(jn.w, "gama", &gx0, &gy0, &gx1, &gy1) && info_campo(jn.w, "alca1", &ax, &ay, &bb, &cc) >= 2) {
        arrasto(ax, ay + 16, gx1, ay + 16, 700, 150); ms(800);
        confere_nativo(jn.w, "N2", "alça do fim → fim de «gama»", "beta gama");
    }
    if (info_campo(jn.w, "alfa", &gx0, &gy0, &gx1, &gy1) && info_campo(jn.w, "alca0", &ax, &ay, &bb, &cc) >= 2) {
        arrasto(ax, ay + 16, gx0, ay + 16, 700, 150); ms(800);
        confere_nativo(jn.w, "N3", "alça do início → início de «alfa»", "alfa beta gama");
    }
    fecha_janela(jn.w, pid);
}

/* ---------------- principal ---------------- */
static void solta_brisa(void) {   /* o brisa-texto volta ao silead */
    if (!d) return;
    XDeleteProperty(d, raiz, TOQUE_ATOM);
    Window g = XGetSelectionOwner(d, GERENTE);
    if (g != None) { XEvent e; memset(&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = g; e.xclient.format = 32; e.xclient.message_type = REABRE_MSG; XSendEvent(d, g, False, NoEventMask, &e); }
    XSync(d, False);
}
static void ao_sair(int s) { (void)s; solta_brisa(); if (ui >= 0) { ioctl(ui, UI_DEV_DESTROY); close(ui); } _exit(2); }
int main(int argc, char **argv) {
    if (!(d = XOpenDisplay(NULL))) { fprintf(stderr, "brisa-texto-teste: sem DISPLAY (use DISPLAY=:0)\n"); return 1; }
    scr = DefaultScreen(d); raiz = RootWindow(d, scr); W = DisplayWidth(d, scr); H = DisplayHeight(d, scr);
    XSetErrorHandler(erro_x);
    UTF8 = XInternAtom(d, "UTF8_STRING", False); PROP = XInternAtom(d, "_BRISA_TESTE_SEL", False);
    TOQUE_ATOM = XInternAtom(d, "_BRISA_TEXTO_TOQUE", False); REABRE_MSG = XInternAtom(d, "_BRISA_TEXTO_REABRE", False);
    GERENTE = XInternAtom(d, "_BRISA_TEXTO", False); BOTOES_ATOM = XInternAtom(d, "_BRISA_TEXTO_BOTOES", False);
    SEL_ATOM = XInternAtom(d, "_BRISA_TESTE_LE", False); INFO_ATOM = XInternAtom(d, "_BRISA_TESTE_INFO", False);
    if (argc > 1 && !strcmp(argv[1], "--janela")) return modo_janela();
    if (argc > 1 && !strcmp(argv[1], "--primary")) {   /* diagnóstico: a seleção PRIMARY agora ("" = vazia ou do brisa-texto) */
        w_eu = XCreateSimpleWindow(d, raiz, -10, -10, 1, 1, 0, 0, 0); char s[4096]; le_primary(s, sizeof s); printf("%s\n", s); return 0;
    }
    if (argc > 6 && !strcmp(argv[1], "--arrasta")) {   /* diagnóstico: arrasto pelo toque virtual (daemon não ouve, salvo BRISA_OUVE=1) */
        rel = stderr; w_eu = XCreateSimpleWindow(d, raiz, -10, -10, 1, 1, 0, 0, 0);
        signal(SIGINT, ao_sair); signal(SIGTERM, ao_sair);
        if (!cria_toque() || !espera_x()) return 1;
        if (getenv("BRISA_OUVE")) {
            XChangeProperty(d, raiz, TOQUE_ATOM, XA_STRING, 8, PropModeReplace, (unsigned char *)evpath, strlen(evpath));
            Window g = XGetSelectionOwner(d, GERENTE); XEvent e; memset(&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = g; e.xclient.format = 32; e.xclient.message_type = REABRE_MSG; XSendEvent(d, g, False, NoEventMask, &e); XSync(d, False); ms(800);
        }
        if (argc > 7 && !strcmp(argv[7], "toque")) { toque(atoi(argv[2]), atoi(argv[3])); ms(700); }
        else if (argc > 7 && !strcmp(argv[7], "L10")) {   /* igual ao L10 */
            int x0 = atoi(argv[2]), y0 = atoi(argv[3]), x1 = atoi(argv[4]);
            t_baixa(x0, y0); ms(atoi(argv[6]));
            for (int i = 1; i <= 30; i++) { t_move(x0 + (x1 - x0) * i / 30, y0); ms(20); }
            ms(250); t_sobe(); ms(1400);
        }
        else { arrasto(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), 600, atoi(argv[6])); ms(1500); }
        if (getenv("BRISA_OUVE")) solta_brisa();
        ioctl(ui, UI_DEV_DESTROY); close(ui); return 0;
    }
    const char *qual = argc > 1 ? argv[1] : "tudo";
    mkdir(DIRT, 0755);
    rel = fopen("/tmp/brisa-texto-teste.txt", "w"); if (!rel) return 1;
    time_t t = time(NULL); char hora[64]; strftime(hora, sizeof hora, "%d/%m/%Y %H:%M:%S", localtime(&t));
    anota("brisa-texto-teste — %s — tela %dx%d — %s\n", hora, W, H, qual);
    if (XGetSelectionOwner(d, GERENTE) == None) { anota("ERRO: o brisa-texto não está rodando\n"); return 1; }
    w_eu = XCreateSimpleWindow(d, raiz, -10, -10, 1, 1, 0, 0, 0);
    signal(SIGINT, ao_sair); signal(SIGTERM, ao_sair); signal(SIGHUP, ao_sair); signal(SIGCHLD, SIG_DFL);
    if (!cria_toque() || !espera_x()) { if (ui >= 0) ioctl(ui, UI_DEV_DESTROY); return 1; }
    /* o brisa-texto passa a ler o toque virtual */
    XChangeProperty(d, raiz, TOQUE_ATOM, XA_STRING, 8, PropModeReplace, (unsigned char *)evpath, strlen(evpath));
    { Window g = XGetSelectionOwner(d, GERENTE); XEvent e; memset(&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = g; e.xclient.format = 32; e.xclient.message_type = REABRE_MSG; XSendEvent(d, g, False, NoEventMask, &e); XSync(d, False); }
    ms(800);
    if (!strcmp(qual, "tudo") || !strcmp(qual, "leafpad")) teste_leafpad();
    if (!strcmp(qual, "tudo") || !strcmp(qual, "xterm")) teste_xterm();
    if (!strcmp(qual, "tudo") || !strcmp(qual, "nativo")) teste_nativo(argv[0]);
    solta_brisa();
    ioctl(ui, UI_DEV_DESTROY); close(ui);
    anota("\nRESUMO: %d passaram, %d falharam. Capturas em " DIRT "/; log do daemon em /tmp/brisa-texto.log\n", n_ok, n_falha);
    fclose(rel);
    return n_falha ? 3 : 0;
}
