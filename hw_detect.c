#define _GNU_SOURCE
#include "lhwdi.h"
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>

static int read_file_str(const char *path, char *buf, size_t sz) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t n = fread(buf, 1, sz - 1, f);
    fclose(f);
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ' || buf[n - 1] == '\0'))
        buf[--n] = '\0';
    return n > 0;
}

static long long read_file_ll(const char *path, long long fallback) {
    char buf[64];
    if (!read_file_str(path, buf, sizeof(buf))) return fallback;
    char *end = NULL;
    long long v = strtoll(buf, &end, 10);
    return (end != buf) ? v : fallback;
}

static int is_arm_arch(void) {
    struct utsname u;
    if (uname(&u) != 0) return 0;
    return (strstr(u.machine, "aarch64") || strstr(u.machine, "arm"));
}

static void normalize_hw_name(const char *in, char *out, size_t sz) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < sz; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '+' || c == '-') out[j++] = (char)tolower(c);
        else out[j++] = ' ';
    }
    out[j] = '\0';
}

static int has_token(const char *norm, const char *kw) {
    size_t klen = strlen(kw);
    const char *p = norm;
    while ((p = strstr(p, kw)) != NULL) {
        int left_ok  = (p == norm || p[-1] == ' ');
        int right_ok = (p[klen] == '\0' || p[klen] == ' ');
        if (klen <= 2) {
            if (left_ok && right_ok) return 1;
        } else {
            return 1;
        }
        p += klen;
    }
    return 0;
}

gboolean resolve_logo_path(const char *hw_name, const char *hw_type, char *out_path, size_t out_sz) {
    if (!hw_name || !hw_name[0] || strcmp(hw_name, "-") == 0) return FALSE;

    char norm[512];
    normalize_hw_name(hw_name, norm, sizeof(norm));

    FILE *f = fopen("static/logos/logos_index.json", "r");
    if (f) {
        fseek(f, 0, SEEK_END);
        long fsize = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *json = malloc(fsize + 1);
        if (json) {
            size_t nr = fread(json, 1, fsize, f);
            json[nr] = '\0';

            char section_key[32];
            snprintf(section_key, sizeof(section_key), "\"%s\"", hw_type);
            char *sec = strstr(json, section_key);
            if (!sec) sec = json;

            char best_file[128] = {0};
            int best_score = 0;

            char *cur = sec;
            while ((cur = strstr(cur, "\"file\"")) != NULL) {
                char *q1 = strchr(cur + 6, '"');
                if (!q1) break;
                char *q2 = strchr(q1 + 1, '"');
                if (!q2) break;

                char fname[128] = {0};
                size_t flen = (size_t)(q2 - (q1 + 1));
                if (flen < sizeof(fname)) memcpy(fname, q1 + 1, flen);

                char *obj_end = strchr(q2, '}');
                char *kw_pos = strstr(q2, "\"keywords\"");
                if (kw_pos && (!obj_end || kw_pos < obj_end)) {
                    char *b1 = strchr(kw_pos, '[');
                    char *b2 = b1 ? strchr(b1, ']') : NULL;
                    if (b1 && b2) {
                        int all_ok = 1, score = 0;
                        char *kp = b1 + 1;
                        while (kp < b2) {
                            char *kq1 = strchr(kp, '"');
                            if (!kq1 || kq1 >= b2) break;
                            char *kq2 = strchr(kq1 + 1, '"');
                            if (!kq2 || kq2 >= b2) break;
                            char kw[64] = {0};
                            size_t kl = (size_t)(kq2 - (kq1 + 1));
                            if (kl < sizeof(kw)) memcpy(kw, kq1 + 1, kl);
                            score++;
                            if (!has_token(norm, kw)) all_ok = 0;
                            kp = kq2 + 1;
                        }
                        if (all_ok && score > best_score) {
                            best_score = score;
                            snprintf(best_file, sizeof(best_file), "%s", fname);
                        }
                    }
                }
                cur = q2 + 1;
            }
            free(json);

            if (best_file[0]) {
                snprintf(out_path, out_sz, "static/logos/%s", best_file);
                fclose(f);
                return g_file_test(out_path, G_FILE_TEST_EXISTS);
            }
        }
        fclose(f);
    }

    const char *fb = NULL;
    if (strstr(norm, "ryzen") || strstr(norm, "amd") || strstr(norm, "radeon"))
        fb = (strcmp(hw_type, "gpu") == 0) ? "static/logos/gpu_amd_radeon.png" : "static/logos/cpu_amd_ryzen.png";
    else if (strstr(norm, "nvidia") || strstr(norm, "geforce") || strstr(norm, "rtx") || strstr(norm, "gtx"))
        fb = "static/logos/gpu_nvidia_geforce.png";
    else if (strstr(norm, "intel") || strstr(norm, "arc"))
        fb = (strcmp(hw_type, "gpu") == 0) ? "static/logos/gpu_intel_arc.png" : "static/logos/cpu_intel_inside.png";
    else if (strstr(norm, "rockchip"))
        fb = "static/logos/soc_rockchip.png";
    else if (strstr(norm, "arm") || strstr(norm, "mali"))
        fb = "static/logos/soc_arm.png";

    if (fb && g_file_test(fb, G_FILE_TEST_EXISTS)) {
        snprintf(out_path, out_sz, "%s", fb);
        return TRUE;
    }
    return FALSE;
}

static void infer_cpu_specs(CpuStatic *cpu) {
    int fam = atoi(cpu->family);
    int mod = atoi(cpu->model);
    snprintf(cpu->codename, sizeof(cpu->codename), "Family %d Model %d", fam, mod);
    strcpy(cpu->lithography, "N/A");
    strcpy(cpu->package, "N/A");

    if (strcmp(cpu->vendor, "AuthenticAMD") == 0) {
        if (fam == 23) {
            strcpy(cpu->lithography, "14 nm / 7 nm");
            strcpy(cpu->package, "Socket AM4 (PGA 1331)");
            if (mod == 113) { strcpy(cpu->codename, "Matisse (Zen 2)"); strcpy(cpu->lithography, "7 nm"); }
            else if (mod == 96 || mod == 104) { strcpy(cpu->codename, "Renoir / Lucienne (Zen 2)"); strcpy(cpu->lithography, "7 nm"); strcpy(cpu->package, "Socket FP6 (BGA)"); }
            else if (mod == 8) { strcpy(cpu->codename, "Pinnacle Ridge (Zen+)"); strcpy(cpu->lithography, "12 nm"); }
            else if (mod == 1) { strcpy(cpu->codename, "Summit Ridge (Zen)"); strcpy(cpu->lithography, "14 nm"); }
        } else if (fam == 25) {
            strcpy(cpu->lithography, "7 nm / 5 nm");
            strcpy(cpu->package, "Socket AM4 (PGA 1331)");
            if (mod == 33) { strcpy(cpu->codename, "Vermeer (Zen 3)"); strcpy(cpu->lithography, "7 nm"); }
            else if (mod == 80) { strcpy(cpu->codename, "Cezanne / Barcelo (Zen 3)"); strcpy(cpu->lithography, "7 nm"); }
            else if (mod == 97) { strcpy(cpu->codename, "Raphael (Zen 4)"); strcpy(cpu->lithography, "5 nm"); strcpy(cpu->package, "Socket AM5 (LGA 1718)"); }
            else if (mod == 116 || mod == 117) { strcpy(cpu->codename, "Phoenix / Hawk Point (Zen 4)"); strcpy(cpu->lithography, "4 nm"); strcpy(cpu->package, "Socket FP7 / FP8"); }
        } else if (fam == 26) {
            strcpy(cpu->codename, "Granite Ridge / Strix (Zen 5)");
            strcpy(cpu->lithography, "4 nm");
            strcpy(cpu->package, "Socket AM5 (LGA 1718)");
        }
    } else if (strcmp(cpu->vendor, "GenuineIntel") == 0 && fam == 6) {
        if (mod == 151 || mod == 154) { strcpy(cpu->codename, "Alder Lake"); strcpy(cpu->lithography, "Intel 7 (10 nm)"); strcpy(cpu->package, "Socket LGA 1700"); }
        else if (mod == 183 || mod == 186 || mod == 191) { strcpy(cpu->codename, "Raptor Lake"); strcpy(cpu->lithography, "Intel 7 (10 nm)"); strcpy(cpu->package, "Socket LGA 1700"); }
        else if (mod == 170 || mod == 172) { strcpy(cpu->codename, "Meteor Lake"); strcpy(cpu->lithography, "Intel 4 (7 nm)"); strcpy(cpu->package, "FCBGA 2049"); }
        else if (mod == 197 || mod == 198) { strcpy(cpu->codename, "Arrow Lake"); strcpy(cpu->lithography, "TSMC N3B (3 nm)"); strcpy(cpu->package, "Socket LGA 1851"); }
        else if (mod == 165 || mod == 167) { strcpy(cpu->codename, "Comet / Rocket Lake"); strcpy(cpu->lithography, "14 nm"); strcpy(cpu->package, "Socket LGA 1200"); }
        else if (mod == 142 || mod == 158) { strcpy(cpu->codename, "Kaby / Coffee Lake"); strcpy(cpu->lithography, "14 nm"); strcpy(cpu->package, "Socket LGA 1151"); }
    }
}

