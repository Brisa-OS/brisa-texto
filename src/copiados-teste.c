/*
 * copiados-teste — teste automático do histórico do copiar (brisa-texto 2.3 + painel copiados; C13, 21/12/2026).
 * Roda no tablet por SSH, com ninguém tocando:   DISPLAY=:0 copiados-teste
 * Precisa do brisa-texto 2.3 rodando (o do tablet ou um de /tmp). Gestos de verdade (uinput) e leitura do estado.
 * Passos: histórico vazio após limpar; 12 cópias → só as 10 últimas, mais nova em cima; repetida sobe sem duplicar;
 * Copiar de outro app (dono do CLIPBOARD) entra; texto secreto (cofre) não entra mas cola; texto > 64 KB não entra;
 * painel lista os 10, alvos ≥ 44 px; tocar num texto põe no Colar e ele sobe; lixeira tira um; apagar o atual esvazia
 * o Colar; Limpar tudo (com confirmação); nada no disco (procura a marca em /root, /mnt/sd, /etc, /var);
 * CPU do daemon e do painel em repouso; instância única; idioma en; retrato.
 * Relatório: /tmp/copiados-teste.txt. Variáveis: COPIADOS_BIN (padrão "copiados"), RETRATO=0, ESTACAO_IDIOMAS.
 */
#include "teste-toque.h"
#include <ctype.h>

static char BIN[300]; static pid_t app;
static Atom GER, HISTA, ESC, APA, LIM, COPIA, UTF8A, PROPA, ATUALA;
static char *H[16]; static int nh; static long ger;
static char MARCA[48];   /* aleatória a cada rodada: um log de processos (top) pode guardar o argv de um grep antigo */

