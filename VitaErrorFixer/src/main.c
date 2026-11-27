/*
 * Vita Error Fixer
 * Diagnostico y limpieza de errores C2-12828-1 en PS Vita (HENkaku / taiHEN).
 *
 * - Busca los volcados "psp2core-*.psp2dmp" que la Vita guarda en ux0:data/
 * - Intenta identificar que app fallo (leyendo el volcado) y su nombre (param.sfo)
 * - Permite borrar el volcado seleccionado o todos
 *
 * Nota: la fuente por defecto (PGF) se usa sin tildes a proposito.
 */
#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <vita2d.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DUMP_DIR      "ux0:data"
#define MAX_DUMPS     64
#define CHUNK         65536
#define MAX_SCAN      (8 * 1024 * 1024)
#define VISIBLE_ROWS  7

typedef struct {
    char path[320];
    char module[96];
    char title_id[16];
    char app_name[64];
    long long size;
    SceDateTime when;
} CrashDump;

static uint32_t rd32(const unsigned char *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const unsigned char *p) { uint16_t v; memcpy(&v, p, 2); return v; }

static int is_dump_name(const char *name) {
    return strncmp(name, "psp2core-", 9) == 0 && strstr(name, ".psp2d") != NULL;
}

/* Nombre: psp2core-<timestamp>-0x<id>-<modulo>.psp2dmp */
static void parse_module(const char *name, char *out, size_t n) {
    const char *p = strchr(name, '-');
    if (p) p = strchr(p + 1, '-');
    if (p) p = strchr(p + 1, '-');
    if (!p) { snprintf(out, n, "?"); return; }
    snprintf(out, n, "%s", p + 1);
    char *dot = strstr(out, ".psp2d");
    if (dot) *dot = '\0';
}

/* Busca "ux0:app/XXXXXXXXX" dentro del volcado para adivinar la app. */
static int find_title_id(const char *path, char *out) {
    static char buf[CHUNK + 32];
    const char *key = "ux0:app/";
    const int klen = 8;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;

    int keep = 0, found = 0;
    long total = 0;
    while (total < MAX_SCAN && !found) {
        int r = sceIoRead(fd, buf + keep, CHUNK);
        if (r <= 0) break;
        int len = keep + r;
        for (int i = 0; i + klen + 9 <= len; i++) {
            if (memcmp(buf + i, key, klen) != 0) continue;
            const char *t = buf + i + klen;
            int ok = 1;
            for (int j = 0; j < 9; j++) {
                char c = t[j];
                if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) { ok = 0; break; }
            }
            if (ok) { memcpy(out, t, 9); out[9] = '\0'; found = 1; break; }
        }
        keep = len < 16 ? len : 16;
        memmove(buf, buf + len - keep, keep);
        total += r;
    }
    sceIoClose(fd);
    return found;
}

/* Lee TITLE de ux0:app/<id>/sce_sys/param.sfo */
static int read_app_title(const char *tid, char *out, size_t n) {
    static unsigned char sfo[8192];
    char path[128];
    snprintf(path, sizeof(path), "ux0:app/%s/sce_sys/param.sfo", tid);
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;
    memset(sfo, 0, sizeof(sfo));
    int r = sceIoRead(fd, sfo, sizeof(sfo) - 1);
    sceIoClose(fd);
    if (r < 20 || memcmp(sfo, "\0PSF", 4) != 0) return 0;

    uint32_t key_off = rd32(sfo + 8);
    uint32_t data_off = rd32(sfo + 12);
    uint32_t count = rd32(sfo + 16);
    for (uint32_t i = 0; i < count && 20 + (i + 1) * 16 <= (uint32_t)r; i++) {
        const unsigned char *e = sfo + 20 + i * 16;
        uint32_t k = key_off + rd16(e);
        uint32_t d = data_off + rd32(e + 12);
        if (k >= (uint32_t)r || d >= (uint32_t)r) continue;
        if (strcmp((const char *)sfo + k, "TITLE") == 0) {
            snprintf(out, n, "%s", (const char *)sfo + d);
            return 1;
        }
    }
    return 0;
}

static int scan_dumps(CrashDump *list, int max) {
    SceUID dir = sceIoDopen(DUMP_DIR);
    if (dir < 0) return 0;
    int n = 0;
    SceIoDirent ent;
    for (;;) {
        memset(&ent, 0, sizeof(ent));
        if (sceIoDread(dir, &ent) <= 0 || n >= max) break;
        if (SCE_S_ISDIR(ent.d_stat.st_mode) || !is_dump_name(ent.d_name)) continue;

        CrashDump *d = &list[n];
        memset(d, 0, sizeof(*d));
        snprintf(d->path, sizeof(d->path), "%s/%s", DUMP_DIR, ent.d_name);
        parse_module(ent.d_name, d->module, sizeof(d->module));
        d->size = (long long)ent.d_stat.st_size;
        d->when = ent.d_stat.st_mtime;
        if (find_title_id(d->path, d->title_id))
            read_app_title(d->title_id, d->app_name, sizeof(d->app_name));
        n++;
    }
    sceIoDclose(dir);
    return n;
}