static void infer_gpu_specs(const char *pci_id, const char *name, GpuInfo *g) {
    char id_l[32] = {0}, name_l[256] = {0};
    normalize_hw_name(pci_id, id_l, sizeof(id_l));
    normalize_hw_name(name, name_l, sizeof(name_l));

    if (strstr(pci_id, "1002:7550")) { strcpy(g->codename, "Navi 48 (RDNA 4)"); strcpy(g->lithography, "4 nm (TSMC N4P)"); return; }
    if (strstr(pci_id, "1002:7590")) { strcpy(g->codename, "Navi 44 (RDNA 4)"); strcpy(g->lithography, "4 nm (TSMC N4P)"); return; }
    if (strstr(pci_id, "1002:744c")) { strcpy(g->codename, "Navi 31 (RDNA 3)"); strcpy(g->lithography, "5 nm / 6 nm"); return; }
    if (strstr(pci_id, "1002:73bf")) { strcpy(g->codename, "Navi 21 (RDNA 2)"); strcpy(g->lithography, "7 nm"); return; }
    if (strstr(name_l, "rx 90") || strstr(name_l, "navi 4")) { strcpy(g->codename, "RDNA 4"); strcpy(g->lithography, "4 nm (TSMC N4P)"); return; }
    if (strstr(name_l, "rx 7")) { strcpy(g->codename, "RDNA 3"); strcpy(g->lithography, "5 nm / 6 nm"); return; }
    if (strstr(name_l, "rx 6")) { strcpy(g->codename, "RDNA 2"); strcpy(g->lithography, "7 nm"); return; }
    if (strstr(name_l, "rtx 50")) { strcpy(g->codename, "Blackwell"); strcpy(g->lithography, "4 nm (TSMC 4NP)"); return; }
    if (strstr(name_l, "rtx 40")) { strcpy(g->codename, "Ada Lovelace"); strcpy(g->lithography, "4 nm (TSMC 4N)"); return; }
    if (strstr(name_l, "rtx 30")) { strcpy(g->codename, "Ampere"); strcpy(g->lithography, "8 nm"); return; }
    strcpy(g->codename, "N/A");
    strcpy(g->lithography, "N/A");
}

static void scan_pcie_and_usb(BoardStatic *mb) {
    mb->pci_count = 0;
    DIR *dp = opendir("/sys/bus/pci/devices");
    if (dp) {
        struct dirent *ent;
        while ((ent = readdir(dp)) && mb->pci_count < MAX_PCI_DEVS) {
            if (ent->d_name[0] == '.') continue;
            char base[256], p_cwid[300], p_mwid[300], p_cspd[300];
            snprintf(base, sizeof(base), "/sys/bus/pci/devices/%s", ent->d_name);
            snprintf(p_cwid, sizeof(p_cwid), "%s/current_link_width", base);
            snprintf(p_mwid, sizeof(p_mwid), "%s/max_link_width", base);
            snprintf(p_cspd, sizeof(p_cspd), "%s/current_link_speed", base);

            char cwid[24] = {0}, mwid[24] = {0}, cspd[48] = {0};
            if (!read_file_str(p_cwid, cwid, sizeof(cwid))) continue;
            read_file_str(p_mwid, mwid, sizeof(mwid));
            read_file_str(p_cspd, cspd, sizeof(cspd));

            PciDeviceInfo *pi = &mb->pci_devs[mb->pci_count++];
            snprintf(pi->slot, sizeof(pi->slot), "%s", ent->d_name);
            snprintf(pi->link, sizeof(pi->link), "x%s @ x%s (%s)", mwid[0] ? mwid : cwid, cwid, cspd[0] ? cspd : "PCIe");
            snprintf(pi->name, sizeof(pi->name), "PCI Device %s", ent->d_name);

            char cmd[128], out[256];
            snprintf(cmd, sizeof(cmd), "lspci -s %s 2>/dev/null", ent->d_name);
            FILE *lp = popen(cmd, "r");
            if (lp) {
                if (fgets(out, sizeof(out), lp)) {
                    char *c = strstr(out, ": ");
                    if (c) {
                        c += 2;
                        c[strcspn(c, "\r\n")] = '\0';
                        snprintf(pi->name, sizeof(pi->name), "%s", c);
                    }
                }
                pclose(lp);
            }
        }
        closedir(dp);
    }

    mb->usb_count = 0;
    DIR *du = opendir("/sys/bus/usb/devices");
    if (du) {
        struct dirent *ent;
        while ((ent = readdir(du)) && mb->usb_count < MAX_USB_DEVS) {
            if (ent->d_name[0] == '.' || strchr(ent->d_name, ':')) continue;
            char base[256], p_prod[300], p_mfr[300], p_spd[300], p_bus[300], p_dev[300];
            snprintf(base, sizeof(base), "/sys/bus/usb/devices/%s", ent->d_name);
            snprintf(p_prod, sizeof(p_prod), "%s/product", base);
            snprintf(p_mfr,  sizeof(p_mfr),  "%s/manufacturer", base);
            snprintf(p_spd,  sizeof(p_spd),  "%s/speed", base);
            snprintf(p_bus,  sizeof(p_bus),  "%s/busnum", base);
            snprintf(p_dev,  sizeof(p_dev),  "%s/devnum", base);

            char prod[128] = {0}, mfr[96] = {0}, spd[24] = {0};
            if (!read_file_str(p_prod, prod, sizeof(prod))) continue;
            read_file_str(p_mfr, mfr, sizeof(mfr));
            read_file_str(p_spd, spd, sizeof(spd));
            long long busn = read_file_ll(p_bus, 0);
            long long devn = read_file_ll(p_dev, 0);

            UsbDeviceInfo *ui = &mb->usb_devs[mb->usb_count++];
            snprintf(ui->bus_dev, sizeof(ui->bus_dev), "Bus %02lld Dev %02lld", busn, devn);
            if (mfr[0] && strncasecmp(prod, mfr, strlen(mfr)) != 0)
                snprintf(ui->name, sizeof(ui->name), "%s %s", mfr, prod);
            else
                snprintf(ui->name, sizeof(ui->name), "%s", prod);

            if (spd[0]) {
                double mbps = atof(spd);
                if (mbps >= 1000.0) snprintf(ui->speed, sizeof(ui->speed), "%.0f Gbps", mbps / 1000.0);
                else snprintf(ui->speed, sizeof(ui->speed), "%.0f Mbps", mbps);
            } else {
                strcpy(ui->speed, "USB");
            }
        }
        closedir(du);
    }
}

