#include "lhwdi.h"
#include <pthread.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static void get_real_user_downloads(char *out_dir, size_t sz, uid_t *out_uid, gid_t *out_gid) {
    const char *sudo_user = getenv("SUDO_USER");
    const char *home = g_get_home_dir();
    *out_uid = getuid();
    *out_gid = getgid();

    if (sudo_user && sudo_user[0] && strcmp(sudo_user, "root") != 0) {
        struct passwd *pw = getpwnam(sudo_user);
        if (pw && pw->pw_dir && pw->pw_dir[0]) {
            home = pw->pw_dir;
            *out_uid = pw->pw_uid;
            *out_gid = pw->pw_gid;
        }
    }

    snprintf(out_dir, sz, "%s/Downloads", home);
    if (mkdir(out_dir, 0755) == 0 && geteuid() == 0 && *out_uid != 0) {
        if (chown(out_dir, *out_uid, *out_gid) != 0) { /* best-effort */ }
    }
}

static void fix_file_ownership(const char *path, uid_t uid, gid_t gid) {
    if (geteuid() == 0 && uid != 0) {
        if (chown(path, uid, gid) != 0) { /* best-effort */ }
    }
}

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t run_native_workload(double duration_sec) {
    uint64_t start = now_ns();
    uint64_t limit = start + (uint64_t)(duration_sec * 1e9);
    uint64_t ops = 0;

    double f1 = 1.000001, f2 = 1.000002, f3 = 1.000003, f4 = 1.000004;
    uint64_t i1 = 0x9E3779B97F4A7C15ULL, i2 = 0xBF58476D1CE4E5B9ULL;

    while (now_ns() < limit) {
        for (int k = 0; k < 4096; k++) {
            f1 = f1 * 1.000000119 + 0.0000003;
            f2 = f2 * 0.999999881 + 0.0000007;
            f3 = f3 * 1.000000238 - 0.0000002;
            f4 = f4 * 0.999999762 + 0.0000005;
            i1 ^= (i1 << 13); i1 ^= (i1 >> 7); i1 ^= (i1 << 17);
            i2 = i2 * 6364136223846793005ULL + 1442695040888963407ULL;
        }
        if (f1 > 1e6) f1 *= 1e-6;
        if (f2 < 1e-6) f2 += 1.0;
        if (f3 > 1e6) f3 *= 1e-6;
        if (f4 < 1e-6) f4 += 1.0;
        ops += 4096;
    }
    volatile double sink = f1 + f2 + f3 + f4 + (double)(i1 ^ i2);
    (void)sink;
    return ops;
}

typedef struct {
    int threads;
    double st;
    double mt;
    double elapsed;
    void (*on_done)(double, double, double, void *);
    void *ud;
} BenchCtx;

static gboolean finish_idle(gpointer data) {
    BenchCtx *ctx = (BenchCtx *)data;
    ctx->on_done(ctx->st, ctx->mt, ctx->elapsed, ctx->ud);
    g_free(ctx);
    return G_SOURCE_REMOVE;
}

static void *mt_worker(void *arg) {
    uint64_t *res = (uint64_t *)arg;
    *res = run_native_workload(2.5);
    return NULL;
}

static void *bench_thread(void *arg) {
    BenchCtx *ctx = (BenchCtx *)arg;
    const double SCALE = 797000.0;

    uint64_t t0 = now_ns();
    uint64_t ops_st = run_native_workload(2.5);
    double el_st = (now_ns() - t0) / 1e9;
    ctx->st = (ops_st / el_st) / SCALE;

    int n = ctx->threads > 0 ? ctx->threads : 1;
    pthread_t *tids = calloc(n, sizeof(pthread_t));
    uint64_t *ops = calloc(n, sizeof(uint64_t));

    uint64_t t1 = now_ns();
    for (int i = 0; i < n; i++) pthread_create(&tids[i], NULL, mt_worker, &ops[i]);
    uint64_t total_mt = 0;
    for (int i = 0; i < n; i++) {
        pthread_join(tids[i], NULL);
        total_mt += ops[i];
    }
    double el_mt = (now_ns() - t1) / 1e9;
    ctx->mt = (total_mt / el_mt) / SCALE;
    ctx->elapsed = el_st + el_mt;

    free(tids);
    free(ops);
    g_idle_add(finish_idle, ctx);
    return NULL;
}