static void le_hist(void) {
    for (int i = 0; i < nh; i++) free(H[i]);
    nh = 0; ger = -1;
    Window dono = XGetSelectionOwner(tt_d, GER); if (dono == None) return;
    XConvertSelection(tt_d, GER, HISTA, PROPA, tt_jan, CurrentTime); XFlush(tt_d);
    XEvent e; int ok = 0;
    for (int i = 0; i < 200 && !ok; i++) { if (XCheckTypedWindowEvent(tt_d, tt_jan, SelectionNotify, &e)) ok = 1; else tt_ms(10); }
    if (!ok || e.xselection.property == None) return;
    Atom t; int f; unsigned long n, r; unsigned char *v = NULL;
    if (XGetWindowProperty(tt_d, tt_jan, PROPA, 0, 1 << 22, True, AnyPropertyType, &t, &f, &n, &r, &v) != Success || !v) return;
    char *s = (char *)v, *fim = s + n; if (*s == 'G') ger = atol(s + 1);
    char *p = memchr(s, 0x1e, n);
    while (p && p < fim && nh < 16) { p++; char *sep = memchr(p, 0x1f, fim - p); if (!sep) break; char *q = memchr(sep + 1, 0x1e, fim - sep - 1); if (!q) q = fim;
        H[nh++] = strndup(sep + 1, q - sep - 1); p = q < fim ? q : NULL; }
    XFree(v);
}
static void manda(Atom tipo, long a, long b) {
    Window dono = XGetSelectionOwner(tt_d, GER); if (dono == None) return;
    XEvent e; memset(&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = dono; e.xclient.format = 32;
    e.xclient.message_type = tipo; e.xclient.data.l[0] = a; e.xclient.data.l[1] = b;
    XSendEvent(tt_d, dono, False, NoEventMask, &e); XSync(tt_d, False);
}
static void copia(const char *t, int secreto) {   /* como o est_copia_dp / est_copia_secreta_dp */
    XChangeProperty(tt_d, tt_raiz, ATUALA, UTF8A, 8, PropModeReplace, (const unsigned char *)t, (int)strlen(t));
    manda(COPIA, secreto, 0);
    /* espera o brisa-texto confirmar (o texto no alto do histórico): com o tablet ocupado, 150 ms fixos deixavam a cópia
       seguinte sobrescrever a raiz antes de o daemon ler (12 cópias → 6 itens, 22/12) */
    int vazio = 1; for (const char *c = t; *c; c++) if (!isspace((unsigned char)*c)) vazio = 0;
    if (secreto || vazio || strlen(t) > 65536) { tt_ms(600); return; }
    for (int i = 0; i < 40; i++) { le_hist(); if (nh > 0 && !strcmp(H[0], t)) return; tt_ms(100); }
}
static int toca(int id) { int x, y; tt_est_le(); if (!tt_zona(id, &x, &y)) return 0; tt_toque(x, y); return 1; }
static pid_t abre(const char *idioma, int fica) {
    char e1[400], e2[64] = "COPIADOS_FICA=0", e3[64] = "ESTACAO_IDIOMA=pt";
    snprintf(e1, sizeof e1, "COPIADOS_ESTADO=%s", tt_estado); if (fica) snprintf(e2, sizeof e2, "COPIADOS_FICA=1");
    if (idioma) snprintf(e3, sizeof e3, "ESTACAO_IDIOMA=%s", idioma);
    char *env[] = {e1, e2, e3, NULL}; char *argv[] = {BIN, NULL};
    unlink(tt_estado);
    pid_t p = tt_lanca(argv, env); tt_app = p; tt_classe = "copiados";
    for (int i = 0; i < 100 && !tt_existe(tt_estado); i++) tt_ms(80);
    tt_ms(700); tt_est_le();
    return p;
}
/* C8b: escolher um texto não tem "voltar" (o painel fica com escolhido=N): reabre o painel, que nasce com escolhido=-1 */
static void reabre(void) { if (app > 0) tt_encerra(app); app = abre(NULL, 1); }
static int alvos_pequenos(char *det, size_t n) {
    int ruins = 0; det[0] = 0;
    for (const char *l = tt_est_buf; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        int id; double cx, cy, w, h;
        if (sscanf(l, "z %d %lf %lf %lf %lf", &id, &cx, &cy, &w, &h) != 5) continue;
        int fora = cx - w / 2 < -2 || cy - h / 2 < -2 || cx + w / 2 > tt_W + 2 || cy + h / 2 > tt_H + 2;
        if (id == 90) continue;
        /* itens cortados pela borda de baixo da lista são recortados (zona_l): só contam os inteiros */
        if ((w < 44 || (h < 44 && cy + h / 2 < tt_est_int("H") - 4) || fora)) { ruins++; size_t k = strlen(det); snprintf(det + k, n - k, " z%d(%.0fx%.0f%s)", id, w, h, fora ? " fora" : ""); }
    }
    return ruins;
}
static pid_t daemon_pid(void) {   /* pid do brisa-texto (pelo /proc) */
    DIR *dd = opendir("/proc"); struct dirent *e; pid_t r = 0;
    while (dd && (e = readdir(dd))) {
        int p = atoi(e->d_name); if (p <= 0) continue;
        char a[64], c[512]; snprintf(a, sizeof a, "/proc/%d/cmdline", p);
        FILE *f = fopen(a, "r"); if (!f) continue; size_t n = fread(c, 1, sizeof c - 1, f); fclose(f); c[n] = 0;
        const char *b = strrchr(c, '/'); b = b ? b + 1 : c;
        if (!strncmp(b, "brisa-texto", 11) && !strstr(b, "teste") && n == strlen(c) + 1) { r = p; break; }   /* sem argumentos = o daemon */
    }
    if (dd) closedir(dd);
    return r;
}

static void roda(void) {
    char det[600], cl[512];
    /* C1 daemon com histórico */
    manda(LIM, 0, 0); tt_ms(200); le_hist();
    if (!tt_passo("C1", "brisa-texto 2.3 responde o histórico (vazio depois de Limpar)", ger >= 0 && nh == 0, "geração=%ld itens=%d", ger, nh)) return;
    /* C2 12 cópias → 10 */
    char t[64];
    for (int i = 1; i <= 12; i++) { snprintf(t, sizeof t, "texto %d %s", i, i == 7 ? MARCA : ""); copia(t, 0); }
    le_hist();
    tt_passo("C2", "12 cópias: guarda só as 10 últimas, a mais nova em cima", nh == 10 && H[0] && !strncmp(H[0], "texto 12", 8) && H[9] && !strncmp(H[9], "texto 3", 7),
             "itens=%d 1º=«%s» último=«%s»", nh, nh ? H[0] : "", nh ? H[nh - 1] : "");
    /* C3 repetida sobe */
    copia("texto 5 ", 0); le_hist();
    int dup = 0; for (int i = 0; i < nh; i++) if (!strcmp(H[i], "texto 5 ")) dup++;
    tt_passo("C3", "copiar de novo um texto antigo: sobe, sem duplicar", nh == 10 && !strcmp(H[0], "texto 5 ") && dup == 1, "1º=«%s» cópias=%d", nh ? H[0] : "", dup);
    /* C4 Copiar de outro app (dono do CLIPBOARD) */
    tt_serve_clip("de outro app\nlinha 2", 1500); tt_ms(400); le_hist();
    tt_passo("C4", "Copiar de outro app (CLIPBOARD) entra no histórico, com a quebra de linha", nh && !strcmp(H[0], "de outro app\nlinha 2"), "1º=«%s»", nh ? H[0] : "");
    /* C5 secreto */
    copia("senha-super-secreta", 1); le_hist(); tt_le_clip(cl, sizeof cl);
    int achou = 0; for (int i = 0; i < nh; i++) if (strstr(H[i], "senha-super")) achou = 1;
    tt_passo("C5", "texto secreto (cofre) vai para o Colar mas não para o histórico", !achou && !strcmp(cl, "senha-super-secreta"), "no histórico=%d colar=«%s»", achou, cl);
    /* C6 texto grande */
    { size_t n = 70 * 1024; char *g = malloc(n + 1); memset(g, 'g', n); g[n] = 0; copia(g, 0); free(g); tt_ms(300); le_hist();
      int grande = 0; for (int i = 0; i < nh; i++) if (strlen(H[i]) > 65536) grande = 1;
      tt_passo("C6", "texto > 64 KB cola, mas não entra no histórico", !grande && nh == 10, "itens=%d", nh); }
    copia("texto final do teste", 0);
    /* C7 painel */
    tt_ms(500); app = abre(NULL, 1);
    /* 22/12: a calibração toca no ponto pedido; embaixo, no tablet, caía num item da lista e o escolhia ("texto 12" voltava
       ao topo e o C7 falhava). No título não escolhe nada */
    tt_calibra(tt_W / 2, 30);
    for (int i = 0; i < 15; i++) { tt_est_le(); if (tt_est_int("itens") == 10 && strstr(tt_est_buf, "item 0 texto final do teste")) break; tt_ms(200); }   /* tablet: a cópia pode chegar depois */
    { char l0[160] = ""; const char *q = strstr(tt_est_buf, "item 0 "); if (q) snprintf(l0, sizeof l0, "%.*s", (int)strcspn(q, "\n"), q);
      le_hist();
      tt_passo("C7", "painel abre e lista os 10 textos", tt_est_int("itens") == 10 && strstr(tt_est_buf, "item 0 texto final do teste") != NULL, "itens=%s «%s»; daemon: %d itens, 1º=«%.40s»", tt_est("itens"), l0, nh, nh ? H[0] : ""); }
    if (getenv("COPIADOS_ATE_C7")) { tt_encerra(app); app = 0; manda(LIM, 0, 0); exit(tt_resumo()); }   /* rodada enxuta (22/12): só até o C7 (24/12: exit, roda() é void) */
    tt_png("painel");
    int r = alvos_pequenos(det, sizeof det);
    tt_passo("C8", "alvos de toque ≥ 44 px e dentro da tela", r == 0, "%s", det);
    tt_passo_fantasma("C8b", "um texto (não vai para o Colar)", 100, 200, "escolhido", "-1", reabre, 1);   /* 23/12 (NO6): est_toque_eh_clique */
    /* C9 tocar no 3º */
    le_hist(); char esperado[256]; snprintf(esperado, sizeof esperado, "%s", nh > 2 ? H[2] : "");
    toca(102); tt_ms(600); le_hist(); tt_le_clip(cl, sizeof cl);
    tt_passo("C9", "tocar no 3º texto: vai para o Colar e sobe para o alto", nh && !strcmp(H[0], esperado) && !strcmp(cl, esperado), "esperado=«%s» colar=«%s» 1º=«%s»", esperado, cl, nh ? H[0] : "");
    tt_est_le();
    tt_passo("C10", "painel atualiza a lista sozinho (alguém copiou)", strstr(tt_est_buf, "item 0 ") && tt_est_int("itens") == 10, "itens=%s", tt_est("itens"));
    /* C11 lixeira no 2º */
    le_hist(); char seg[256]; snprintf(seg, sizeof seg, "%s", nh > 1 ? H[1] : "");
    toca(201); tt_ms(500); le_hist(); tt_est_le();
    int ainda = 0; for (int i = 0; i < nh; i++) if (!strcmp(H[i], seg)) ainda = 1;
    tt_passo("C11", "lixeira tira um texto do histórico", nh == 9 && !ainda && tt_est_int("itens") == 9, "itens=%d (painel %s)", nh, tt_est("itens"));
    /* C12 apagar o atual esvazia o Colar */
    toca(200); tt_ms(500); le_hist(); tt_le_clip(cl, sizeof cl);
    tt_passo("C12", "apagar o texto que está no Colar esvazia a área de transferência", nh == 8 && cl[0] == 0, "itens=%d colar=«%s»", nh, cl);
    /* C13 rolagem */
    tt_est_le(); int rol0 = tt_est_int("rol");
    if (tt_est_int("H") < 8 * 92 + 76) {
        tt_arrasta(tt_W / 2 - 40, tt_H - 60, tt_W / 2 - 40, tt_H / 3, 400); tt_est_le();
        tt_passo("C13", "arrastar o dedo rola a lista", tt_est_int("rol") > rol0, "rol %d → %s", rol0, tt_est("rol"));
        tt_arrasta(tt_W / 2 - 40, tt_H / 3, tt_W / 2 - 40, tt_H - 40, 300);
    } else tt_pula("C13", "arrastar rola a lista", "a lista cabe na tela");
    /* C14 limpar tudo */
    toca(1); tt_ms(300); tt_est_le(); int dlg = tt_est_int("dialogo"); tt_png("confirma");
    toca(3); tt_ms(300); le_hist(); int depois_nao = nh;
    toca(1); tt_ms(300); toca(2); tt_ms(500); le_hist(); tt_est_le();
    tt_passo("C14", "Limpar tudo pede confirmação (Cancelar mantém; Apagar zera)", dlg == 1 && depois_nao == 8 && nh == 0 && tt_est_int("itens") == 0, "diálogo=%d após cancelar=%d depois=%d", dlg, depois_nao, nh);
    tt_png("vazio");
    /* C15 nada no disco */
    { FILE *pf = fopen("/tmp/copiados-teste/marca.pat", "w"); if (pf) { fprintf(pf, "%s\n", MARCA); fclose(pf); } }   /* -f: a marca não vai no argv */
    tt_roda_limpo("find /root /mnt/sd /etc /var /home /tmp -xdev -type f -size -1024k -newer /tmp/copiados-teste/inicio 2>/dev/null | grep -v -- '-teste' | "
                  "while read -r f; do grep -qsF -f /tmp/copiados-teste/marca.pat \"$f\" && echo \"$f\"; done > /tmp/copiados-teste/disco.txt; true");
    char *dk = tt_le_arq("/tmp/copiados-teste/disco.txt");
    tt_passo("C15", "histórico nunca vai para o disco (marca não aparece em /root, /mnt/sd, /etc, /var)", dk && !dk[0], "achado: %s", dk ? dk : "?");
    free(dk);
    /* C16 repouso */
    copia("repouso", 0); tt_ms(1500);
    pid_t dp = daemon_pid();
    long c1 = tt_cpu_ticks(app), d1 = dp ? tt_cpu_ticks(dp) : 0, f1 = tt_forks(); tt_ms(10000);
    long c2 = tt_cpu_ticks(app), d2 = dp ? tt_cpu_ticks(dp) : 0, f2 = tt_forks(), rss = tt_rss_kb(app), drss = dp ? tt_rss_kb(dp) : 0;
    tt_passo("C16", "repouso: painel e brisa-texto com CPU ~0 em 10 s, RAM baixa", c2 - c1 <= 2 && d2 - d1 <= 2 && rss > 0 && rss < 12000,
             "painel %ld tiques, RSS %ld KB; brisa-texto (pid %d) %ld tiques, RSS %ld KB; forks do sistema +%ld", c2 - c1, rss, (int)dp, d2 - d1, drss, f2 - f1);
    /* C17 instância única */
    Window ws[8]; int nw0 = tt_janelas_classe("copiados", ws, 8);
    char *argv[] = {BIN, NULL}; pid_t p2 = tt_lanca(argv, NULL); int saiu = 0;
    for (int i = 0; i < 60 && !saiu; i++) { if (waitpid(p2, NULL, WNOHANG) == p2) saiu = 1; else tt_ms(50); }
    if (!saiu) tt_encerra(p2);
    int nw1 = tt_janelas_classe("copiados", ws, 8);
    tt_passo("C17", "abrir de novo não cria 2ª janela", saiu && nw0 == 1 && nw1 == 1, "saiu=%d janelas %d → %d", saiu, nw0, nw1);
    int ms = tt_encerra(app); app = 0;
    tt_passo("C18", "SIGTERM fecha na hora", ms >= 0 && ms < 1000, "%d ms", ms);
    /* C19 tocar fecha o painel (modo normal) */
    copia("um", 0); copia("dois", 0);
    app = abre(NULL, 0);
    toca(101); int fechou = 0;
    for (int i = 0; i < 40 && !fechou; i++) { if (waitpid(app, NULL, WNOHANG) == app) fechou = 1; else tt_ms(50); }
    tt_le_clip(cl, sizeof cl);
    tt_passo("C19", "uso normal: tocar num texto põe no Colar e fecha o painel", fechou && !strcmp(cl, "um"), "fechou=%d colar=«%s»", fechou, cl);
    if (!fechou) tt_encerra(app);
    app = 0;
    /* C20 idioma */
    app = abre("en", 1);
    Window wn[4]; char *nome = NULL;
    if (tt_janelas_classe("copiados", wn, 4)) XFetchName(tt_d, wn[0], &nome);
    tt_passo("C20", "idioma en: título \"Copied\"", nome && !strcmp(nome, "Copied"), "título=«%s»", nome ? nome : "");
    if (nome) XFree(nome);
    tt_encerra(app); app = 0;
}
static void retrato(void) {
    if (getenv("RETRATO") && !strcmp(getenv("RETRATO"), "0")) { tt_pula("R1", "retrato", "RETRATO=0"); return; }
    if (tt_W < tt_H) {
        app = abre(NULL, 1); char det[400]; int r = alvos_pequenos(det, sizeof det);
        tt_passo("R1", "retrato: abre e os alvos cabem (≥ 44 px)", r == 0 && tt_est_int("W") < tt_est_int("H"), "janela %sx%s%s", tt_est("W"), tt_est("H"), det);
        tt_png("retrato"); tt_encerra(app); app = 0; return;
    }
    if (access("/usr/bin/gira-tela", X_OK)) { tt_pula("R1", "retrato", "sem gira-tela (rode num Xvfb 480x800)"); return; }
    char antes[32] = "normal"; { tt_roda_limpo("gira-tela atual > /tmp/gira-tela-atual 2>/dev/null"); FILE *p = fopen("/tmp/gira-tela-atual", "r"); if (p) { if (fgets(antes, sizeof antes, p)) antes[strcspn(antes, "\n")] = 0; fclose(p); } }
    tt_roda_limpo("gira-tela direita >/dev/null 2>&1"); tt_ms(4000);
    { XWindowAttributes a; XGetWindowAttributes(tt_d, tt_raiz, &a); tt_W = a.width; tt_H = a.height; }
    tt_fim_toque(); if (!getenv("TOQUE")) tt_cria_uinput();
    copia("retrato 1", 0); copia("retrato 2", 0);
    app = abre(NULL, 1); char det[400]; int r = alvos_pequenos(det, sizeof det);
    tt_passo("R1", "retrato: abre e os alvos cabem (≥ 44 px)", tt_W < tt_H && r == 0 && tt_est_int("W") < tt_est_int("H"), "tela %dx%d janela %sx%s%s", tt_W, tt_H, tt_est("W"), tt_est("H"), det);
    tt_png("retrato");
    tt_encerra(app); app = 0;
    char c[80]; snprintf(c, sizeof c, "gira-tela %s >/dev/null 2>&1", antes); tt_roda_limpo(c); tt_ms(3000);
}
static void ao_sair(int s) { (void)s; if (app > 0) tt_encerra(app); tt_fim_toque(); _exit(2); }
int main(void) {
    if (!tt_inicia("copiados")) return 1;
    { FILE *pf = fopen("/tmp/copiados-teste/inicio", "w"); if (pf) fclose(pf); sleep(1); }   /* marca do início (find -newer) */
    srand(time(NULL) ^ getpid()); snprintf(MARCA, sizeof MARCA, "brisa-marca-%08x%04x", (unsigned)rand(), (unsigned)rand() & 0xffff);
    snprintf(BIN, sizeof BIN, "%s", getenv("COPIADOS_BIN") ? getenv("COPIADOS_BIN") : "copiados");
    signal(SIGINT, ao_sair); signal(SIGTERM, ao_sair); signal(SIGHUP, ao_sair);
    GER = XInternAtom(tt_d, "_BRISA_TEXTO", False); HISTA = XInternAtom(tt_d, "_BRISA_TEXTO_HIST", False);
    ESC = XInternAtom(tt_d, "_BRISA_TEXTO_HIST_ESCOLHE", False); APA = XInternAtom(tt_d, "_BRISA_TEXTO_HIST_APAGA", False);
    LIM = XInternAtom(tt_d, "_BRISA_TEXTO_HIST_LIMPA", False); COPIA = XInternAtom(tt_d, "_BRISA_TEXTO_COPIA", False);
    UTF8A = XInternAtom(tt_d, "UTF8_STRING", False); PROPA = XInternAtom(tt_d, "_COPIADOS_TESTE", False); ATUALA = XInternAtom(tt_d, "_ESTACAO_AREA_TRANSF", False);
    (void)ESC;
    Window ja[4];
    if (tt_janelas_classe("copiados", ja, 4)) { tt_anota("ERRO: o Copiados já está aberto; feche antes do teste.\n"); return 1; }
    roda();
    if (app > 0) tt_encerra(app);
    retrato();
    manda(LIM, 0, 0);   /* não deixa os textos do teste no histórico */
    return tt_resumo();
}