void collect_static_info(CpuStatic *cpu, BoardStatic *mb) {
    memset(cpu, 0, sizeof(*cpu));
    memset(mb, 0, sizeof(*mb));

    struct utsname u;
    uname(&u);
    snprintf(cpu->architecture, sizeof(cpu->architecture), "%s", u.machine);
    snprintf(mb->hostname, sizeof(mb->hostname), "%s", u.nodename);
    snprintf(mb->kernel, sizeof(mb->kernel), "%s %s", u.sysname, u.release);
    cpu->bus_mhz = is_arm_arch() ? 24.0 : 100.0;

    strcpy(cpu->name, "Unknown Processor");
    strcpy(cpu->vendor, is_arm_arch() ? "ARM SoC" : "Unknown");
    strcpy(cpu->family, "N/A");
    strcpy(cpu->model, "N/A");
    strcpy(cpu->stepping, "N/A");
    strcpy(cpu->cores, "N/A");
    strcpy(cpu->bogomips, "N/A");

    FILE *f = fopen("/proc/cpuinfo", "r");
    if (f) {
        char line[2048];
        int threads = 0;
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "processor", 9) == 0) threads++;
            char *colon = strchr(line, ':');
            if (!colon) continue;
            *colon = '\0';
            char *val = colon + 1;
            while (*val == ' ' || *val == '\t') val++;
            val[strcspn(val, "\r\n")] = '\0';

            if (strstr(line, "model name")) snprintf(cpu->name, sizeof(cpu->name), "%s", val);
            else if (strstr(line, "vendor_id")) snprintf(cpu->vendor, sizeof(cpu->vendor), "%s", val);
            else if (strstr(line, "cpu family")) snprintf(cpu->family, sizeof(cpu->family), "%s", val);
            else if (strncmp(line, "model", 5) == 0 && !strstr(line, "name")) snprintf(cpu->model, sizeof(cpu->model), "%s", val);
            else if (strstr(line, "stepping")) snprintf(cpu->stepping, sizeof(cpu->stepping), "%s", val);
            else if (strstr(line, "cpu cores")) snprintf(cpu->cores, sizeof(cpu->cores), "%s", val);
            else if (strcasestr(line, "bogomips")) snprintf(cpu->bogomips, sizeof(cpu->bogomips), "%s", val);
            else if (strstr(line, "flags") || strstr(line, "Features")) snprintf(cpu->flags, sizeof(cpu->flags), "%s", val);
        }
        fclose(f);
        cpu->threads = threads > 0 ? threads : sysconf(_SC_NPROCESSORS_ONLN);
    }

    if (is_arm_arch()) {
        char dt_model[256] = {0};
        if (read_file_str("/proc/device-tree/model", dt_model, sizeof(dt_model)))
            snprintf(cpu->name, sizeof(cpu->name), "%s", dt_model);
        strcpy(cpu->codename, "ARMv8 / ARMv9 SoC");
        strcpy(cpu->lithography, "SoC Integrated");
        strcpy(cpu->package, "BGA (Embedded SoC)");
        snprintf(cpu->cores, sizeof(cpu->cores), "%d", cpu->threads);
    } else {
        infer_cpu_specs(cpu);
        if (strcmp(cpu->cores, "N/A") == 0) snprintf(cpu->cores, sizeof(cpu->cores), "%d", cpu->threads);
    }

    double min_f = 1e9, max_f = 0;
    for (int i = 0; i < MAX_CORES; i++) {
        char pmin[128], pmax[128];
        snprintf(pmin, sizeof(pmin), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_min_freq", i);
        snprintf(pmax, sizeof(pmax), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", i);
        long long vmin = read_file_ll(pmin, -1);
        long long vmax = read_file_ll(pmax, -1);
        if (vmin > 0 && vmin / 1000.0 < min_f) min_f = vmin / 1000.0;
        if (vmax > 0 && vmax / 1000.0 > max_f) max_f = vmax / 1000.0;
    }
    cpu->min_mhz = (min_f < 1e8) ? min_f : 0.0;
    cpu->max_mhz = max_f;

    for (int i = 0; i < MAX_CACHES; i++) {
        char base[128], p[160], lvl[16], ctype[32], sz[32], ways[16];
        snprintf(base, sizeof(base), "/sys/devices/system/cpu/cpu0/cache/index%d", i);
        snprintf(p, sizeof(p), "%s/level", base);
        if (!read_file_str(p, lvl, sizeof(lvl))) break;
        snprintf(p, sizeof(p), "%s/type", base);
        read_file_str(p, ctype, sizeof(ctype));
        snprintf(p, sizeof(p), "%s/size", base);
        read_file_str(p, sz, sizeof(sz));
        snprintf(p, sizeof(p), "%s/ways_of_associativity", base);
        if (!read_file_str(p, ways, sizeof(ways))) strcpy(ways, "N/A");

        CacheInfo *c = &cpu->caches[cpu->cache_count++];
        snprintf(c->level, sizeof(c->level), "L%s %s", lvl, ctype);
        snprintf(c->size, sizeof(c->size), "%s", sz);
        snprintf(c->ways, sizeof(c->ways), "%s-way", ways);
    }

    if (!read_file_str("/sys/devices/virtual/dmi/id/board_vendor", mb->manufacturer, sizeof(mb->manufacturer)))
        strcpy(mb->manufacturer, is_arm_arch() ? cpu->vendor : "N/A");
    if (!read_file_str("/sys/devices/virtual/dmi/id/board_name", mb->model, sizeof(mb->model))) {
        if (!read_file_str("/proc/device-tree/model", mb->model, sizeof(mb->model)))
            strcpy(mb->model, "N/A");
    }
    if (!read_file_str("/sys/devices/virtual/dmi/id/board_version", mb->version, sizeof(mb->version)))
        strcpy(mb->version, "N/A");
    if (!read_file_str("/sys/devices/virtual/dmi/id/bios_vendor", mb->bios_vendor, sizeof(mb->bios_vendor)))
        strcpy(mb->bios_vendor, is_arm_arch() ? "U-Boot / Device Tree" : "N/A");
    if (!read_file_str("/sys/devices/virtual/dmi/id/bios_version", mb->bios_version, sizeof(mb->bios_version)))
        strcpy(mb->bios_version, "N/A");
    if (!read_file_str("/sys/devices/virtual/dmi/id/bios_date", mb->bios_date, sizeof(mb->bios_date)))
        strcpy(mb->bios_date, "N/A");

    strcpy(mb->os_desc, "Linux");
    FILE *os_f = fopen("/etc/os-release", "r");
    if (os_f) {
        char line[256];
        while (fgets(line, sizeof(line), os_f)) {
            if (strncmp(line, "PRETTY_NAME=", 12) == 0) {
                char *v = line + 12;
                if (*v == '"') v++;
                v[strcspn(v, "\"\r\n")] = '\0';
                snprintf(mb->os_desc, sizeof(mb->os_desc), "%s • Kernel %s", v, u.release);
                break;
            }
        }
        fclose(os_f);
    }

    strcpy(mb->uptime, "N/A");
    char up_buf[64];
    if (read_file_str("/proc/uptime", up_buf, sizeof(up_buf))) {
        long secs = atol(up_buf);
        long d = secs / 86400, h = (secs % 86400) / 3600, m = (secs % 3600) / 60;
        if (d > 0) snprintf(mb->uptime, sizeof(mb->uptime), "%ldd %02ldh %02ldm", d, h, m);
        else snprintf(mb->uptime, sizeof(mb->uptime), "%02ldh %02ldm", h, m);
    }

    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    const char *sess = getenv("XDG_SESSION_TYPE");
    snprintf(mb->desktop, sizeof(mb->desktop), "%s • %s (%s)",
             mb->hostname, desk ? desk : "Linux", sess ? sess : "native");

    strcpy(mb->gcc_ver, "N/A");
    FILE *gp = popen("gcc --version 2>/dev/null", "r");
    if (gp) {
        if (fgets(mb->gcc_ver, sizeof(mb->gcc_ver), gp))
            mb->gcc_ver[strcspn(mb->gcc_ver, "\r\n")] = '\0';
        pclose(gp);
    }

    scan_pcie_and_usb(mb);
}

static double sample_rapl_watts(void) {
    static long long prev_uj = -1;
    static gint64 prev_us = 0;

    long long cur_uj = read_file_ll("/sys/class/powercap/intel-rapl:0/energy_uj", -1);
    if (cur_uj < 0) return -1.0;

    gint64 now_us = g_get_monotonic_time();
    double watts = -1.0;
    if (prev_uj >= 0 && cur_uj >= prev_uj && now_us > prev_us) {
        double dt = (now_us - prev_us) / 1e6;
        double dj = (cur_uj - prev_uj) / 1e6;
        watts = dj / dt;
    }
    prev_uj = cur_uj;
    prev_us = now_us;
    return watts;
}

static void detect_imc_clocks(DynamicTelemetry *dyn) {
    strcpy(dyn->imc_mclk, "N/A");
    strcpy(dyn->imc_uclk, "N/A");
    strcpy(dyn->imc_fclk, "N/A");
    strcpy(dyn->imc_ratio, "N/A");

    /* 1. Tenta sysfs amd_pmc / smu / devfreq (ARM LPDDR) */
    long long df_hz = read_file_ll("/sys/class/devfreq/dmc/cur_freq", -1);
    if (df_hz > 0) {
        double mhz = df_hz / 1e6;
        snprintf(dyn->imc_mclk, sizeof(dyn->imc_mclk), "%.0f MHz (DDR-%.0f)", mhz, mhz * 2.0);
        snprintf(dyn->imc_uclk, sizeof(dyn->imc_uclk), "%.0f MHz", mhz);
        snprintf(dyn->imc_fclk, sizeof(dyn->imc_fclk), "%.0f MHz", mhz);
        strcpy(dyn->imc_ratio, "1:1 (SoC DMC)");
        return;
    }

    /* 2. Tenta dmidecode -t 17 cacheado (sem prompt) para velocidade configurada */
    static int cached_mt = -2;
    if (cached_mt == -2) {
        cached_mt = 0;
        const char *cmd = (geteuid() == 0)
            ? "/usr/sbin/dmidecode -t 17 2>/dev/null"
            : "sudo -n /usr/sbin/dmidecode -t 17 2>/dev/null";
        FILE *p = popen(cmd, "r");
        if (p) {
            char line[256];
            while (fgets(line, sizeof(line), p)) {
                int mt = 0;
                if (sscanf(line, " Configured Memory Speed: %d MT/s", &mt) == 1 && mt > 0) {
                    cached_mt = mt;
                    break;
                }
            }
            pclose(p);
        }
    }

    if (cached_mt > 0) {
        double mclk = cached_mt / 2.0;
        snprintf(dyn->imc_mclk, sizeof(dyn->imc_mclk), "%.1f MHz (DDR-%d)", mclk, cached_mt);
        if (cached_mt <= 3800) {
            snprintf(dyn->imc_uclk, sizeof(dyn->imc_uclk), "%.1f MHz", mclk);
            snprintf(dyn->imc_fclk, sizeof(dyn->imc_fclk), "%.1f MHz", mclk);
            strcpy(dyn->imc_ratio, "1:1:1 (Coupled)");
        } else {
            snprintf(dyn->imc_uclk, sizeof(dyn->imc_uclk), "%.1f MHz", mclk / 2.0);
            snprintf(dyn->imc_fclk, sizeof(dyn->imc_fclk), "1800 - 2000 MHz");
            strcpy(dyn->imc_ratio, "2:1 (Decoupled)");
        }
    }
}

static void scan_gpus(DynamicTelemetry *dyn) {
    dyn->gpu_count = 0;
    for (int idx = 0; idx < 8 && dyn->gpu_count < MAX_GPUS; idx++) {
        char dev_dir[160], uevent[1024], ue_path[192];
        snprintf(dev_dir, sizeof(dev_dir), "/sys/class/drm/card%d/device", idx);
        snprintf(ue_path, sizeof(ue_path), "%s/uevent", dev_dir);
        if (!read_file_str(ue_path, uevent, sizeof(uevent))) continue;

        char driver[64] = "N/A", pci_id[64] = "N/A", pci_slot[64] = "", subsys[64] = "";
        char *line = strtok(uevent, "\n");
        while (line) {
            if (strncmp(line, "DRIVER=", 7) == 0) snprintf(driver, sizeof(driver), "%s", line + 7);
            else if (strncmp(line, "PCI_ID=", 7) == 0) snprintf(pci_id, sizeof(pci_id), "%s", line + 7);
            else if (strncmp(line, "PCI_SLOT_NAME=", 14) == 0) snprintf(pci_slot, sizeof(pci_slot), "%s", line + 14);
            else if (strncmp(line, "PCI_SUBSYS_ID=", 14) == 0) snprintf(subsys, sizeof(subsys), "%s", line + 14);
            line = strtok(NULL, "\n");
        }

        if (strcmp(pci_id, "N/A") == 0) {
            if (!strstr("panfrost panthor lima mali v3d vc4 etnaviv", driver)) continue;
        }

        GpuInfo *g = &dyn->gpus[dyn->gpu_count++];
        memset(g, 0, sizeof(*g));
        snprintf(g->card, sizeof(g->card), "card%d", idx);
        snprintf(g->driver, sizeof(g->driver), "%s", driver);
        snprintf(g->pci_id, sizeof(g->pci_id), "%s", pci_id);
        strcpy(g->sclk, "N/A"); strcpy(g->mclk, "N/A");
        strcpy(g->temp, "N/A"); strcpy(g->power, "N/A");

        if (strcmp(pci_id, "N/A") == 0) {
            strcpy(g->name, "Integrated ARM SoC GPU");
            strcpy(g->codename, "ARM Mali / V3D");
            strcpy(g->lithography, "SoC Integrated");
            strcpy(g->subvendor, "ARM / SoC");
            strcpy(g->pcie, "AXI / Internal SoC Bus");
            strcpy(g->vram_total, "Shared System RAM");
            strcpy(g->vram_used, "Dynamic (CMA)");
            strcpy(g->vram_vendor, "LPDDR4 / LPDDR5");
            strcpy(g->busy, "N/A");
            continue;
        }

        if (strncasecmp(subsys, "1043", 4) == 0) strcpy(g->subvendor, "ASUS");
        else if (strncasecmp(subsys, "1458", 4) == 0) strcpy(g->subvendor, "Gigabyte");
        else if (strncasecmp(subsys, "1462", 4) == 0) strcpy(g->subvendor, "MSI");
        else if (strncasecmp(subsys, "1da2", 4) == 0) strcpy(g->subvendor, "Sapphire");
        else if (strncasecmp(subsys, "148c", 4) == 0) strcpy(g->subvendor, "PowerColor");
        else if (strncasecmp(subsys, "1682", 4) == 0) strcpy(g->subvendor, "XFX");
        else if (strncasecmp(subsys, "1849", 4) == 0) strcpy(g->subvendor, "ASRock");
        else if (strncasecmp(subsys, "1002", 4) == 0) strcpy(g->subvendor, "AMD (Reference)");
        else if (strncasecmp(subsys, "10de", 4) == 0) strcpy(g->subvendor, "NVIDIA");
        else strcpy(g->subvendor, "Standard");

        snprintf(g->name, sizeof(g->name), "GPU (%s)", pci_id);
        if (pci_slot[0]) {
            char cmd[128], out[256];
            snprintf(cmd, sizeof(cmd), "lspci -s %s 2>/dev/null", pci_slot);
            FILE *p = popen(cmd, "r");
            if (p) {
                if (fgets(out, sizeof(out), p)) {
                    char *c = strstr(out, ": ");
                    if (c) { c += 2; c[strcspn(c, "\r\n")] = '\0'; snprintf(g->name, sizeof(g->name), "%s", c); }
                }
                pclose(p);
            }
        }
        infer_gpu_specs(pci_id, g->name, g);

        char p_spd[192], p_wid[192], p_mwid[192], spd[32] = "N/A", wid[32] = "N/A", mwid[32] = "N/A";
        snprintf(p_spd, sizeof(p_spd), "%s/current_link_speed", dev_dir);
        snprintf(p_wid, sizeof(p_wid), "%s/current_link_width", dev_dir);
        snprintf(p_mwid, sizeof(p_mwid), "%s/max_link_width", dev_dir);
        read_file_str(p_spd, spd, sizeof(spd));
        read_file_str(p_wid, wid, sizeof(wid));
        read_file_str(p_mwid, mwid, sizeof(mwid));
        snprintf(g->pcie, sizeof(g->pcie), "PCIe x%s @ x%s (%s)", mwid, wid, spd);

        char p_vt[192], p_vu[192], p_vv[192], p_busy[192];
        snprintf(p_vt, sizeof(p_vt), "%s/mem_info_vram_total", dev_dir);
        snprintf(p_vu, sizeof(p_vu), "%s/mem_info_vram_used", dev_dir);
        snprintf(p_vv, sizeof(p_vv), "%s/mem_info_vram_vendor", dev_dir);
        snprintf(p_busy, sizeof(p_busy), "%s/gpu_busy_percent", dev_dir);
        long long vt = read_file_ll(p_vt, 0);
        long long vu = read_file_ll(p_vu, 0);
        long long busy = read_file_ll(p_busy, -1);
        if (!read_file_str(p_vv, g->vram_vendor, sizeof(g->vram_vendor))) strcpy(g->vram_vendor, "GDDR6");

        if (vt > 0) {
            long long vt_mb = vt / (1024 * 1024);
            long long vu_mb = vu / (1024 * 1024);
            g->vram_pct = (double)vu / (double)vt;
            snprintf(g->vram_total, sizeof(g->vram_total), "%lld MB (%.0f GB)", vt_mb, vt_mb / 1024.0);
            snprintf(g->vram_used, sizeof(g->vram_used), "%lld MB (%.1f%%)", vu_mb, g->vram_pct * 100.0);
        } else {
            strcpy(g->vram_total, "N/A"); strcpy(g->vram_used, "N/A");
        }
        if (busy >= 0) snprintf(g->busy, sizeof(g->busy), "%lld %%", busy);
        else strcpy(g->busy, "N/A");

        char p_dpm[192], dpm_buf[1024];
        snprintf(p_dpm, sizeof(p_dpm), "%s/pp_dpm_sclk", dev_dir);
        if (read_file_str(p_dpm, dpm_buf, sizeof(dpm_buf))) {
            char *ln = strtok(dpm_buf, "\n");
            while (ln) {
                if (strchr(ln, '*')) {
                    char *sp = strchr(ln, ' ');
                    if (sp) {
                        snprintf(g->sclk, sizeof(g->sclk), "%s", sp + 1);
                        char *ast = strchr(g->sclk, '*');
                        if (ast) *ast = '\0';
                    }
                }
                ln = strtok(NULL, "\n");
            }
        }
        snprintf(p_dpm, sizeof(p_dpm), "%s/pp_dpm_mclk", dev_dir);
        if (read_file_str(p_dpm, dpm_buf, sizeof(dpm_buf))) {
            char *ln = strtok(dpm_buf, "\n");
            while (ln) {
                if (strchr(ln, '*')) {
                    char *sp = strchr(ln, ' ');
                    if (sp) {
                        snprintf(g->mclk, sizeof(g->mclk), "%s", sp + 1);
                        char *ast = strchr(g->mclk, '*');
                        if (ast) *ast = '\0';
                    }
                }
                ln = strtok(NULL, "\n");
            }
        }

        char hw_base[192];
        snprintf(hw_base, sizeof(hw_base), "%s/hwmon", dev_dir);
        DIR *d = opendir(hw_base);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d))) {
                if (strncmp(ent->d_name, "hwmon", 5) == 0) {
                    char tp[256], pp[256];
                    snprintf(tp, sizeof(tp), "%s/%s/temp1_input", hw_base, ent->d_name);
                    snprintf(pp, sizeof(pp), "%s/%s/power1_average", hw_base, ent->d_name);
                    long long t = read_file_ll(tp, -1);
                    long long pw = read_file_ll(pp, -1);
                    if (t > 0) snprintf(g->temp, sizeof(g->temp), "%.1f °C", t / 1000.0);
                    if (pw > 0) snprintf(g->power, sizeof(g->power), "%.1f W", pw / 1000000.0);
                    break;
                }
            }
            closedir(d);
        }
    }
}