void run_benchmark_async(int num_threads, void (*on_done)(double st, double mt, double sec, void *ud), void *ud) {
    BenchCtx *ctx = g_new0(BenchCtx, 1);
    ctx->threads = num_threads;
    ctx->on_done = on_done;
    ctx->ud = ud;
    pthread_t th;
    pthread_create(&th, NULL, bench_thread, ctx);
    pthread_detach(th);
}

gboolean capture_widget_png(GtkWidget *widget, const char *tab_slug, char *out_path, size_t out_sz) {
    int w = gtk_widget_get_width(widget);
    int h = gtk_widget_get_height(widget);
    if (w <= 10 || h <= 10) return FALSE;

    GdkPaintable *paintable = gtk_widget_paintable_new(widget);
    GtkSnapshot *snapshot = gtk_snapshot_new();
    gdk_paintable_snapshot(paintable, snapshot, w, h);

    GskRenderNode *node = gtk_snapshot_free_to_node(snapshot);
    g_object_unref(paintable);
    if (!node) return FALSE;

    GtkNative *native = gtk_widget_get_native(widget);
    GskRenderer *renderer = gtk_native_get_renderer(native);
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h);
    GdkTexture *tex = gsk_renderer_render_texture(renderer, node, &bounds);
    gsk_render_node_unref(node);
    if (!tex) return FALSE;

    char dl_dir[512];
    uid_t uid;
    gid_t gid;
    get_real_user_downloads(dl_dir, sizeof(dl_dir), &uid, &gid);

    time_t now = time(NULL);
    struct tm *tm_i = localtime(&now);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y%m%d-%H%M%S", tm_i);

    snprintf(out_path, out_sz, "%s/lhwdi-%s-%s.png", dl_dir, tab_slug, ts);
    gboolean ok = gdk_texture_save_to_png(tex, out_path);
    g_object_unref(tex);

    if (ok) fix_file_ownership(out_path, uid, gid);
    return ok;
}

static void write_html_escaped(FILE *f, const char *s) {
    if (!s) return;
    for (; *s; s++) {
        switch (*s) {
            case '&': fputs("&amp;", f); break;
            case '<': fputs("&lt;", f); break;
            case '>': fputs("&gt;", f); break;
            case '"': fputs("&quot;", f); break;
            default: fputc(*s, f); break;
        }
    }
}