int main(void) {
    vita2d_init();
    vita2d_set_clear_color(RGBA8(18, 20, 32, 255));
    vita2d_pgf *pgf = vita2d_load_default_pgf();

    const unsigned int WHITE = RGBA8(255, 255, 255, 255);
    const unsigned int GRAY  = RGBA8(160, 165, 180, 255);
    const unsigned int GREEN = RGBA8(120, 230, 140, 255);
    const unsigned int AMBER = RGBA8(255, 200, 90, 255);

    static CrashDump dumps[MAX_DUMPS];
    int count = scan_dumps(dumps, MAX_DUMPS);
    int sel = 0, top = 0, confirm_all = 0;
    char status[128] = "";

    SceCtrlData pad, old;
    memset(&old, 0, sizeof(old));

    for (;;) {
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int pressed = pad.buttons & ~old.buttons;
        old = pad;

        if (pressed && !(pressed & SCE_CTRL_SQUARE)) confirm_all = 0;
        if (pressed & SCE_CTRL_START) break;
        if ((pressed & SCE_CTRL_DOWN) && sel < count - 1) sel++;
        if ((pressed & SCE_CTRL_UP) && sel > 0) sel--;

        if (pressed & SCE_CTRL_TRIANGLE) {
            count = scan_dumps(dumps, MAX_DUMPS);
            sel = top = 0;
            snprintf(status, sizeof(status), "Lista actualizada.");
        }
        if ((pressed & SCE_CTRL_CROSS) && count > 0) {
            if (sceIoRemove(dumps[sel].path) >= 0)
                snprintf(status, sizeof(status), "Volcado borrado.");
            else
                snprintf(status, sizeof(status), "No se pudo borrar el volcado.");
            count = scan_dumps(dumps, MAX_DUMPS);
            if (sel >= count) sel = count > 0 ? count - 1 : 0;
        }
        if ((pressed & SCE_CTRL_SQUARE) && count > 0) {
            if (!confirm_all) {
                confirm_all = 1;
                snprintf(status, sizeof(status), "Pulsa Cuadrado otra vez para borrar TODOS los volcados.");
            } else {
                int ok = 0;
                for (int i = 0; i < count; i++)
                    if (sceIoRemove(dumps[i].path) >= 0) ok++;
                confirm_all = 0;
                snprintf(status, sizeof(status), "Borrados %d volcado(s).", ok);
                count = scan_dumps(dumps, MAX_DUMPS);
                sel = top = 0;
            }
        }

        if (sel < top) top = sel;
        if (sel >= top + VISIBLE_ROWS) top = sel - VISIBLE_ROWS + 1;

        vita2d_start_drawing();
        vita2d_clear_screen();

        vita2d_pgf_draw_text(pgf, 20, 36, WHITE, 1.4f, "Vita Error Fixer  -  C2-12828-1");

        if (count == 0) {
            vita2d_pgf_draw_text(pgf, 20, 100, GREEN, 1.0f, "No hay volcados de error en ux0:data. Todo limpio.");
        } else {
            for (int i = top; i < count && i < top + VISIBLE_ROWS; i++) {
                int y = 84 + (i - top) * 30;
                const char *who = dumps[i].app_name[0] ? dumps[i].app_name : dumps[i].module;
                vita2d_pgf_draw_textf(pgf, 20, y, i == sel ? AMBER : GRAY, 1.0f,
                                      "%s %d. %s", i == sel ? ">" : " ", i + 1, who);
            }

            const CrashDump *d = &dumps[sel];
            int y = 330;
            vita2d_pgf_draw_textf(pgf, 20, y, WHITE, 0.95f, "Modulo: %s", d->module);
            vita2d_pgf_draw_textf(pgf, 20, y + 28, WHITE, 0.95f, "App: %s (%s)",
                                  d->app_name[0] ? d->app_name : "desconocida",
                                  d->title_id[0] ? d->title_id : "?");
            vita2d_pgf_draw_textf(pgf, 20, y + 56, WHITE, 0.95f, "Fecha: %04d-%02d-%02d %02d:%02d   Tamano: %lld KB",
                                  d->when.year, d->when.month, d->when.day, d->when.hour, d->when.minute,
                                  d->size / 1024);
            if (d->app_name[0])
                vita2d_pgf_draw_textf(pgf, 20, y + 84, GREEN, 0.9f,
                                      "Consejo: reinstala \"%s\". Si se repite: Modo Seguro > Reconstruir BD y revisa la tarjeta.",
                                      d->app_name);
            else
                vita2d_pgf_draw_text(pgf, 20, y + 84, GREEN, 0.9f,
                                     "Consejo: no se pudo identificar la app. Reinstala la que usabas al fallar.");
        }

        if (status[0]) vita2d_pgf_draw_text(pgf, 20, 500, AMBER, 0.9f, status);
        vita2d_pgf_draw_text(pgf, 20, 530, GRAY, 0.85f,
                             "Arriba/Abajo: elegir   X: borrar   Cuadrado: borrar todos   Triangulo: actualizar   START: salir");

        vita2d_end_drawing();
        vita2d_swap_buffers();
    }

    vita2d_fini();
    vita2d_free_pgf(pgf);
    sceKernelExitProcess(0);
    return 0;
}