static void populate_drive_smart(const char *dev_name, DriveInfo *drv) {
    strcpy(drv->smart_health, "N/A");
    strcpy(drv->smart_tbw, "N/A");
    strcpy(drv->smart_hours, "N/A");

    /* 1. Tenta sysfs nativo do kernel Linux para NVMe (sem precisar de root em kernels 6.x+) */
    char p_wear[256], p_duw[256], p_poh[256];
    snprintf(p_wear, sizeof(p_wear), "/sys/block/%s/device/percentage_used", dev_name);
    snprintf(p_duw,  sizeof(p_duw),  "/sys/block/%s/device/data_units_written", dev_name);
    snprintf(p_poh,  sizeof(p_poh),  "/sys/block/%s/device/power_on_hours", dev_name);

    long long wear = read_file_ll(p_wear, -1);
    long long duw  = read_file_ll(p_duw, -1);
    long long poh  = read_file_ll(p_poh, -1);

    if (wear >= 0) snprintf(drv->smart_health, sizeof(drv->smart_health), "%lld%% Remaining (%lld%% Used)", 100 - wear, wear);
    if (duw >= 0) {
        double tbw = (duw * 512000.0) / 1e12;
        snprintf(drv->smart_tbw, sizeof(drv->smart_tbw), "%.2f TB Written", tbw);
    }
    if (poh >= 0) snprintf(drv->smart_hours, sizeof(drv->smart_hours), "%lld h", poh);

    if (wear >= 0 || duw >= 0 || poh >= 0) return;

    /* 2. Fallback via smartctl -A (quando disponível sem prompt) */
    char cmd[192], line[256];
    snprintf(cmd, sizeof(cmd), "%ssmartctl -A /dev/%s 2>/dev/null",
             geteuid() == 0 ? "" : "sudo -n ", dev_name);
    FILE *sp = popen(cmd, "r");
    if (!sp) return;
    while (fgets(line, sizeof(line), sp)) {
        int pct = 0;
        long long val = 0;
        if (sscanf(line, "Percentage Used: %d%%", &pct) == 1) {
            snprintf(drv->smart_health, sizeof(drv->smart_health), "%d%% Remaining (%d%% Used)", 100 - pct, pct);
        } else if (strstr(line, "Data Units Written:")) {
            char *br = strchr(line, '[');
            if (br) {
                char *ebr = strchr(br, ']');
                if (ebr) *ebr = '\0';
                snprintf(drv->smart_tbw, sizeof(drv->smart_tbw), "%s Written", br + 1);
            }
        } else if (sscanf(line, "Power On Hours: %lld", &val) == 1) {
            snprintf(drv->smart_hours, sizeof(drv->smart_hours), "%lld h", val);
        } else if (strstr(line, "Power_On_Hours")) {
            char *last = strrchr(line, ' ');
            if (last && atoll(last + 1) > 0)
                snprintf(drv->smart_hours, sizeof(drv->smart_hours), "%lld h", atoll(last + 1));
        } else if (strstr(line, "Media_Wearout_Indicator") || strstr(line, "Wear_Leveling_Count")) {
            int id, flag, cur_v;
            if (sscanf(line, "%d %*s 0x%x %d", &id, &flag, &cur_v) == 3)
                snprintf(drv->smart_health, sizeof(drv->smart_health), "%d%% Health", cur_v);
        }
    }
    pclose(sp);
}