gboolean export_report_file(const char *fmt, const CpuStatic *cpu, const BoardStatic *mb,
                            const DynamicTelemetry *dyn, const SpdSlot *slots, int slot_count,
                            char *out_path, size_t out_sz) {
    char dl_dir[512];
    uid_t uid;
    gid_t gid;
    get_real_user_downloads(dl_dir, sizeof(dl_dir), &uid, &gid);

    time_t now = time(NULL);
    struct tm *tm_i = localtime(&now);
    char ts_file[32], ts_human[64];
    strftime(ts_file, sizeof(ts_file), "%Y%m%d-%H%M%S", tm_i);
    strftime(ts_human, sizeof(ts_human), "%Y-%m-%d %H:%M:%S", tm_i);

    snprintf(out_path, out_sz, "%s/lhwdi-%s-%s.%s", dl_dir, mb->hostname, ts_file, fmt);
    FILE *f = fopen(out_path, "w");
    if (!f) return FALSE;

    if (strcmp(fmt, "txt") == 0) {
        fprintf(f, "================================================================================\n");
        fprintf(f, "  LHWDI - LINUX HARDWARE DETECTION & INFORMATION (SYSTEM REPORT)\n");
        fprintf(f, "================================================================================\n");
        fprintf(f, "Generated     : %s\n", ts_human);
        fprintf(f, "Hostname      : %s\n", mb->hostname);
        fprintf(f, "OS / Kernel   : %s\n", mb->os_desc);
        fprintf(f, "Desktop       : %s\n", mb->desktop);
        fprintf(f, "Uptime        : %s\n", mb->uptime);
        fprintf(f, "Compiler      : %s\n\n", mb->gcc_ver);

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[1] PROCESSOR (CPU)\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "Name          : %s\n", cpu->name);
        fprintf(f, "Code Name     : %s\n", cpu->codename);
        fprintf(f, "Lithography   : %s\n", cpu->lithography);
        fprintf(f, "Package       : %s\n", cpu->package);
        fprintf(f, "Vendor        : %s\n", cpu->vendor);
        fprintf(f, "Architecture  : %s\n", cpu->architecture);
        fprintf(f, "Family/Model  : Family %s / Model %s / Stepping %s\n", cpu->family, cpu->model, cpu->stepping);
        fprintf(f, "Topology      : %s Cores / %d Threads\n", cpu->cores, cpu->threads);
        fprintf(f, "Multiplier    : %s\n", dyn->multiplier);
        fprintf(f, "Bus Speed     : %.1f MHz\n", cpu->bus_mhz);
        fprintf(f, "Clock Range   : %.0f MHz - %.0f MHz\n", cpu->min_mhz, cpu->max_mhz);
        fprintf(f, "BogoMIPS      : %s\n", cpu->bogomips);
        fprintf(f, "Instructions  : %s\n\n", cpu->flags);

        if (dyn->core_count > 0) {
            fprintf(f, "Real-Time Core Frequencies:\n");
            for (int i = 0; i < dyn->core_count; i++) {
                fprintf(f, "  Core #%02d : %7.1f MHz%s", i, dyn->core_mhz[i],
                        ((i + 1) % 4 == 0 || i + 1 == dyn->core_count) ? "\n" : "    ");
            }
            fprintf(f, "\n");
        }

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[2] CACHE HIERARCHY\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        for (int i = 0; i < cpu->cache_count; i++) {
            fprintf(f, "  %-18s : %-10s (%s)\n", cpu->caches[i].level, cpu->caches[i].size, cpu->caches[i].ways);
        }
        fprintf(f, "\n");

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[3] MAINBOARD, BIOS & BUS TOPOLOGY (PCIe / USB)\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "Manufacturer  : %s\n", mb->manufacturer);
        fprintf(f, "Model         : %s\n", mb->model);
        fprintf(f, "Revision      : %s\n", mb->version);
        fprintf(f, "BIOS Vendor   : %s\n", mb->bios_vendor);
        fprintf(f, "BIOS Version  : %s\n", mb->bios_version);
        fprintf(f, "BIOS Date     : %s\n", mb->bios_date);

        if (mb->pci_count > 0) {
            fprintf(f, "\nPCI Express Links (%d devices):\n", mb->pci_count);
            for (int i = 0; i < mb->pci_count; i++) {
                fprintf(f, "  [%s] %-18s : %s\n",
                        mb->pci_devs[i].slot, mb->pci_devs[i].link, mb->pci_devs[i].name);
            }
        }
        if (mb->usb_count > 0) {
            fprintf(f, "\nUSB Connected Devices (%d devices):\n", mb->usb_count);
            for (int i = 0; i < mb->usb_count; i++) {
                fprintf(f, "  [%s] %-10s : %s\n",
                        mb->usb_devs[i].bus_dev, mb->usb_devs[i].speed, mb->usb_devs[i].name);
            }
        }
        fprintf(f, "\n");

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[4] SYSTEM MEMORY, CONTROLLER (IMC) & SPD MODULES\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "Total RAM     : %.2f GB\n", dyn->mem_total_gb);
        fprintf(f, "Used RAM      : %.2f GB (%.1f%%)\n", dyn->mem_used_gb, dyn->mem_pct * 100.0);
        fprintf(f, "Available RAM : %.2f GB\n", dyn->mem_avail_gb);
        fprintf(f, "Swap Total    : %.2f GB\n", dyn->swap_total_gb);
        fprintf(f, "DRAM Clock    : %s\n", dyn->imc_mclk);
        fprintf(f, "Uncore (UCLK) : %s\n", dyn->imc_uclk);
        fprintf(f, "Infinity/FCLK : %s\n", dyn->imc_fclk);
        fprintf(f, "Bus Ratio     : %s\n\n", dyn->imc_ratio);

        if (slot_count > 0) {
            for (int i = 0; i < slot_count; i++) {
                const SpdSlot *s = &slots[i];
                if (!s->installed) {
                    fprintf(f, "Slot [%s] : Empty\n", s->locator);
                    continue;
                }
                fprintf(f, "Slot [%s] : %s %s\n", s->locator, s->size, s->type);
                fprintf(f, "  Manufacturer   : %s\n", s->manufacturer);
                fprintf(f, "  Part Number    : %s\n", s->part_number);
                fprintf(f, "  Ranks / Width  : %s | %s\n", s->rank, s->data_width);
                fprintf(f, "  Max Bandwidth  : %s | Active: %s | Voltage: %s\n",
                        s->speed, s->configured_speed, s->voltage);
                if (s->timing_count > 0) {
                    fprintf(f, "  Timings Table  :\n");
                    for (int t = 0; t < s->timing_count; t++) {
                        fprintf(f, "    - %-26s : %s\n", s->timings[t].freq, s->timings[t].timings);
                    }
                }
            }
        } else {
            fprintf(f, "SPD Modules   : Not unlocked (run with sudo or unlock in SPD tab)\n");
        }
        fprintf(f, "\n");

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[5] GRAPHICS ADAPTERS (GPU)\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        for (int i = 0; i < dyn->gpu_count; i++) {
            const GpuInfo *g = &dyn->gpus[i];
            fprintf(f, "Adapter [%s] : %s\n", g->card, g->name);
            fprintf(f, "  Chip / Tech    : %s (%s)\n", g->codename, g->lithography);
            fprintf(f, "  Board Partner  : %s | PCI ID: %s\n", g->subvendor, g->pci_id);
            fprintf(f, "  Kernel Driver  : %s | Bus: %s\n", g->driver, g->pcie);
            fprintf(f, "  VRAM           : %s (%s) | Used: %s\n", g->vram_total, g->vram_vendor, g->vram_used);
            fprintf(f, "  Clocks         : Core %s | Memory %s\n", g->sclk, g->mclk);
            fprintf(f, "  Telemetry      : Load %s | Temp %s | Power %s\n\n", g->busy, g->temp, g->power);
        }

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[6] STORAGE DRIVES, S.M.A.R.T. & PARTITIONS\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        for (int i = 0; i < dyn->drive_count; i++) {
            const DriveInfo *d = &dyn->drives[i];
            fprintf(f, "Drive [%s] : %s (%s)\n", d->device, d->model, d->type);
            fprintf(f, "  Capacity       : %s | Interface: %s\n", d->size, d->interface_str);
            fprintf(f, "  Firmware / SN  : %s | S/N: %s | Temp: %s | State: %s\n",
                    d->firmware, d->serial, d->temp, d->state);
            fprintf(f, "  S.M.A.R.T.     : Health: %s | Written: %s | Power-On: %s\n",
                    d->smart_health, d->smart_tbw, d->smart_hours);
            for (int p = 0; p < d->part_count; p++) {
                if (d->parts[p].used_str[0]) {
                    fprintf(f, "    * /dev/%-10s [%-6s] %9s -> %-18s (Used: %s)\n",
                            d->parts[p].name, d->parts[p].fstype, d->parts[p].size,
                            d->parts[p].mountpoint, d->parts[p].used_str);
                } else {
                    fprintf(f, "    * /dev/%-10s [%-6s] %9s -> %s\n",
                            d->parts[p].name, d->parts[p].fstype, d->parts[p].size,
                            d->parts[p].mountpoint);
                }
            }
            fprintf(f, "\n");
        }

        fprintf(f, "--------------------------------------------------------------------------------\n");
        fprintf(f, "[7] POWER & THERMAL SENSORS (RAPL / HWMON)\n");
        fprintf(f, "--------------------------------------------------------------------------------\n");
        if (dyn->cpu_power_w >= 0.0)
            fprintf(f, "CPU Package Power (RAPL) : %.1f W\n", dyn->cpu_power_w);
        else
            fprintf(f, "CPU Package Power (RAPL) : N/A\n");
        fprintf(f, "GPU Board Power          : %s\n\n", dyn->gpu_count > 0 ? dyn->gpus[0].power : "N/A");
        for (int i = 0; i < dyn->sensor_count; i++) {
            const SensorInfo *sn = &dyn->sensors[i];
            if (sn->crit > 0)
                fprintf(f, "  [%-12s] %-22s : %6.1f C  (Crit: %.0f C)\n", sn->chip, sn->label, sn->temp, sn->crit);
            else
                fprintf(f, "  [%-12s] %-22s : %6.1f C\n", sn->chip, sn->label, sn->temp);
        }
        fprintf(f, "\n================================================================================\n");
    } else {
        /* RELATÓRIO HTML COMPLETO ESTILO CPU-Z VALIDATION */
        fprintf(f, "<!DOCTYPE html><html lang='en'><head><meta charset='UTF-8'>"
                   "<title>LHWDI Validation Report - ");
        write_html_escaped(f, mb->hostname);
        fprintf(f, "</title><style>"
                   "body{font-family:'Segoe UI',system-ui,sans-serif;background:#1d1d22;color:#e6e6ec;margin:0;padding:24px;}"
                   ".container{max-width:920px;margin:auto;background:#25252b;border:1px solid #40404a;border-radius:6px;overflow:hidden;box-shadow:0 8px 28px rgba(0,0,0,.45);}"
                   ".header{background:linear-gradient(90deg,#3b1c57,#6d389e);color:#fff;padding:18px 24px;display:flex;justify-content:space-between;align-items:center;}"
                   ".header h1{margin:0;font-size:18px;}.header .meta{font-size:12px;opacity:.9;text-align:right;}"
                   ".summary{display:grid;grid-template-columns:repeat(4,1fr);gap:10px;padding:16px 24px;background:#1f1f24;border-bottom:1px solid #40404a;}"
                   ".card{background:#2c2c34;border:1px solid #40404a;border-radius:4px;padding:10px 12px;}"
                   ".card .k{font-size:10px;color:#9e9eab;text-transform:uppercase;}.card .v{font-size:13px;font-weight:bold;color:#4da3ff;margin-top:3px;}"
                   ".sec{padding:16px 24px;border-bottom:1px solid #35353f;}"
                   "h2{margin:0 0 10px 0;color:#b280e6;font-size:14px;border-left:4px solid #9d65d1;padding-left:8px;text-transform:uppercase;letter-spacing:.4px;}"
                   "h3{margin:12px 0 6px 0;color:#9e9eab;font-size:12px;text-transform:uppercase;}"
                   "table{width:100%%;border-collapse:collapse;font-size:12px;margin-bottom:8px;}"
                   "th,td{border:1px solid #40404a;padding:6px 10px;text-align:left;vertical-align:top;}"
                   "th{background:#2c2c34;color:#b8b8c4;width:20%%;font-weight:600;}td{background:#1b1b20;}"
                   ".blue{color:#4da3ff;font-weight:bold;}.purple{color:#b280e6;font-weight:bold;}.green{color:#4cd97b;font-weight:bold;}"
                   ".cores{display:grid;grid-template-columns:repeat(4,1fr);gap:5px;margin-top:8px;font-family:monospace;font-size:11px;}"
                   ".core{background:#1b1b20;border:1px solid #40404a;padding:4px 8px;border-radius:3px;display:flex;justify-content:space-between;}"
                   ".flags{font-family:monospace;font-size:11px;color:#b8b8c4;word-break:break-word;}"
                   ".bar-bg{background:#141418;border:1px solid #40404a;height:8px;border-radius:3px;overflow:hidden;margin-top:4px;}"
                   ".bar-fg{background:#9d65d1;height:100%%;}"
                   ".footer{padding:12px 24px;background:#1a1a1f;color:#9e9eab;font-size:11px;display:flex;justify-content:space-between;}"
                   "</style></head><body><div class='container'>");

        fprintf(f, "<div class='header'><div><h1>LHWDI — Hardware Detection &amp; Validation</h1>"
                   "<div style='font-size:12px;opacity:.9;margin-top:3px;'>");
        write_html_escaped(f, mb->os_desc);
        fprintf(f, "</div></div><div class='meta'><b>");
        write_html_escaped(f, mb->hostname);
        fprintf(f, "</b><br>%s<br>Uptime: %s</div></div>", ts_human, mb->uptime);

        /* Summary Cards */
        fprintf(f, "<div class='summary'>"
                   "<div class='card'><div class='k'>Processor</div><div class='v'>");
        write_html_escaped(f, cpu->name);
        fprintf(f, "</div></div><div class='card'><div class='k'>Mainboard</div><div class='v'>");
        write_html_escaped(f, mb->model);
        fprintf(f, "</div></div><div class='card'><div class='k'>Memory</div><div class='v'>%.2f GB (%s)</div></div>"
                   "<div class='card'><div class='k'>Graphics</div><div class='v'>",
                dyn->mem_total_gb, (slot_count > 0 && slots[0].installed) ? slots[0].type : "System RAM");
        write_html_escaped(f, dyn->gpu_count > 0 ? dyn->gpus[0].name : "Integrated");
        fprintf(f, "</div></div></div>");

        /* 1. Processor */
        char rapl_str[32];
        if (dyn->cpu_power_w >= 0.0) snprintf(rapl_str, sizeof(rapl_str), "%.1f W", dyn->cpu_power_w);
        else strcpy(rapl_str, "N/A");

        fprintf(f, "<div class='sec'><h2>1. Processor (CPU)</h2><table>"
                   "<tr><th>Name</th><td colspan='3'><b>");
        write_html_escaped(f, cpu->name);
        fprintf(f, "</b></td></tr>"
                   "<tr><th>Code Name</th><td>");
        write_html_escaped(f, cpu->codename);
        fprintf(f, "</td><th>Technology</th><td class='blue'>");
        write_html_escaped(f, cpu->lithography);
        fprintf(f, "</td></tr><tr><th>Package</th><td>");
        write_html_escaped(f, cpu->package);
        fprintf(f, "</td><th>Architecture</th><td>%s (%s)</td></tr>"
                   "<tr><th>Family / Model</th><td>Family %s / Model %s / Stepping %s</td><th>Topology</th><td><b>%s Cores / %d Threads</b></td></tr>"
                   "<tr><th>Multiplier</th><td class='blue'>%s</td><th>Bus Speed</th><td>%.1f MHz (Range: %.0f - %.0f MHz)</td></tr>"
                   "<tr><th>BogoMIPS</th><td>%s</td><th>Package Power</th><td class='blue'>%s</td></tr>"
                   "<tr><th>Instructions</th><td colspan='3' class='flags'>",
                cpu->architecture, cpu->vendor, cpu->family, cpu->model, cpu->stepping,
                cpu->cores, cpu->threads, dyn->multiplier, cpu->bus_mhz, cpu->min_mhz, cpu->max_mhz,
                cpu->bogomips, rapl_str);
        write_html_escaped(f, cpu->flags);
        fprintf(f, "</td></tr></table>");

        if (dyn->core_count > 0) {
            fprintf(f, "<div class='cores'>");
            for (int i = 0; i < dyn->core_count; i++) {
                fprintf(f, "<div class='core'><span>Core #%d</span><span class='blue'>%.0f MHz</span></div>",
                        i, dyn->core_mhz[i]);
            }
            fprintf(f, "</div>");
        }
        fprintf(f, "</div>");

        /* 2. Caches */
        fprintf(f, "<div class='sec'><h2>2. Cache Hierarchy</h2><table>");
        for (int i = 0; i < cpu->cache_count; i++) {
            fprintf(f, "<tr><th>%s</th><td><b>%s</b> (%s)</td></tr>",
                    cpu->caches[i].level, cpu->caches[i].size, cpu->caches[i].ways);
        }
        fprintf(f, "</table></div>");

        /* 3. Mainboard, BIOS & Bus Topology */
        fprintf(f, "<div class='sec'><h2>3. Mainboard, BIOS &amp; Bus Topology</h2><table>"
                   "<tr><th>Manufacturer</th><td>");
        write_html_escaped(f, mb->manufacturer);
        fprintf(f, "</td><th>Model</th><td><b>");
        write_html_escaped(f, mb->model);
        fprintf(f, "</b> (Rev %s)</td></tr><tr><th>BIOS Vendor</th><td>%s</td><th>BIOS Version / Date</th><td>%s (%s)</td></tr></table>",
                mb->version, mb->bios_vendor, mb->bios_version, mb->bios_date);

        if (mb->pci_count > 0) {
            fprintf(f, "<h3>PCI Express Links (%d devices)</h3><table>", mb->pci_count);
            for (int i = 0; i < mb->pci_count; i++) {
                fprintf(f, "<tr><th>%s</th><td class='blue' style='width:24%%;'>", mb->pci_devs[i].slot);
                write_html_escaped(f, mb->pci_devs[i].link);
                fprintf(f, "</td><td colspan='2'>");
                write_html_escaped(f, mb->pci_devs[i].name);
                fprintf(f, "</td></tr>");
            }
            fprintf(f, "</table>");
        }

        if (mb->usb_count > 0) {
            fprintf(f, "<h3>USB Connected Devices (%d devices)</h3><table>", mb->usb_count);
            for (int i = 0; i < mb->usb_count; i++) {
                fprintf(f, "<tr><th>%s</th><td class='purple' style='width:24%%;'>", mb->usb_devs[i].bus_dev);
                write_html_escaped(f, mb->usb_devs[i].speed);
                fprintf(f, "</td><td colspan='2'>");
                write_html_escaped(f, mb->usb_devs[i].name);
                fprintf(f, "</td></tr>");
            }
            fprintf(f, "</table>");
        }
        fprintf(f, "</div>");

        /* 4. Memory, IMC & SPD */
        fprintf(f, "<div class='sec'><h2>4. System Memory, Controller (IMC) &amp; SPD Modules</h2><table>"
                   "<tr><th>Total RAM</th><td><b>%.2f GB</b></td><th>Used / Available</th><td>%.2f GB (%.1f%%) / %.2f GB</td></tr>"
                   "<tr><th>Swap Total</th><td>%.2f GB</td><th>Installed Slots</th><td>%d</td></tr>"
                   "<tr><th>DRAM Clock (MCLK)</th><td class='blue'>%s</td><th>Uncore Clock (UCLK)</th><td class='blue'>%s</td></tr>"
                   "<tr><th>Infinity / FCLK</th><td class='blue'>%s</td><th>Bus Ratio</th><td class='purple'>%s</td></tr></table>",
                dyn->mem_total_gb, dyn->mem_used_gb, dyn->mem_pct * 100.0, dyn->mem_avail_gb,
                dyn->swap_total_gb, slot_count,
                dyn->imc_mclk, dyn->imc_uclk, dyn->imc_fclk, dyn->imc_ratio);

        for (int i = 0; i < slot_count; i++) {
            const SpdSlot *s = &slots[i];
            if (!s->installed) continue;
            fprintf(f, "<table><tr><th>Slot %s</th><td colspan='3' class='purple'><b>%s (%s)</b> — %s — P/N: %s</td></tr>"
                       "<tr><th>Ranks / Width</th><td>%s | %s</td><th>Clock / Voltage</th><td>Max: %s | Active: %s | %s</td></tr>",
                    s->locator, s->size, s->type, s->manufacturer, s->part_number,
                    s->rank, s->data_width, s->speed, s->configured_speed, s->voltage);
            if (s->timing_count > 0) {
                fprintf(f, "<tr><th>JEDEC / XMP</th><td colspan='3'>");
                for (int t = 0; t < s->timing_count; t++) {
                    fprintf(f, "<span style='display:inline-block;margin-right:16px;'><b>%s:</b> <span class='blue'>%s</span></span>",
                            s->timings[t].freq, s->timings[t].timings);
                }
                fprintf(f, "</td></tr>");
            }
            fprintf(f, "</table>");
        }
        fprintf(f, "</div>");

        /* 5. Graphics */
        fprintf(f, "<div class='sec'><h2>5. Graphics Adapters (GPU)</h2>");
        for (int i = 0; i < dyn->gpu_count; i++) {
            const GpuInfo *g = &dyn->gpus[i];
            fprintf(f, "<table><tr><th>%s</th><td colspan='3'><b>", g->card);
            write_html_escaped(f, g->name);
            fprintf(f, "</b></td></tr>"
                       "<tr><th>GPU Chip</th><td>%s</td><th>Technology</th><td class='blue'>%s</td></tr>"
                       "<tr><th>Board Partner</th><td>%s</td><th>Device ID</th><td>%s</td></tr>"
                       "<tr><th>Kernel Driver</th><td>%s</td><th>Bus Interface</th><td>%s</td></tr>"
                       "<tr><th>Core / Mem Clock</th><td class='blue'>%s / %s</td><th>Load / Temp / Power</th><td>%s | %s | %s</td></tr>"
                       "<tr><th>VRAM</th><td colspan='3'>%s (%s) — Used: %s"
                       "<div class='bar-bg'><div class='bar-fg' style='width:%.1f%%'></div></div></td></tr></table>",
                    g->codename, g->lithography, g->subvendor, g->pci_id, g->driver, g->pcie,
                    g->sclk, g->mclk, g->busy, g->temp, g->power,
                    g->vram_total, g->vram_vendor, g->vram_used, g->vram_pct * 100.0);
        }
        fprintf(f, "</div>");

        /* 6. Storage, S.M.A.R.T. & Partitions */
        fprintf(f, "<div class='sec'><h2>6. Storage Drives, S.M.A.R.T. &amp; Partitions</h2>");
        for (int i = 0; i < dyn->drive_count; i++) {
            const DriveInfo *d = &dyn->drives[i];
            fprintf(f, "<table><tr><th>%s</th><td colspan='3'><b>%s</b> (%s) — %s</td></tr>"
                       "<tr><th>Interface</th><td>%s</td><th>Firmware / Serial</th><td>%s | S/N: %s</td></tr>"
                       "<tr><th>Temperature</th><td class='blue'>%s</td><th>Status</th><td>%s</td></tr>"
                       "<tr><th>S.M.A.R.T. Health</th><td class='green'>%s</td><th>Data Written / Hours</th><td>%s &bull; %s</td></tr>",
                    d->device, d->model, d->type, d->size, d->interface_str,
                    d->firmware, d->serial, d->temp, d->state,
                    d->smart_health, d->smart_tbw, d->smart_hours);
            for (int p = 0; p < d->part_count; p++) {
                if (d->parts[p].used_str[0]) {
                    fprintf(f, "<tr><th>/dev/%s [%s]</th><td colspan='3'>Mount: <b>%s</b> — Size: %s — Used: %s"
                               "<div class='bar-bg'><div class='bar-fg' style='width:%.1f%%'></div></div></td></tr>",
                            d->parts[p].name, d->parts[p].fstype, d->parts[p].mountpoint,
                            d->parts[p].size, d->parts[p].used_str, d->parts[p].used_pct * 100.0);
                } else {
                    fprintf(f, "<tr><th>/dev/%s [%s]</th><td colspan='3'>Mount: <b>%s</b> — Size: %s</td></tr>",
                            d->parts[p].name, d->parts[p].fstype, d->parts[p].mountpoint, d->parts[p].size);
                }
            }
            fprintf(f, "</table>");
        }
        fprintf(f, "</div>");

        /* 7. Sensors */
        fprintf(f, "<div class='sec'><h2>7. Power &amp; Thermal Sensors</h2><table>");
        if (dyn->cpu_power_w >= 0.0)
            fprintf(f, "<tr><th>CPU Package (RAPL)</th><td colspan='3' class='blue'>%.1f W</td></tr>", dyn->cpu_power_w);
        for (int i = 0; i < dyn->sensor_count; i++) {
            const SensorInfo *sn = &dyn->sensors[i];
            fprintf(f, "<tr><th>%s</th><td>%s</td><td colspan='2' class='blue'>%.1f °C",
                    sn->chip, sn->label, sn->temp);
            if (sn->crit > 0) fprintf(f, " <span style='color:#9e9eab;font-weight:normal;'>(Max %.0f °C)</span>", sn->crit);
            fprintf(f, "</td></tr>");
        }
        fprintf(f, "</table></div>");

        fprintf(f, "<div class='footer'><span>Generated by LHWDI Native C/GTK4 Engine</span>"
                   "<span>gandhimartinz.eng.br • %s</span></div></div></body></html>", ts_human);
    }

    fclose(f);
    fix_file_ownership(out_path, uid, gid);
    return TRUE;
}