static void scan_drives(DynamicTelemetry *dyn) {
    dyn->drive_count = 0;
    DIR *d = opendir("/sys/block");
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) && dyn->drive_count < MAX_DRIVES) {
        const char *name = ent->d_name;
        if (name[0] == '.') continue;
        if (strncmp(name, "nvme", 4) != 0 && strncmp(name, "sd", 2) != 0 && strncmp(name, "mmcblk", 6) != 0)
            continue;
        if (strstr(name, "boot") || strstr(name, "rpmb")) continue;

        char sz_path[256];
        snprintf(sz_path, sizeof(sz_path), "/sys/block/%s/size", name);
        long long sectors = read_file_ll(sz_path, 0);
        if (sectors <= 0) continue;

        DriveInfo *drv = &dyn->drives[dyn->drive_count++];
        memset(drv, 0, sizeof(*drv));
        snprintf(drv->device, sizeof(drv->device), "/dev/%s", name);
        strcpy(drv->state, "ONLINE");

        double gb = (sectors * 512.0) / 1e9;
        double gib = (sectors * 512.0) / (1024.0 * 1024.0 * 1024.0);
        snprintf(drv->size, sizeof(drv->size), "%.0f GB (%.1f GiB)", gb, gib);

        char m_path[256], s_path[256], f_path[256];
        snprintf(m_path, sizeof(m_path), "/sys/block/%s/device/model", name);
        snprintf(s_path, sizeof(s_path), "/sys/block/%s/device/serial", name);
        snprintf(f_path, sizeof(f_path), "/sys/block/%s/device/firmware_rev", name);
        if (!read_file_str(m_path, drv->model, sizeof(drv->model))) snprintf(drv->model, sizeof(drv->model), "%s", name);
        if (!read_file_str(s_path, drv->serial, sizeof(drv->serial))) strcpy(drv->serial, "N/A");
        if (!read_file_str(f_path, drv->firmware, sizeof(drv->firmware))) strcpy(drv->firmware, "N/A");
        strcpy(drv->temp, "N/A");

        if (strncmp(name, "nvme", 4) == 0) {
            strcpy(drv->type, "NVMe SSD");
            strcpy(drv->interface_str, "NVMe PCI Express");
            char hw_nvme[256];
            snprintf(hw_nvme, sizeof(hw_nvme), "/sys/block/%s/device/hwmon", name);
            DIR *hd = opendir(hw_nvme);
            if (hd) {
                struct dirent *he;
                while ((he = readdir(hd))) {
                    if (strncmp(he->d_name, "hwmon", 5) == 0) {
                        char tp[320];
                        snprintf(tp, sizeof(tp), "%s/%s/temp1_input", hw_nvme, he->d_name);
                        long long t = read_file_ll(tp, -1);
                        if (t > 0) snprintf(drv->temp, sizeof(drv->temp), "%.1f °C", t / 1000.0);
                        break;
                    }
                }
                closedir(hd);
            }
        } else if (strncmp(name, "mmcblk", 6) == 0) {
            strcpy(drv->type, "eMMC / SD Card");
            strcpy(drv->interface_str, "SDHCI Bus");
        } else {
            char rot_path[256];
            snprintf(rot_path, sizeof(rot_path), "/sys/block/%s/queue/rotational", name);
            long long rot = read_file_ll(rot_path, 0);
            strcpy(drv->type, rot == 1 ? "HDD (Mechanical)" : "SATA / USB SSD");
            strcpy(drv->interface_str, "SATA / AHCI");
        }

        populate_drive_smart(name, drv);

        /* Varre todas as partições reais em /sys/block/<name>/ (montadas, swap e não montadas) */
        char sys_blk[256];
        snprintf(sys_blk, sizeof(sys_blk), "/sys/block/%s", name);
        DIR *pd = opendir(sys_blk);
        if (pd) {
            char part_names[MAX_PARTS][64];
            int p_found = 0;
            size_t base_len = strlen(name);
            struct dirent *pent;

            while ((pent = readdir(pd)) && p_found < MAX_PARTS) {
                if (strncmp(pent->d_name, name, base_len) != 0) continue;
                if (strlen(pent->d_name) <= base_len) continue;
                const char *suf = pent->d_name + base_len;
                /* Aceita nvme0n1p1 / mmcblk0p1 (p + dígito) ou sda1 (dígito) */
                if (isdigit((unsigned char)suf[0]) ||
                    (suf[0] == 'p' && isdigit((unsigned char)suf[1]))) {
                    snprintf(part_names[p_found++], sizeof(part_names[0]), "%s", pent->d_name);
                }
            }
            closedir(pd);

            /* Ordenação natural (p1, p2, ..., p10) */
            for (int i = 0; i < p_found - 1; i++) {
                for (int j = i + 1; j < p_found; j++) {
                    if (strverscmp(part_names[i], part_names[j]) > 0) {
                        char tmp[64];
                        strcpy(tmp, part_names[i]);
                        strcpy(part_names[i], part_names[j]);
                        strcpy(part_names[j], tmp);
                    }
                }
            }

            for (int i = 0; i < p_found && drv->part_count < MAX_PARTS; i++) {
                PartitionInfo *pi = &drv->parts[drv->part_count++];
                memset(pi, 0, sizeof(*pi));
                snprintf(pi->name, sizeof(pi->name), "%s", part_names[i]);
                strcpy(pi->fstype, "raw");
                strcpy(pi->mountpoint, "(not mounted)");

                /* Tamanho real da partição via /sys/block/<disk>/<part>/size */
                char psz_path[320];
                snprintf(psz_path, sizeof(psz_path), "/sys/block/%s/%s/size", name, pi->name);
                long long p_sectors = read_file_ll(psz_path, 0);
                double part_gib = (p_sectors * 512.0) / (1024.0 * 1024.0 * 1024.0);
                snprintf(pi->size, sizeof(pi->size), "%.1f GiB", part_gib);

                char dev_node[96];
                snprintf(dev_node, sizeof(dev_node), "/dev/%s", pi->name);
                int mounted = 0;

                /* 1. Procura em /proc/mounts */
                FILE *mf = fopen("/proc/mounts", "r");
                if (mf) {
                    char mline[512], dev_p[128], mp[256], fs[64];
                    while (fgets(mline, sizeof(mline), mf)) {
                        if (sscanf(mline, "%127s %255s %63s", dev_p, mp, fs) == 3) {
                            if (strcmp(dev_p, dev_node) == 0) {
                                snprintf(pi->mountpoint, sizeof(pi->mountpoint), "%s", mp);
                                snprintf(pi->fstype, sizeof(pi->fstype), "%s", fs);
                                mounted = 1;
                                break;
                            }
                        }
                    }
                    fclose(mf);
                }

                /* 2. Se montada, calcula uso com statvfs */
                if (mounted) {
                    struct statvfs st;
                    if (statvfs(pi->mountpoint, &st) == 0 && st.f_blocks > 0) {
                        double tot = (double)(st.f_blocks * st.f_frsize) / (1024.0 * 1024.0 * 1024.0);
                        double avl = (double)(st.f_bavail * st.f_frsize) / (1024.0 * 1024.0 * 1024.0);
                        double usd = tot - avl;
                        pi->used_pct = tot > 0 ? (usd / tot) : 0.0;
                        snprintf(pi->used_str, sizeof(pi->used_str), "%.1f / %.1f GiB (%.0f%%)",
                                 usd, tot, pi->used_pct * 100.0);
                    }
                } else {
                    /* 3. Verifica se está ativa como Swap em /proc/swaps */
                    FILE *sf = fopen("/proc/swaps", "r");
                    if (sf) {
                        char sline[256], sdev[128];
                        while (fgets(sline, sizeof(sline), sf)) {
                            if (sscanf(sline, "%127s", sdev) == 1 && strcmp(sdev, dev_node) == 0) {
                                strcpy(pi->fstype, "swap");
                                strcpy(pi->mountpoint, "[SWAP]");
                                break;
                            }
                        }
                        fclose(sf);
                    }

                    /* 4. Consulta filesystem via blkid se ainda estiver como "raw" */
                    if (strcmp(pi->fstype, "raw") == 0) {
                        char bcmd[160], bout[64];
                        snprintf(bcmd, sizeof(bcmd), "blkid -o value -s TYPE %s 2>/dev/null", dev_node);
                        FILE *bp = popen(bcmd, "r");
                        if (bp) {
                            if (fgets(bout, sizeof(bout), bp)) {
                                bout[strcspn(bout, "\r\n")] = '\0';
                                if (bout[0]) snprintf(pi->fstype, sizeof(pi->fstype), "%s", bout);
                            }
                            pclose(bp);
                        }
                    }
                }
            }
        }
    }
    closedir(d);
}

static void scan_sensors(DynamicTelemetry *dyn) {
    dyn->sensor_count = 0;
    DIR *d = opendir("/sys/class/hwmon");
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) && dyn->sensor_count < MAX_SENSORS) {
        if (strncmp(ent->d_name, "hwmon", 5) != 0) continue;
        char chip_path[256], chip[64];
        snprintf(chip_path, sizeof(chip_path), "/sys/class/hwmon/%s/name", ent->d_name);
        if (!read_file_str(chip_path, chip, sizeof(chip))) snprintf(chip, sizeof(chip), "%s", ent->d_name);

        for (int i = 1; i <= 16 && dyn->sensor_count < MAX_SENSORS; i++) {
            char t_in[256], t_lbl[256], t_crit[256];
            snprintf(t_in, sizeof(t_in), "/sys/class/hwmon/%s/temp%d_input", ent->d_name, i);
            long long raw = read_file_ll(t_in, -999999);
            if (raw == -999999) continue;

            double tc = raw / 1000.0;
            if (tc <= -40.0 || tc >= 150.0) continue;

            SensorInfo *s = &dyn->sensors[dyn->sensor_count++];
            snprintf(s->chip, sizeof(s->chip), "%s", chip);
            snprintf(t_lbl, sizeof(t_lbl), "/sys/class/hwmon/%s/temp%d_label", ent->d_name, i);
            if (!read_file_str(t_lbl, s->label, sizeof(s->label))) snprintf(s->label, sizeof(s->label), "Temp #%d", i);

            snprintf(t_crit, sizeof(t_crit), "/sys/class/hwmon/%s/temp%d_crit", ent->d_name, i);
            long long crit_raw = read_file_ll(t_crit, -1);
            s->temp = tc;
            s->crit = crit_raw > 0 ? (crit_raw / 1000.0) : 0.0;
        }
    }
    closedir(d);
}

void collect_dynamic_telemetry(const CpuStatic *cpu, DynamicTelemetry *dyn) {
    memset(dyn, 0, sizeof(*dyn));
    dyn->cpu_power_w = sample_rapl_watts();

    double peak = 0.0;
    for (int i = 0; i < cpu->threads && i < MAX_CORES; i++) {
        char p[128];
        snprintf(p, sizeof(p), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", i);
        long long khz = read_file_ll(p, -1);
        if (khz > 0) {
            dyn->core_mhz[dyn->core_count] = khz / 1000.0;
            if (dyn->core_mhz[dyn->core_count] > peak) peak = dyn->core_mhz[dyn->core_count];
            dyn->core_count++;
        }
    }

    if (peak > 0 && cpu->bus_mhz > 0) {
        double cur_m = peak / cpu->bus_mhz;
        if (cpu->min_mhz > 0 && cpu->max_mhz > 0) {
            snprintf(dyn->multiplier, sizeof(dyn->multiplier), "x %.1f (%.0f - %.0f)",
                     cur_m, cpu->min_mhz / cpu->bus_mhz, cpu->max_mhz / cpu->bus_mhz);
        } else {
            snprintf(dyn->multiplier, sizeof(dyn->multiplier), "x %.1f", cur_m);
        }
    } else {
        strcpy(dyn->multiplier, "N/A");
    }

    FILE *mf = fopen("/proc/meminfo", "r");
    long mt = 0, ma = 0, st = 0;
    if (mf) {
        char line[256];
        while (fgets(line, sizeof(line), mf)) {
            sscanf(line, "MemTotal: %ld kB", &mt);
            sscanf(line, "MemAvailable: %ld kB", &ma);
            sscanf(line, "SwapTotal: %ld kB", &st);
        }
        fclose(mf);
    }
    dyn->mem_total_gb  = mt / (1024.0 * 1024.0);
    dyn->mem_avail_gb  = ma / (1024.0 * 1024.0);
    dyn->mem_used_gb   = dyn->mem_total_gb - dyn->mem_avail_gb;
    dyn->swap_total_gb = st / (1024.0 * 1024.0);
    dyn->mem_pct       = dyn->mem_total_gb > 0 ? (dyn->mem_used_gb / dyn->mem_total_gb) : 0.0;

    detect_imc_clocks(dyn);
    scan_gpus(dyn);
    scan_drives(dyn);
    scan_sensors(dyn);
}

/* Traduz códigos JEP106 (banco + ID sem paridade) para o nome completo do fabricante */
static const char *lookup_jep106_vendor(uint8_t bank_byte, uint8_t id_byte) {
    uint8_t bank = bank_byte & 0x7F;
    uint8_t id   = id_byte & 0x7F;

    if (bank == 0) {
        if (id == 0x2C) return "Micron Technology";
        if (id == 0xAD) return "SK Hynix";
        if (id == 0xCE) return "Samsung";
        if (id == 0x98) return "Kioxia (Toshiba)";
        if (id == 0x01) return "AMD";
        if (id == 0x89) return "Intel";
    } else if (bank == 1) {
        if (id == 0x18) return "Kingston";
        if (id == 0x1E) return "Corsair";
        if (id == 0x1B) return "Crucial Technology";
        if (id == 0xBA) return "PNY Technologies";
        if (id == 0x4F) return "Transcend Information";
        if (id == 0xC1) return "ASint Technology";
    } else if (bank == 2) {
        if (id == 0x0B) return "Nanya Technology";
        if (id == 0x83) return "Qimonda";
    } else if (bank == 3) {
        if (id == 0x4D) return "G.Skill";
        if (id == 0xCB) return "ADATA Technology";
        if (id == 0xEF) return "Team Group";
    } else if (bank == 4) {
        if (id == 0x1B) return "Crucial Technology";
        if (id == 0x02) return "Patriot Memory";
        if (id == 0x51) return "OCZ";
        if (id == 0x43) return "Ramaxel Technology";
    } else if (bank == 5) {
        if (id == 0x1B) return "Crucial Technology";
        if (id == 0x9E) return "Corsair";
        if (id == 0x57) return "Adata / XPG";
        if (id == 0xF1) return "SMART Modular";
    } else if (bank == 6) {
        if (id == 0x1E) return "Corsair";
        if (id == 0xF7) return "Netlist";
    }
    return NULL;
}

static void resolve_dmidecode_manufacturer(char *man, size_t sz) {
    if (strcasecmp(man, "059B") == 0 || strcasecmp(man, "859B") == 0 || strcasecmp(man, "Crucial") == 0) {
        snprintf(man, sz, "Crucial Technology (Micron Technology)");
    } else if (strcasecmp(man, "002C") == 0 || strcasecmp(man, "802C") == 0 || strcasecmp(man, "Micron") == 0) {
        snprintf(man, sz, "Micron Technology");
    } else if (strcasecmp(man, "029E") == 0 || strcasecmp(man, "069E") == 0 || strcasecmp(man, "Corsair") == 0) {
        snprintf(man, sz, "Corsair");
    } else if (strcasecmp(man, "0198") == 0 || strcasecmp(man, "Kingston") == 0) {
        snprintf(man, sz, "Kingston");
    } else if (strcasecmp(man, "04CD") == 0 || strcasecmp(man, "G Skill Intl") == 0) {
        snprintf(man, sz, "G.Skill");
    } else if (strcasecmp(man, "00CE") == 0 || strcasecmp(man, "80CE") == 0 || strcasecmp(man, "Samsung") == 0) {
        snprintf(man, sz, "Samsung");
    } else if (strcasecmp(man, "00AD") == 0 || strcasecmp(man, "80AD") == 0 || strcasecmp(man, "SK Hynix") == 0) {
        snprintf(man, sz, "SK Hynix");
    }
}

/* Decodifica fabricante JEP106, todos os bins JEDEC (bytes 20..23) e perfis XMP 2.0 */
static void decode_ddr4_eeprom_bytes(const uint8_t *spd, SpdSlot *s) {
    if (spd[2] != 0x0C) return; /* 0x0C = DDR4 SDRAM */

    const char *mod_mfr  = lookup_jep106_vendor(spd[320], spd[321]);
    const char *dram_mfr = lookup_jep106_vendor(spd[350], spd[351]);
    if (mod_mfr && dram_mfr && strcmp(mod_mfr, dram_mfr) != 0) {
        snprintf(s->manufacturer, sizeof(s->manufacturer), "%s (%s)", mod_mfr, dram_mfr);
    } else if (mod_mfr) {
        snprintf(s->manufacturer, sizeof(s->manufacturer), "%s", mod_mfr);
    } else if (dram_mfr) {
        snprintf(s->manufacturer, sizeof(s->manufacturer), "%s", dram_mfr);
    }

    double tck_min  = (spd[18] * 125.0 + (int8_t)spd[125]) / 1000.0;
    double taa_min  = (spd[24] * 125.0 + (int8_t)spd[123]) / 1000.0;
    double trcd_min = (spd[25] * 125.0 + (int8_t)spd[122]) / 1000.0;
    double trp_min  = (spd[26] * 125.0 + (int8_t)spd[121]) / 1000.0;
    uint16_t tras_mtb = (((uint16_t)(spd[27] & 0x0F)) << 8) | spd[28];
    double tras_min = (tras_mtb * 125.0) / 1000.0;

    if (spd[0x180] == 0x0C && spd[0x181] == 0x4A) {
        const int prof_offsets[2] = { 0x189, 0x1B8 };
        for (int p = 0; p < 2 && s->timing_count < MAX_TIMINGS; p++) {
            int off = prof_offsets[p];
            if (spd[off + 3] == 0) continue;

            double x_tck  = (spd[off + 3] * 125.0 + (int8_t)spd[off + 29]) / 1000.0;
            double x_taa  = (spd[off + 7] * 125.0 + (int8_t)spd[off + 28]) / 1000.0;
            double x_trcd = (spd[off + 8] * 125.0 + (int8_t)spd[off + 27]) / 1000.0;
            double x_trp  = (spd[off + 9] * 125.0 + (int8_t)spd[off + 26]) / 1000.0;
            uint16_t x_tras_mtb = (((uint16_t)(spd[off + 10] & 0x0F)) << 8) | spd[off + 11];
            double x_tras = (x_tras_mtb * 125.0) / 1000.0;

            if (x_tck > 0.3 && x_tck < 2.5) {
                int mt_s = (int)round(2000.0 / x_tck);
                int cl   = (int)ceil((x_taa  / x_tck) - 0.005);
                int rcd  = (int)ceil((x_trcd / x_tck) - 0.005);
                int rp   = (int)ceil((x_trp  / x_tck) - 0.005);
                int ras  = (int)ceil((x_tras / x_tck) - 0.005);
                double volt = ((spd[off] >> 7) ? 1.0 : 0.0) + ((spd[off] & 0x7F) / 100.0);

                snprintf(s->timings[s->timing_count].freq, 48, "XMP #%d DDR4-%d (%.2fV)", p + 1, mt_s, volt);
                snprintf(s->timings[s->timing_count].timings, 48, "%d-%d-%d-%d", cl, rcd, rp, ras);
                s->timing_count++;
            }
        }
    }

    uint32_t cl_mask = (uint32_t)spd[20] |
                       ((uint32_t)spd[21] << 8) |
                       ((uint32_t)spd[22] << 16) |
                       ((uint32_t)spd[23] << 24);
    int cl_base = (spd[23] & 0x80) ? 23 : 7;

    const struct { int mt_s; double tck_ns; } jedec_bins[] = {
        { 3200, 0.625 },
        { 2933, 0.682 },
        { 2666, 0.750 },
        { 2400, 0.833 },
        { 2133, 0.938 },
        { 1866, 1.071 },
        { 1600, 1.250 }
    };

    for (size_t b = 0; b < sizeof(jedec_bins) / sizeof(jedec_bins[0]); b++) {
        if (s->timing_count >= MAX_TIMINGS) break;
        double tck = jedec_bins[b].tck_ns;
        if (tck + 0.005 < tck_min) continue;

        int req_cl = (int)ceil((taa_min / tck) - 0.005);
        int chosen_cl = -1;
        for (int cl = req_cl; cl <= cl_base + 30; cl++) {
            int bit = cl - cl_base;
            if (bit >= 0 && bit < 31 && (cl_mask & (1U << bit))) {
                if (cl * tck <= 21.6) {
                    chosen_cl = cl;
                    break;
                }
            }
        }
        if (chosen_cl < 0) continue;

        int rcd = (int)ceil((trcd_min / tck) - 0.005);
        int rp  = (int)ceil((trp_min  / tck) - 0.005);
        int ras = (int)ceil((tras_min / tck) - 0.005);

        snprintf(s->timings[s->timing_count].freq, 48, "DDR4-%d", jedec_bins[b].mt_s);
        snprintf(s->timings[s->timing_count].timings, 48, "%d-%d-%d-%d", chosen_cl, rcd, rp, ras);
        s->timing_count++;
    }
}

static int scan_ee1004_native(SpdSlot *slots, int slot_count) {
    DIR *d = opendir("/sys/bus/i2c/drivers/ee1004");
    if (!d) return 0;

    char entries[MAX_SLOTS][64];
    int n_ent = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) && n_ent < MAX_SLOTS) {
        if (strchr(ent->d_name, '-')) {
            snprintf(entries[n_ent++], 64, "%s", ent->d_name);
        }
    }
    closedir(d);

    for (int i = 0; i < n_ent - 1; i++) {
        for (int j = i + 1; j < n_ent; j++) {
            if (strcmp(entries[i], entries[j]) > 0) {
                char tmp[64];
                strcpy(tmp, entries[i]);
                strcpy(entries[i], entries[j]);
                strcpy(entries[j], tmp);
            }
        }
    }

    int decoded = 0;
    int slot_cursor = 0;
    for (int i = 0; i < n_ent; i++) {
        char eep_path[256];
        snprintf(eep_path, sizeof(eep_path), "/sys/bus/i2c/drivers/ee1004/%s/eeprom", entries[i]);
        FILE *ef = fopen(eep_path, "rb");
        if (!ef) continue;

        uint8_t spd[512];
        size_t nr = fread(spd, 1, sizeof(spd), ef);
        fclose(ef);

        if (nr < 384) continue;

        while (slot_cursor < slot_count && !slots[slot_cursor].installed)
            slot_cursor++;
        if (slot_cursor >= slot_count) break;

        decode_ddr4_eeprom_bytes(spd, &slots[slot_cursor]);
        if (slots[slot_cursor].timing_count > 0) decoded++;
        slot_cursor++;
    }
    return decoded;
}

int collect_spd_slots(SpdSlot *slots, int max_slots, int use_pkexec) {
    const char *cmd;
    if (geteuid() == 0)
        cmd = "/usr/sbin/dmidecode -t 17 2>/dev/null";
    else if (use_pkexec)
        cmd = "pkexec /usr/sbin/dmidecode -t 17 2>/dev/null";
    else
        cmd = "sudo -n /usr/sbin/dmidecode -t 17 2>/dev/null";

    FILE *p = popen(cmd, "r");
    if (!p) return -1;

    char line[512];
    int count = -1;
    while (fgets(line, sizeof(line), p)) {
        if (strstr(line, "Memory Device")) {
            if (count + 1 >= max_slots) break;
            count++;
            memset(&slots[count], 0, sizeof(SpdSlot));
            strcpy(slots[count].size, "N/A"); strcpy(slots[count].type, "N/A");
            strcpy(slots[count].speed, "N/A"); strcpy(slots[count].configured_speed, "N/A");
            strcpy(slots[count].voltage, "N/A"); strcpy(slots[count].rank, "N/A");
            strcpy(slots[count].data_width, "N/A"); strcpy(slots[count].manufacturer, "N/A");
            strcpy(slots[count].part_number, "N/A");
            continue;
        }
        if (count < 0) continue;
        char *colon = strchr(line, ':');
        if (!colon) continue;
        *colon = '\0';
        char *key = line;
        while (*key == ' ' || *key == '\t') key++;
        char *val = colon + 1;
        while (*val == ' ' || *val == '\t') val++;
        val[strcspn(val, "\r\n")] = '\0';

        SpdSlot *s = &slots[count];
        if (strcmp(key, "Locator") == 0) snprintf(s->locator, sizeof(s->locator), "%s", val);
        else if (strcmp(key, "Size") == 0) {
            snprintf(s->size, sizeof(s->size), "%s", val);
            s->installed = (!strstr(val, "No Module") && strcmp(val, "N/A") != 0);
        }
        else if (strcmp(key, "Type") == 0) snprintf(s->type, sizeof(s->type), "%s", val);
        else if (strcmp(key, "Speed") == 0) snprintf(s->speed, sizeof(s->speed), "%s", val);
        else if (strcmp(key, "Configured Memory Speed") == 0) snprintf(s->configured_speed, sizeof(s->configured_speed), "%s", val);
        else if (strcmp(key, "Configured Voltage") == 0) snprintf(s->voltage, sizeof(s->voltage), "%s", val);
        else if (strcmp(key, "Rank") == 0) {
            if (strcmp(val, "1") == 0) strcpy(s->rank, "Single Rank (1Rx8)");
            else if (strcmp(val, "2") == 0) strcpy(s->rank, "Dual Rank (2Rx8)");
            else snprintf(s->rank, sizeof(s->rank), "%sR", val);
        }
        else if (strcmp(key, "Data Width") == 0) snprintf(s->data_width, sizeof(s->data_width), "%s", val);
        else if (strcmp(key, "Manufacturer") == 0) {
            snprintf(s->manufacturer, sizeof(s->manufacturer), "%s", val);
            resolve_dmidecode_manufacturer(s->manufacturer, sizeof(s->manufacturer));
        }
        else if (strcmp(key, "Part Number") == 0) snprintf(s->part_number, sizeof(s->part_number), "%s", val);
    }
    pclose(p);

    if (count < 0) return 0;
    int total_slots = count + 1;

    if (scan_ee1004_native(slots, total_slots) > 0)
        return total_slots;

    FILE *dp = popen("decode-dimms 2>/dev/null", "r");
    if (dp) {
        int dimm_idx = -1;
        while (fgets(line, sizeof(line), dp)) {
            if (strstr(line, "---=== Memory Module") || strstr(line, "Decoding EEPROM:")) {
                do { dimm_idx++; } while (dimm_idx < total_slots && !slots[dimm_idx].installed);
                continue;
            }
            if (dimm_idx < 0 || dimm_idx >= total_slots) continue;
            SpdSlot *s = &slots[dimm_idx];

            char *ddr = strstr(line, "DDR");
            char *xmp = strstr(line, "XMP");
            char *start = ddr ? ddr : xmp;
            if (start && s->timing_count < MAX_TIMINGS) {
                char label[48] = {0}, tok[64] = {0};
                if (sscanf(start, "%47s", label) == 1) {
                    char *ptr = start + strlen(label);
                    while (sscanf(ptr, "%63s", tok) == 1) {
                        int d1, d2, d3, d4;
                        if (sscanf(tok, "%d-%d-%d-%d", &d1, &d2, &d3, &d4) == 4) {
                            snprintf(s->timings[s->timing_count].freq, 48, "%s", label);
                            snprintf(s->timings[s->timing_count].timings, 48, "%s", tok);
                            s->timing_count++;
                            break;
                        }
                        ptr = strstr(ptr, tok) + strlen(tok);
                    }
                }
            }
        }
        pclose(dp);
    }

    return total_slots;
}
