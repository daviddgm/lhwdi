#include "lhwdi.h"
#include "style_css.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    WIN_MODE_FLOATING = 0,
    WIN_MODE_TILED,
    WIN_MODE_FULLSCREEN
} WindowMode;

static WindowMode g_win_mode = WIN_MODE_FLOATING;

typedef struct {
    const char *label;
    double st;
    double mt;
} BenchRef;

static const BenchRef BENCH_REFS[] = {
    { "AMD Ryzen 9 5900XT (16C/32T)",      650.0, 14750.0 },
    { "AMD Ryzen 9 5950X (16C/32T)",       655.0, 14900.0 },
    { "AMD Ryzen 9 5900X (12C/24T)",       648.0, 11850.0 },
    { "AMD Ryzen 5 5600X (6C/12T)",        565.0,  5850.0 },
    { "AMD Ryzen 5 3600 (6C/12T)",         495.0,  4050.0 },
    { "AMD Ryzen 7 7700X (8C/16T)",        765.0, 12600.0 },
    { "Intel Core i7-13700K (16C/24T)",    820.0, 17100.0 },
    { "Rockchip RK3588 (4xA76+4xA55)",     185.0,  1120.0 },
    { "Broadcom BCM2712 RPi 5 (4xA76)",    175.0,   650.0 },
    { "Rockchip RK3399 (2xA72+4xA53)",     110.0,   440.0 }
};

typedef struct {
    CpuStatic cpu;
    BoardStatic mb;
    DynamicTelemetry dyn;
    SpdSlot slots[MAX_SLOTS];
    int slot_count;
    int dark_mode;

    GtkWidget *window;
    GtkWidget *capture_root;
    GtkWidget *stack;
    GtkWidget *tabs_scroll;
    GtkWidget *tab_btns[11];
    GtkWidget *btn_theme;
    GtkWidget *lbl_os_footer;

    /* CPU Tab */
    GtkWidget *lbl_mult;
    GtkWidget *lbl_bus;
    GtkWidget *lbl_core_val[MAX_CORES];

    /* Memory Tab */
    GtkWidget *lbl_mem_tot;
    GtkWidget *lbl_mem_used;
    GtkWidget *lbl_mem_avail;
    GtkWidget *lbl_mem_swap;
    GtkWidget *bar_mem;
    GtkWidget *lbl_imc_mclk;
    GtkWidget *lbl_imc_uclk;
    GtkWidget *lbl_imc_fclk;
    GtkWidget *lbl_imc_ratio;

    /* SPD Tab */
    GtkWidget *spd_locked_box;
    GtkWidget *spd_content_box;
    GtkWidget *spd_dropdown;
    GtkWidget *lbl_spd_size, *lbl_spd_speed, *lbl_spd_rank, *lbl_spd_cfg;
    GtkWidget *lbl_spd_volt, *lbl_spd_width, *lbl_spd_man, *lbl_spd_part;
    GtkWidget *spd_timings_box;

    /* GPU Tab */
    GtkWidget *gpu_dropdown;
    GtkWidget *gpu_logo_box;
    GtkWidget *gpu_logo_pic;
    GtkWidget *lbl_gpu_name, *lbl_gpu_sub, *lbl_gpu_id, *lbl_gpu_chip, *lbl_gpu_litho;
    GtkWidget *lbl_gpu_drv, *lbl_gpu_pcie, *lbl_gpu_sclk, *lbl_gpu_mclk;
    GtkWidget *lbl_gpu_busy, *lbl_gpu_tp, *lbl_gpu_vtot, *lbl_gpu_vtype, *lbl_gpu_vused;
    GtkWidget *bar_gpu_vram;

    /* Drives Tab */
    GtkWidget *drv_dropdown;
    GtkWidget *lbl_drv_model, *lbl_drv_type, *lbl_drv_size, *lbl_drv_iface;
    GtkWidget *lbl_drv_fw, *lbl_drv_temp, *lbl_drv_serial, *lbl_drv_node;
    GtkWidget *lbl_drv_health, *lbl_drv_tbw, *lbl_drv_hours;
    GtkWidget *drv_parts_box;

    /* Sensors Tab */
    GtkWidget *lbl_cpu_pwr;
    GtkWidget *lbl_gpu_pwr;
    GtkWidget *sensors_box;

    /* Bench Tab */
    GtkWidget *btn_bench;
    GtkWidget *lbl_bench_status;
    GtkWidget *lbl_bench_st, *lbl_bench_mt, *lbl_bench_ratio, *lbl_bench_threads;
    GtkWidget *bench_ref_dd;
    GtkWidget *lbl_bar_st_you, *lbl_bar_st_ref, *lbl_bar_mt_you, *lbl_bar_mt_ref;
    GtkWidget *bar_st_you, *bar_st_ref, *bar_mt_you, *bar_mt_ref;
    double last_st;
    double last_mt;
} AppState;

/* ---------------- HELPERS VISUAIS ESTILO CPU-Z / INDEX.HTML ---------------- */

static GtkWidget *make_fieldset(const char *legend_text, GtkWidget **out_inner) {
    GtkWidget *overlay = gtk_overlay_new();
    gtk_widget_add_css_class(overlay, "fieldset-wrap");

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(box, "fieldset-box");
    gtk_overlay_set_child(GTK_OVERLAY(overlay), box);

    GtkWidget *legend = gtk_label_new(legend_text);
    gtk_widget_add_css_class(legend, "fieldset-legend");
    gtk_widget_set_halign(legend, GTK_ALIGN_START);
    gtk_widget_set_valign(legend, GTK_ALIGN_START);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), legend);

    *out_inner = box;
    return overlay;
}

static GtkWidget *make_field_row(const char *label_txt, const char *val_txt, int label_w,
                                 const char *val_css_extra, GtkWidget **out_val_lbl) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(row, "field-row");

    GtkWidget *lbl = gtk_label_new(label_txt);
    gtk_widget_add_css_class(lbl, "field-label");
    gtk_widget_set_size_request(lbl, label_w, -1);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);

    GtkWidget *val = gtk_label_new(val_txt ? val_txt : "-");
    gtk_widget_add_css_class(val, "field-value");
    if (val_css_extra) gtk_widget_add_css_class(val, val_css_extra);
    gtk_widget_set_hexpand(val, TRUE);
    gtk_label_set_xalign(GTK_LABEL(val), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(val), PANGO_ELLIPSIZE_END);
    if (val_txt && strcmp(val_txt, "-") != 0)
        gtk_widget_set_tooltip_text(val, val_txt);

    gtk_box_append(GTK_BOX(row), lbl);
    gtk_box_append(GTK_BOX(row), val);
    if (out_val_lbl) *out_val_lbl = val;
    return row;
}

static GtkWidget *make_grid_2(GtkWidget *left, GtkWidget *right) {
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_grid_attach(GTK_GRID(grid), left,  0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), right, 1, 0, 1, 1);
    return grid;
}

static void clear_box(GtkWidget *box) {
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(box)) != NULL)
        gtk_box_remove(GTK_BOX(box), c);
}

/* ---------------- RENDERIZAÇÃO DAS ABAS DINÂMICAS ---------------- */

static void render_selected_gpu(AppState *st) {
    if (st->dyn.gpu_count == 0) return;
    guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(st->gpu_dropdown));
    if (idx >= (guint)st->dyn.gpu_count) idx = 0;
    GpuInfo *g = &st->dyn.gpus[idx];

    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_name), g->name);
    gtk_widget_set_tooltip_text(st->lbl_gpu_name, g->name);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_sub), g->subvendor);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_id), g->pci_id);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_chip), g->codename);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_litho), g->lithography);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_drv), g->driver);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_pcie), g->pcie);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_sclk), g->sclk);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_mclk), g->mclk);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_busy), g->busy);

    char tp[96];
    snprintf(tp, sizeof(tp), "%s • %s", g->temp, g->power);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_tp), tp);

    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_vtot), g->vram_total);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_vtype), g->vram_vendor);
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_vused), g->vram_used);
    gtk_level_bar_set_value(GTK_LEVEL_BAR(st->bar_gpu_vram), g->vram_pct);

    char query[384], logo_path[256];
    snprintf(query, sizeof(query), "%s %s %s", g->name, g->subvendor, g->driver);
    if (resolve_logo_path(query, "gpu", logo_path, sizeof(logo_path))) {
        gtk_picture_set_filename(GTK_PICTURE(st->gpu_logo_pic), logo_path);
        gtk_widget_set_visible(st->gpu_logo_box, TRUE);
    } else {
        gtk_widget_set_visible(st->gpu_logo_box, FALSE);
    }
}

static void render_selected_drive(AppState *st) {
    if (st->dyn.drive_count == 0) return;
    guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(st->drv_dropdown));
    if (idx >= (guint)st->dyn.drive_count) idx = 0;
    DriveInfo *d = &st->dyn.drives[idx];

    gtk_label_set_text(GTK_LABEL(st->lbl_drv_model), d->model);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_type), d->type);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_size), d->size);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_iface), d->interface_str);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_fw), d->firmware);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_temp), d->temp);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_serial), d->serial);

    char node_str[96];
    snprintf(node_str, sizeof(node_str), "%s (%s)", d->device, d->state);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_node), node_str);

    gtk_label_set_text(GTK_LABEL(st->lbl_drv_health), d->smart_health);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_tbw), d->smart_tbw);
    gtk_label_set_text(GTK_LABEL(st->lbl_drv_hours), d->smart_hours);

    clear_box(st->drv_parts_box);
    if (d->part_count == 0) {
        GtkWidget *empty = gtk_label_new("No partitions detected on this drive.");
        gtk_widget_add_css_class(empty, "muted-text");
        gtk_box_append(GTK_BOX(st->drv_parts_box), empty);
        return;
    }

    for (int i = 0; i < d->part_count; i++) {
        PartitionInfo *p = &d->parts[i];
        GtkWidget *item = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_add_css_class(item, "part-item");

        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        char left_s[128], right_s[300];
        snprintf(left_s, sizeof(left_s), "/dev/%s [%s]", p->name, p->fstype);
        snprintf(right_s, sizeof(right_s), "%s — %s", p->size, p->mountpoint);

        GtkWidget *l1 = gtk_label_new(left_s);
        gtk_widget_add_css_class(l1, "accent-bold");
        gtk_widget_set_halign(l1, GTK_ALIGN_START);
        gtk_widget_set_hexpand(l1, TRUE);

        GtkWidget *l2 = gtk_label_new(right_s);
        gtk_widget_add_css_class(l2, "mono-small");
        gtk_widget_set_halign(l2, GTK_ALIGN_END);

        gtk_box_append(GTK_BOX(top), l1);
        gtk_box_append(GTK_BOX(top), l2);
        gtk_box_append(GTK_BOX(item), top);

        if (p->used_str[0]) {
            GtkWidget *sub = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            GtkWidget *s1 = gtk_label_new("Used Space");
            gtk_widget_add_css_class(s1, "muted-small");
            gtk_widget_set_hexpand(s1, TRUE);
            gtk_label_set_xalign(GTK_LABEL(s1), 0.0f);
            GtkWidget *s2 = gtk_label_new(p->used_str);
            gtk_widget_add_css_class(s2, "muted-small");
            gtk_box_append(GTK_BOX(sub), s1);
            gtk_box_append(GTK_BOX(sub), s2);
            gtk_box_append(GTK_BOX(item), sub);

            GtkWidget *pb = gtk_level_bar_new();
            gtk_widget_add_css_class(pb, "thin-bar");
            gtk_level_bar_set_value(GTK_LEVEL_BAR(pb), p->used_pct);
            gtk_box_append(GTK_BOX(item), pb);
        }
        gtk_box_append(GTK_BOX(st->drv_parts_box), item);
    }
}

static void render_selected_spd(AppState *st) {
    if (st->slot_count <= 0) return;
    guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(st->spd_dropdown));
    if (idx >= (guint)st->slot_count) idx = 0;
    SpdSlot *s = &st->slots[idx];

    clear_box(st->spd_timings_box);
    if (!s->installed) {
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_size), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_speed), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_rank), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_cfg), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_volt), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_width), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_man), "Empty Slot");
        gtk_label_set_text(GTK_LABEL(st->lbl_spd_part), "Empty Slot");
        GtkWidget *m = gtk_label_new("No memory module installed in this slot.");
        gtk_widget_add_css_class(m, "muted-text");
        gtk_box_append(GTK_BOX(st->spd_timings_box), m);
        return;
    }

    char sz_type[96];
    snprintf(sz_type, sizeof(sz_type), "%s (%s)", s->size, s->type);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_size), sz_type);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_speed), s->speed);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_rank), s->rank);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_cfg), s->configured_speed);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_volt), s->voltage);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_width), s->data_width);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_man), s->manufacturer);
    gtk_label_set_text(GTK_LABEL(st->lbl_spd_part), s->part_number);

    if (s->timing_count > 0) {
        for (int i = 0; i < s->timing_count; i++) {
            GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            GtkWidget *f = gtk_label_new(s->timings[i].freq);
            gtk_widget_set_hexpand(f, TRUE);
            gtk_label_set_xalign(GTK_LABEL(f), 0.0f);
            GtkWidget *t = gtk_label_new(s->timings[i].timings);
            gtk_widget_add_css_class(t, "bold-text");
            gtk_box_append(GTK_BOX(r), f);
            gtk_box_append(GTK_BOX(r), t);
            gtk_box_append(GTK_BOX(st->spd_timings_box), r);
        }
    } else {
        GtkWidget *m = gtk_label_new("Load ee1004 / i2c-piix4 kernel modules to read EEPROM timings.");
        gtk_widget_add_css_class(m, "muted-text");
        gtk_label_set_wrap(GTK_LABEL(m), TRUE);
        gtk_box_append(GTK_BOX(st->spd_timings_box), m);
    }
}

static void setup_spd_slots(AppState *st) {
    if (st->slot_count <= 0) return;
    gtk_widget_set_visible(st->spd_locked_box, FALSE);
    gtk_widget_set_visible(st->spd_content_box, TRUE);

    const char *items[MAX_SLOTS + 1];
    char labels[MAX_SLOTS][128];
    int first_installed = 0;
    int found = 0;

    for (int i = 0; i < st->slot_count; i++) {
        snprintf(labels[i], sizeof(labels[i]), "%s %s",
                 st->slots[i].locator, st->slots[i].installed ? st->slots[i].size : "(Empty)");
        items[i] = labels[i];
        if (!found && st->slots[i].installed) {
            first_installed = i;
            found = 1;
        }
    }
    items[st->slot_count] = NULL;

    GtkStringList *sl = gtk_string_list_new(items);
    gtk_drop_down_set_model(GTK_DROP_DOWN(st->spd_dropdown), G_LIST_MODEL(sl));
    g_object_unref(sl);

    gtk_drop_down_set_selected(GTK_DROP_DOWN(st->spd_dropdown), (guint)first_installed);
    render_selected_spd(st);
}

static void update_dynamic_ui(AppState *st) {
    char buf[128];

    /* CPU Clocks */
    gtk_label_set_text(GTK_LABEL(st->lbl_mult), st->dyn.multiplier);
    for (int i = 0; i < st->dyn.core_count && i < MAX_CORES; i++) {
        if (st->lbl_core_val[i]) {
            snprintf(buf, sizeof(buf), "%.0f MHz", st->dyn.core_mhz[i]);
            gtk_label_set_text(GTK_LABEL(st->lbl_core_val[i]), buf);
        }
    }

    /* Memory */
    snprintf(buf, sizeof(buf), "%.2f GB", st->dyn.mem_total_gb);
    gtk_label_set_text(GTK_LABEL(st->lbl_mem_tot), buf);
    snprintf(buf, sizeof(buf), "%.2f GB (%.1f%%)", st->dyn.mem_used_gb, st->dyn.mem_pct * 100.0);
    gtk_label_set_text(GTK_LABEL(st->lbl_mem_used), buf);
    snprintf(buf, sizeof(buf), "%.2f GB", st->dyn.mem_avail_gb);
    gtk_label_set_text(GTK_LABEL(st->lbl_mem_avail), buf);
    snprintf(buf, sizeof(buf), "%.2f GB", st->dyn.swap_total_gb);
    gtk_label_set_text(GTK_LABEL(st->lbl_mem_swap), buf);
    gtk_level_bar_set_value(GTK_LEVEL_BAR(st->bar_mem), st->dyn.mem_pct);

    gtk_label_set_text(GTK_LABEL(st->lbl_imc_mclk), st->dyn.imc_mclk);
    gtk_label_set_text(GTK_LABEL(st->lbl_imc_uclk), st->dyn.imc_uclk);
    gtk_label_set_text(GTK_LABEL(st->lbl_imc_fclk), st->dyn.imc_fclk);
    gtk_label_set_text(GTK_LABEL(st->lbl_imc_ratio), st->dyn.imc_ratio);

    /* Power & Sensors */
    if (st->dyn.cpu_power_w >= 0.0) {
        snprintf(buf, sizeof(buf), "%.1f W", st->dyn.cpu_power_w);
        gtk_label_set_text(GTK_LABEL(st->lbl_cpu_pwr), buf);
    } else {
        gtk_label_set_text(GTK_LABEL(st->lbl_cpu_pwr), "N/A");
    }
    gtk_label_set_text(GTK_LABEL(st->lbl_gpu_pwr),
                       st->dyn.gpu_count > 0 ? st->dyn.gpus[0].power : "N/A");

    clear_box(st->sensors_box);
    char cur_chip[64] = "";
    for (int i = 0; i < st->dyn.sensor_count; i++) {
        SensorInfo *s = &st->dyn.sensors[i];
        if (strcmp(cur_chip, s->chip) != 0) {
            snprintf(cur_chip, sizeof(cur_chip), "%s", s->chip);
            GtkWidget *hdr = gtk_label_new(cur_chip);
            gtk_widget_add_css_class(hdr, "sensor-chip-hdr");
            gtk_label_set_xalign(GTK_LABEL(hdr), 0.0f);
            gtk_box_append(GTK_BOX(st->sensors_box), hdr);
        }
        char tv[64];
        if (s->crit > 0) snprintf(tv, sizeof(tv), "%.1f °C (Max %.0f°C)", s->temp, s->crit);
        else snprintf(tv, sizeof(tv), "%.1f °C", s->temp);
        const char *cls = s->temp >= 85.0 ? "temp-crit" : (s->temp >= 70.0 ? "temp-warm" : "clock-val");
        gtk_box_append(GTK_BOX(st->sensors_box), make_field_row(s->label, tv, 140, cls, NULL));
    }

    render_selected_gpu(st);
    render_selected_drive(st);
}

static gboolean on_timer_1s(gpointer ud) {
    AppState *st = (AppState *)ud;
    collect_dynamic_telemetry(&st->cpu, &st->dyn);
    update_dynamic_ui(st);
    return G_SOURCE_CONTINUE;
}

/* ---------------- CALLBACKS DE INTERAÇÃO ---------------- */

static void switch_tab(AppState *st, int idx) {
    const char *names[11] = {
        "tab-cpu", "tab-caches", "tab-board", "tab-bus", "tab-mem",
        "tab-spd", "tab-gpu", "tab-drives", "tab-sensors", "tab-bench", "tab-about"
    };
    gtk_stack_set_visible_child_name(GTK_STACK(st->stack), names[idx]);
    for (int i = 0; i < 11; i++) {
        if (i == idx) gtk_widget_add_css_class(st->tab_btns[i], "active");
        else gtk_widget_remove_css_class(st->tab_btns[i], "active");
    }
}

static void on_tab_clicked(GtkButton *btn, gpointer ud) {
    AppState *st = (AppState *)ud;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "tab-idx"));
    switch_tab(st, idx);
}

static void on_scroll_left(GtkButton *btn, gpointer ud) {
    (void)btn;
    AppState *st = (AppState *)ud;
    GtkAdjustment *adj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(st->tabs_scroll));
    gtk_adjustment_set_value(adj, gtk_adjustment_get_value(adj) - 140.0);
}

static void on_scroll_right(GtkButton *btn, gpointer ud) {
    (void)btn;
    AppState *st = (AppState *)ud;
    GtkAdjustment *adj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(st->tabs_scroll));
    gtk_adjustment_set_value(adj, gtk_adjustment_get_value(adj) + 140.0);
}

static void sync_dropdown_popover_theme(GtkWidget *dd, gboolean dark) {
    if (!dd) return;
    for (GtkWidget *c = gtk_widget_get_first_child(dd); c != NULL; c = gtk_widget_get_next_sibling(c)) {
        if (GTK_IS_POPOVER(c)) {
            if (dark) {
                gtk_widget_remove_css_class(c, "lhwdi-light");
                gtk_widget_add_css_class(c, "lhwdi-dark");
            } else {
                gtk_widget_remove_css_class(c, "lhwdi-dark");
                gtk_widget_add_css_class(c, "lhwdi-light");
            }
        }
    }
}

static void on_toggle_theme(GtkButton *btn, gpointer ud) {
    (void)btn;
    AppState *st = (AppState *)ud;
    st->dark_mode = !st->dark_mode;
    if (st->dark_mode) {
        gtk_widget_remove_css_class(st->window, "light");
        gtk_widget_add_css_class(st->window, "dark");
        gtk_button_set_label(GTK_BUTTON(st->btn_theme), "Light Mode");
    } else {
        gtk_widget_remove_css_class(st->window, "dark");
        gtk_widget_add_css_class(st->window, "light");
        gtk_button_set_label(GTK_BUTTON(st->btn_theme), "Dark Mode");
    }
    sync_dropdown_popover_theme(st->spd_dropdown, st->dark_mode);
    sync_dropdown_popover_theme(st->gpu_dropdown, st->dark_mode);
    sync_dropdown_popover_theme(st->drv_dropdown, st->dark_mode);
    sync_dropdown_popover_theme(st->bench_ref_dd, st->dark_mode);
}

static void on_unlock_spd(GtkButton *btn, gpointer ud) {
    (void)btn;
    AppState *st = (AppState *)ud;
    st->slot_count = collect_spd_slots(st->slots, MAX_SLOTS, 1);
    if (st->slot_count > 0) setup_spd_slots(st);
}

static void on_gpu_changed(GObject *obj, GParamSpec *pspec, gpointer ud) {
    (void)obj; (void)pspec;
    render_selected_gpu((AppState *)ud);
}

static void on_drv_changed(GObject *obj, GParamSpec *pspec, gpointer ud) {
    (void)obj; (void)pspec;
    render_selected_drive((AppState *)ud);
}

static void on_spd_changed(GObject *obj, GParamSpec *pspec, gpointer ud) {
    (void)obj; (void)pspec;
    render_selected_spd((AppState *)ud);
}

static void update_bench_bars(AppState *st) {
    guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(st->bench_ref_dd));
    if (idx >= G_N_ELEMENTS(BENCH_REFS)) idx = 0;
    double ref_st = BENCH_REFS[idx].st;
    double ref_mt = BENCH_REFS[idx].mt;

    char b[32];
    snprintf(b, sizeof(b), "%.1f", ref_st);
    gtk_label_set_text(GTK_LABEL(st->lbl_bar_st_ref), b);
    snprintf(b, sizeof(b), "%.1f", ref_mt);
    gtk_label_set_text(GTK_LABEL(st->lbl_bar_mt_ref), b);

    if (st->last_st > 0) {
        snprintf(b, sizeof(b), "%.1f", st->last_st);
        gtk_label_set_text(GTK_LABEL(st->lbl_bar_st_you), b);
        snprintf(b, sizeof(b), "%.1f", st->last_mt);
        gtk_label_set_text(GTK_LABEL(st->lbl_bar_mt_you), b);
    }

    double max_st = st->last_st > ref_st ? st->last_st : ref_st;
    double max_mt = st->last_mt > ref_mt ? st->last_mt : ref_mt;
    gtk_level_bar_set_value(GTK_LEVEL_BAR(st->bar_st_you), st->last_st / max_st);
    gtk_level_bar_set_value(GTK_LEVEL_BAR(st->bar_st_ref), ref_st / max_st);
    gtk_level_bar_set_value(GTK_LEVEL_BAR(st->bar_mt_you), st->last_mt / max_mt);
    gtk_level_bar_set_value(GTK_LEVEL_BAR(st->bar_mt_ref), ref_mt / max_mt);
}

static void on_ref_changed(GObject *obj, GParamSpec *pspec, gpointer ud) {
    (void)obj; (void)pspec;
    update_bench_bars((AppState *)ud);
}

static void on_bench_done(double st_s, double mt_s, double sec, void *ud) {
    AppState *st = (AppState *)ud;
    st->last_st = st_s;
    st->last_mt = mt_s;

    char b[64];
    snprintf(b, sizeof(b), "%.1f", st_s);
    gtk_label_set_text(GTK_LABEL(st->lbl_bench_st), b);
    snprintf(b, sizeof(b), "%.1f", mt_s);
    gtk_label_set_text(GTK_LABEL(st->lbl_bench_mt), b);
    snprintf(b, sizeof(b), "%.2fx", st_s > 0 ? mt_s / st_s : 1.0);
    gtk_label_set_text(GTK_LABEL(st->lbl_bench_ratio), b);
    snprintf(b, sizeof(b), "%d Threads", st->cpu.threads);
    gtk_label_set_text(GTK_LABEL(st->lbl_bench_threads), b);
    snprintf(b, sizeof(b), "Completed in %.2fs", sec);
    gtk_label_set_text(GTK_LABEL(st->lbl_bench_status), b);

    gtk_button_set_label(GTK_BUTTON(st->btn_bench), "Bench CPU");
    gtk_widget_set_sensitive(st->btn_bench, TRUE);
    update_bench_bars(st);
}

static void on_run_bench(GtkButton *btn, gpointer ud) {
    AppState *st = (AppState *)ud;
    gtk_widget_set_sensitive(GTK_WIDGET(btn), FALSE);
    gtk_button_set_label(btn, "Running...");
    gtk_label_set_text(GTK_LABEL(st->lbl_bench_status), "Testing Single-Thread and Multi-Thread (~5s)...");
    run_benchmark_async(st->cpu.threads, on_bench_done, st);
}

static void do_screenshot(AppState *st) {
    const char *vis = gtk_stack_get_visible_child_name(GTK_STACK(st->stack));
    char path[512], msg[600];
    if (capture_widget_png(st->capture_root, vis ? vis : "window", path, sizeof(path)))
        snprintf(msg, sizeof(msg), "Saved PNG: %s", g_path_get_basename(path));
    else
        snprintf(msg, sizeof(msg), "Screenshot failed.");
    gtk_label_set_text(GTK_LABEL(st->lbl_os_footer), msg);
}

static void on_screenshot_btn(GtkButton *btn, gpointer ud) {
    (void)btn;
    do_screenshot((AppState *)ud);
}

static gboolean on_key_pressed(GtkEventControllerKey *ctrl, guint keyval, guint keycode, GdkModifierType state, gpointer ud) {
    (void)ctrl; (void)keycode; (void)state;
    AppState *st = (AppState *)ud;
    if (keyval == GDK_KEY_F2) {
        do_screenshot(st);
        return TRUE;
    } else if (keyval == GDK_KEY_F11) {
        if (gtk_window_is_fullscreen(GTK_WINDOW(st->window)))
            gtk_window_unfullscreen(GTK_WINDOW(st->window));
        else
            gtk_window_fullscreen(GTK_WINDOW(st->window));
        return TRUE;
    }
    return FALSE;
}

static void on_save_txt(GtkButton *btn, gpointer ud) {
    (void)btn;
    AppState *st = (AppState *)ud;
    char path[512], msg[600];
    if (export_report_file("txt", &st->cpu, &st->mb, &st->dyn, st->slots, st->slot_count, path, sizeof(path)))
        snprintf(msg, sizeof(msg), "Saved ~/Downloads/%s", g_path_get_basename(path));
    else
        snprintf(msg, sizeof(msg), "Export TXT failed.");
    gtk_label_set_text(GTK_LABEL(st->lbl_os_footer), msg);
}

static void on_save_html(GtkButton *btn, gpointer ud) {
    (void)btn;
    AppState *st = (AppState *)ud;
    char path[512], msg[600];
    if (export_report_file("html", &st->cpu, &st->mb, &st->dyn, st->slots, st->slot_count, path, sizeof(path)))
        snprintf(msg, sizeof(msg), "Saved ~/Downloads/%s", g_path_get_basename(path));
    else
        snprintf(msg, sizeof(msg), "Export HTML failed.");
    gtk_label_set_text(GTK_LABEL(st->lbl_os_footer), msg);
}

/* ---------------- CONSTRUÇÃO DA JANELA PRINCIPAL ---------------- */

static void activate(GtkApplication *app, gpointer ud) {
    (void)ud;
    AppState *st = g_new0(AppState, 1);
    st->dark_mode = 1;
    collect_static_info(&st->cpu, &st->mb);
    collect_dynamic_telemetry(&st->cpu, &st->dyn);
    st->slot_count = collect_spd_slots(st->slots, MAX_SLOTS, 0);

    GtkCssProvider *css = gtk_css_provider_new();
    /* gtk_css_provider_load_from_path(css, "style.css"); */
    gtk_css_provider_load_from_string(css, (const char *)style_css);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    st->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(st->window), "LHWDI - Linux Hardware Detection & Information");

    if (g_win_mode == WIN_MODE_FULLSCREEN) {
        gtk_window_set_resizable(GTK_WINDOW(st->window), TRUE);
        gtk_window_fullscreen(GTK_WINDOW(st->window));
    } else if (g_win_mode == WIN_MODE_TILED) {
        gtk_window_set_default_size(GTK_WINDOW(st->window), 900, 680);
        gtk_window_set_resizable(GTK_WINDOW(st->window), TRUE);
    } else {
        gtk_window_set_default_size(GTK_WINDOW(st->window), 520, 620);
        gtk_widget_set_size_request(st->window, 520, 620);
        gtk_window_set_resizable(GTK_WINDOW(st->window), FALSE);
        gtk_window_set_modal(GTK_WINDOW(st->window), TRUE);
    }

    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_key_pressed), st);
    gtk_widget_add_controller(st->window, key_ctrl);

    st->capture_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(st->capture_root, "main-window");
    gtk_window_set_child(GTK_WINDOW(st->window), st->capture_root);

    /* TITLE BAR */
    GtkWidget *title_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(title_bar, "title-bar");
    GtkWidget *title_lbl = gtk_label_new("LHWDI - Linux Hardware Detection & Information");
    gtk_widget_set_hexpand(title_lbl, TRUE);
    gtk_label_set_xalign(GTK_LABEL(title_lbl), 0.0f);

    GtkWidget *btn_f2 = gtk_button_new_with_label("📷 F2");
    gtk_widget_add_css_class(btn_f2, "theme-btn");
    g_signal_connect(btn_f2, "clicked", G_CALLBACK(on_screenshot_btn), st);

    st->btn_theme = gtk_button_new_with_label("Light Mode");
    gtk_widget_add_css_class(st->btn_theme, "theme-btn");
    g_signal_connect(st->btn_theme, "clicked", G_CALLBACK(on_toggle_theme), st);

    gtk_box_append(GTK_BOX(title_bar), title_lbl);
    gtk_box_append(GTK_BOX(title_bar), btn_f2);
    gtk_box_append(GTK_BOX(title_bar), st->btn_theme);
    gtk_box_append(GTK_BOX(st->capture_root), title_bar);

    /* TABS BAR COM SETAS ◀ ▶ */
    GtkWidget *tabs_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(tabs_wrap, "tabs-wrapper");

    GtkWidget *btn_prev = gtk_button_new_with_label("◀");
    gtk_widget_add_css_class(btn_prev, "tabs-scroll-btn");
    g_signal_connect(btn_prev, "clicked", G_CALLBACK(on_scroll_left), st);

    st->tabs_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(st->tabs_scroll), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
    gtk_widget_set_hexpand(st->tabs_scroll, TRUE);

    GtkWidget *tabs_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    const char *tab_titles[11] = {
        "CPU", "Caches", "Mainboard", "Bus", "Memory",
        "SPD", "Graphics", "Drives", "Sensors", "Bench", "About"
    };
    for (int i = 0; i < 11; i++) {
        st->tab_btns[i] = gtk_button_new_with_label(tab_titles[i]);
        gtk_widget_add_css_class(st->tab_btns[i], "tab-btn");
        if (i == 0) gtk_widget_add_css_class(st->tab_btns[i], "active");
        g_object_set_data(G_OBJECT(st->tab_btns[i]), "tab-idx", GINT_TO_POINTER(i));
        g_signal_connect(st->tab_btns[i], "clicked", G_CALLBACK(on_tab_clicked), st);
        gtk_box_append(GTK_BOX(tabs_bar), st->tab_btns[i]);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(st->tabs_scroll), tabs_bar);

    GtkWidget *btn_next = gtk_button_new_with_label("▶");
    gtk_widget_add_css_class(btn_next, "tabs-scroll-btn");
    g_signal_connect(btn_next, "clicked", G_CALLBACK(on_scroll_right), st);

    gtk_box_append(GTK_BOX(tabs_wrap), btn_prev);
    gtk_box_append(GTK_BOX(tabs_wrap), st->tabs_scroll);
    gtk_box_append(GTK_BOX(tabs_wrap), btn_next);
    gtk_box_append(GTK_BOX(st->capture_root), tabs_wrap);

    /* STACK PRINCIPAL */
    st->stack = gtk_stack_new();
    gtk_widget_set_vexpand(st->stack, TRUE);
    gtk_box_append(GTK_BOX(st->capture_root), st->stack);

    /* ==================== TAB 1: CPU ==================== */
    GtkWidget *t_cpu = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_cpu, "tab-content");

    GtkWidget *fs_proc;
    gtk_box_append(GTK_BOX(t_cpu), make_fieldset("Processor", &fs_proc));

    GtkWidget *hdr_flex = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *hdr_fields = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(hdr_fields, TRUE);

    gtk_box_append(GTK_BOX(hdr_fields), make_field_row("Name", st->cpu.name, 84, NULL, NULL));
    gtk_box_append(GTK_BOX(hdr_fields), make_grid_2(
        make_field_row("Code Name", st->cpu.codename, 84, NULL, NULL),
        make_field_row("Technology", st->cpu.lithography, 84, "clock-val", NULL)
    ));
    gtk_box_append(GTK_BOX(hdr_fields), make_field_row("Package", st->cpu.package, 84, NULL, NULL));
    gtk_box_append(GTK_BOX(hdr_flex), hdr_fields);

    /* Logo CPU 74x74 */
    char cpu_logo[256];
    if (resolve_logo_path(st->cpu.name, "cpu", cpu_logo, sizeof(cpu_logo))) {
        GtkWidget *lbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(lbox, "hw-logo-box");
        gtk_widget_set_size_request(lbox, 74, 74);
        GtkWidget *pic = gtk_picture_new_for_filename(cpu_logo);
        gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
        gtk_box_append(GTK_BOX(lbox), pic);
        gtk_box_append(GTK_BOX(hdr_flex), lbox);
    }
    gtk_box_append(GTK_BOX(fs_proc), hdr_flex);

    char fm[96];
    snprintf(fm, sizeof(fm), "%s / %s", st->cpu.family, st->cpu.model);
    gtk_box_append(GTK_BOX(fs_proc), make_grid_2(
        make_field_row("Vendor", st->cpu.vendor, 84, NULL, NULL),
        make_field_row("Architecture", st->cpu.architecture, 84, NULL, NULL)
    ));
    gtk_box_append(GTK_BOX(fs_proc), make_grid_2(
        make_field_row("Family / Model", fm, 84, NULL, NULL),
        make_field_row("Stepping", st->cpu.stepping, 84, NULL, NULL)
    ));

    /* Flags box com scroll vertical */
    GtkWidget *flags_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *fl_lbl = gtk_label_new("Instructions");
    gtk_widget_add_css_class(fl_lbl, "field-label");
    gtk_widget_set_size_request(fl_lbl, 84, -1);
    gtk_label_set_xalign(GTK_LABEL(fl_lbl), 0.0f);

    GtkWidget *fl_sw = gtk_scrolled_window_new();
    gtk_widget_add_css_class(fl_sw, "field-value");
    gtk_widget_set_size_request(fl_sw, -1, 40);
    gtk_widget_set_hexpand(fl_sw, TRUE);
    GtkWidget *fl_val = gtk_label_new(st->cpu.flags);
    gtk_widget_add_css_class(fl_val, "flags-text");
    gtk_label_set_wrap(GTK_LABEL(fl_val), TRUE);
    gtk_label_set_xalign(GTK_LABEL(fl_val), 0.0f);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(fl_sw), fl_val);
    gtk_box_append(GTK_BOX(flags_row), fl_lbl);
    gtk_box_append(GTK_BOX(flags_row), fl_sw);
    gtk_box_append(GTK_BOX(fs_proc), flags_row);

    /* Clocks & Topology lado a lado */
    GtkWidget *fs_clocks, *fs_topo;
    GtkWidget *w_clocks = make_fieldset("Clocks", &fs_clocks);
    GtkWidget *w_topo   = make_fieldset("Topology", &fs_topo);

    char bus_b[32], mm_b[64], thr_b[32];
    snprintf(bus_b, sizeof(bus_b), "%.1f MHz", st->cpu.bus_mhz);
    snprintf(mm_b, sizeof(mm_b), "%.0f - %.0f MHz", st->cpu.min_mhz, st->cpu.max_mhz);
    snprintf(thr_b, sizeof(thr_b), "%d", st->cpu.threads);

    gtk_box_append(GTK_BOX(fs_clocks), make_field_row("Multiplier", st->dyn.multiplier, 84, "clock-val", &st->lbl_mult));
    gtk_box_append(GTK_BOX(fs_clocks), make_field_row("Bus Speed", bus_b, 84, NULL, &st->lbl_bus));
    gtk_box_append(GTK_BOX(fs_clocks), make_field_row("Min / Max", mm_b, 84, NULL, NULL));

    gtk_box_append(GTK_BOX(fs_topo), make_field_row("Cores", st->cpu.cores, 84, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_topo), make_field_row("Threads", thr_b, 84, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_topo), make_field_row("BogoMIPS", st->cpu.bogomips, 84, NULL, NULL));
    gtk_box_append(GTK_BOX(t_cpu), make_grid_2(w_clocks, w_topo));

    /* Real-Time Core Clocks */
    GtkWidget *fs_cores;
    gtk_box_append(GTK_BOX(t_cpu), make_fieldset("Real-Time Core Clocks", &fs_cores));
    GtkWidget *cores_sw = gtk_scrolled_window_new();
    gtk_widget_set_size_request(cores_sw, -1, 92);
    GtkWidget *cgrid = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(cgrid), TRUE);
    gtk_grid_set_column_spacing(GTK_GRID(cgrid), 4);
    gtk_grid_set_row_spacing(GTK_GRID(cgrid), 4);

    for (int i = 0; i < st->cpu.threads && i < MAX_CORES; i++) {
        GtkWidget *item = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(item, "core-item");
        char cl[32];
        snprintf(cl, sizeof(cl), "Core #%d", i);
        GtkWidget *l1 = gtk_label_new(cl);
        gtk_widget_set_hexpand(l1, TRUE);
        gtk_label_set_xalign(GTK_LABEL(l1), 0.0f);
        GtkWidget *l2 = gtk_label_new("-");
        gtk_widget_add_css_class(l2, "clock-val");
        st->lbl_core_val[i] = l2;
        gtk_box_append(GTK_BOX(item), l1);
        gtk_box_append(GTK_BOX(item), l2);
        gtk_grid_attach(GTK_GRID(cgrid), item, i % 2, i / 2, 1, 1);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(cores_sw), cgrid);
    gtk_box_append(GTK_BOX(fs_cores), cores_sw);
    gtk_stack_add_named(GTK_STACK(st->stack), t_cpu, "tab-cpu");

    /* ==================== TAB 2: CACHES ==================== */
    GtkWidget *t_caches = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_caches, "tab-content");
    GtkWidget *fs_cache;
    gtk_box_append(GTK_BOX(t_caches), make_fieldset("Cache Hierarchy", &fs_cache));
    for (int i = 0; i < st->cpu.cache_count; i++) {
        char cv[64];
        snprintf(cv, sizeof(cv), "%s (%s)", st->cpu.caches[i].size, st->cpu.caches[i].ways);
        gtk_box_append(GTK_BOX(fs_cache), make_field_row(st->cpu.caches[i].level, cv, 120, NULL, NULL));
    }
    gtk_stack_add_named(GTK_STACK(st->stack), t_caches, "tab-caches");

    /* ==================== TAB 3: MAINBOARD ==================== */
    GtkWidget *t_mb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_mb, "tab-content");
    GtkWidget *fs_mb, *fs_bios;
    gtk_box_append(GTK_BOX(t_mb), make_fieldset("Motherboard", &fs_mb));
    gtk_box_append(GTK_BOX(fs_mb), make_field_row("Manufacturer", st->mb.manufacturer, 100, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_mb), make_field_row("Model", st->mb.model, 100, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_mb), make_field_row("Version", st->mb.version, 100, NULL, NULL));

    gtk_box_append(GTK_BOX(t_mb), make_fieldset("BIOS / UEFI", &fs_bios));
    gtk_box_append(GTK_BOX(fs_bios), make_field_row("Brand", st->mb.bios_vendor, 100, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_bios), make_field_row("Version", st->mb.bios_version, 100, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_bios), make_field_row("Date", st->mb.bios_date, 100, NULL, NULL));
    gtk_stack_add_named(GTK_STACK(st->stack), t_mb, "tab-board");

    /* ==================== TAB 4: BUS (PCIe & USB) ==================== */
    GtkWidget *t_bus = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_bus, "tab-content");
    GtkWidget *fs_pci, *fs_usb;

    gtk_box_append(GTK_BOX(t_bus), make_fieldset("PCI Express Links (Negotiated @ Max)", &fs_pci));
    GtkWidget *pci_sw = gtk_scrolled_window_new();
    gtk_widget_set_size_request(pci_sw, -1, 175);
    GtkWidget *pci_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    for (int i = 0; i < st->mb.pci_count; i++) {
        char lbl[240];
        snprintf(lbl, sizeof(lbl), "[%s] %s", st->mb.pci_devs[i].slot, st->mb.pci_devs[i].name);
        gtk_box_append(GTK_BOX(pci_box), make_field_row(lbl, st->mb.pci_devs[i].link, 230, "clock-val", NULL));
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(pci_sw), pci_box);
    gtk_box_append(GTK_BOX(fs_pci), pci_sw);

    gtk_box_append(GTK_BOX(t_bus), make_fieldset("USB Devices", &fs_usb));
    GtkWidget *usb_sw = gtk_scrolled_window_new();
    gtk_widget_set_size_request(usb_sw, -1, 130);
    GtkWidget *usb_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    for (int i = 0; i < st->mb.usb_count; i++) {
        char lbl[240];
        snprintf(lbl, sizeof(lbl), "%s • %s", st->mb.usb_devs[i].bus_dev, st->mb.usb_devs[i].name);
        gtk_box_append(GTK_BOX(usb_box), make_field_row(lbl, st->mb.usb_devs[i].speed, 260, NULL, NULL));
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(usb_sw), usb_box);
    gtk_box_append(GTK_BOX(fs_usb), usb_sw);

    gtk_stack_add_named(GTK_STACK(st->stack), t_bus, "tab-bus");

    /* ==================== TAB 5: MEMORY ==================== */
    GtkWidget *t_mem = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_mem, "tab-content");
    GtkWidget *fs_mem;
    gtk_box_append(GTK_BOX(t_mem), make_fieldset("System RAM Usage", &fs_mem));
    gtk_box_append(GTK_BOX(fs_mem), make_field_row("Total RAM", "-", 100, NULL, &st->lbl_mem_tot));
    gtk_box_append(GTK_BOX(fs_mem), make_field_row("Used RAM", "-", 100, NULL, &st->lbl_mem_used));
    gtk_box_append(GTK_BOX(fs_mem), make_field_row("Available RAM", "-", 100, NULL, &st->lbl_mem_avail));
    gtk_box_append(GTK_BOX(fs_mem), make_field_row("Swap Total", "-", 100, NULL, &st->lbl_mem_swap));
    st->bar_mem = gtk_level_bar_new();
    gtk_box_append(GTK_BOX(fs_mem), st->bar_mem);

    GtkWidget *fs_imc;
    gtk_box_append(GTK_BOX(t_mem), make_fieldset("Memory Controller (IMC)", &fs_imc));
    gtk_box_append(GTK_BOX(fs_imc), make_grid_2(
        make_field_row("DRAM (MCLK)", "-", 88, "clock-val", &st->lbl_imc_mclk),
        make_field_row("Uncore (UCLK)", "-", 88, NULL, &st->lbl_imc_uclk)
    ));
    gtk_box_append(GTK_BOX(fs_imc), make_grid_2(
        make_field_row("Fabric (FCLK)", "-", 88, "clock-val", &st->lbl_imc_fclk),
        make_field_row("Ratio Mode", "-", 88, NULL, &st->lbl_imc_ratio)
    ));
    gtk_stack_add_named(GTK_STACK(st->stack), t_mem, "tab-mem");

    /* ==================== TAB 6: SPD ==================== */
    GtkWidget *t_spd = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_spd, "tab-content");
    GtkWidget *fs_spd;
    gtk_box_append(GTK_BOX(t_spd), make_fieldset("Memory Slot Selection", &fs_spd));

    st->spd_locked_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(st->spd_locked_box, 20);
    gtk_widget_set_margin_bottom(st->spd_locked_box, 20);
    GtkWidget *lock_lbl = gtk_label_new("Reading via dmidecode is not authorized.");
    gtk_widget_add_css_class(lock_lbl, "muted-text");
    GtkWidget *btn_unlock = gtk_button_new_with_label("Read SPD Modules");
    gtk_widget_add_css_class(btn_unlock, "btn-action");
    gtk_widget_set_halign(btn_unlock, GTK_ALIGN_CENTER);
    g_signal_connect(btn_unlock, "clicked", G_CALLBACK(on_unlock_spd), st);
    gtk_box_append(GTK_BOX(st->spd_locked_box), lock_lbl);
    gtk_box_append(GTK_BOX(st->spd_locked_box), btn_unlock);
    gtk_box_append(GTK_BOX(fs_spd), st->spd_locked_box);

    st->spd_content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_visible(st->spd_content_box, FALSE);
    st->spd_dropdown = gtk_drop_down_new_from_strings((const char *[]){ "Slot 0", NULL });
    g_signal_connect(st->spd_dropdown, "notify::selected", G_CALLBACK(on_spd_changed), st);
    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *slbl = gtk_label_new("Slot");
    gtk_widget_add_css_class(slbl, "field-label");
    gtk_widget_set_size_request(slbl, 96, -1);
    gtk_label_set_xalign(GTK_LABEL(slbl), 0.0f);
    gtk_widget_set_hexpand(st->spd_dropdown, TRUE);
    gtk_box_append(GTK_BOX(srow), slbl);
    gtk_box_append(GTK_BOX(srow), st->spd_dropdown);
    gtk_box_append(GTK_BOX(st->spd_content_box), srow);

    gtk_box_append(GTK_BOX(st->spd_content_box), make_grid_2(
        make_field_row("Module Size", "-", 96, NULL, &st->lbl_spd_size),
        make_field_row("Max Bandwidth", "-", 88, NULL, &st->lbl_spd_speed)
    ));
    gtk_box_append(GTK_BOX(st->spd_content_box), make_grid_2(
        make_field_row("Ranks", "-", 96, NULL, &st->lbl_spd_rank),
        make_field_row("Active Clock", "-", 88, NULL, &st->lbl_spd_cfg)
    ));
    gtk_box_append(GTK_BOX(st->spd_content_box), make_grid_2(
        make_field_row("Voltage", "-", 96, NULL, &st->lbl_spd_volt),
        make_field_row("Data Width", "-", 88, NULL, &st->lbl_spd_width)
    ));
    gtk_box_append(GTK_BOX(st->spd_content_box), make_field_row("Manufacturer", "-", 96, NULL, &st->lbl_spd_man));
    gtk_box_append(GTK_BOX(st->spd_content_box), make_field_row("Part Number", "-", 96, NULL, &st->lbl_spd_part));

    GtkWidget *fs_tim;
    gtk_box_append(GTK_BOX(st->spd_content_box), make_fieldset("Timings Table (JEDEC / XMP)", &fs_tim));
    st->spd_timings_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_box_append(GTK_BOX(fs_tim), st->spd_timings_box);
    gtk_box_append(GTK_BOX(fs_spd), st->spd_content_box);
    setup_spd_slots(st);
    gtk_stack_add_named(GTK_STACK(st->stack), t_spd, "tab-spd");

    /* ==================== TAB 7: GRAPHICS ==================== */
    GtkWidget *t_gpu = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_gpu, "tab-content");
    GtkWidget *fs_gdev;
    gtk_box_append(GTK_BOX(t_gpu), make_fieldset("Display Device Selection", &fs_gdev));

    const char *gpu_items[MAX_GPUS + 1];
    char gpu_labels[MAX_GPUS][300];
    for (int i = 0; i < st->dyn.gpu_count; i++) {
        snprintf(gpu_labels[i], sizeof(gpu_labels[i]), "%s: %s", st->dyn.gpus[i].card, st->dyn.gpus[i].name);
        gpu_items[i] = gpu_labels[i];
    }
    if (st->dyn.gpu_count == 0) { gpu_items[0] = "No GPU"; gpu_items[1] = NULL; }
    else gpu_items[st->dyn.gpu_count] = NULL;

    st->gpu_dropdown = gtk_drop_down_new_from_strings(gpu_items);
    gtk_widget_set_hexpand(st->gpu_dropdown, TRUE);
    g_signal_connect(st->gpu_dropdown, "notify::selected", G_CALLBACK(on_gpu_changed), st);

    GtkWidget *grow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *glbl = gtk_label_new("Adapter");
    gtk_widget_add_css_class(glbl, "field-label");
    gtk_widget_set_size_request(glbl, 82, -1);
    gtk_label_set_xalign(GTK_LABEL(glbl), 0.0f);
    gtk_box_append(GTK_BOX(grow), glbl);
    gtk_box_append(GTK_BOX(grow), st->gpu_dropdown);
    gtk_box_append(GTK_BOX(fs_gdev), grow);

    GtkWidget *gflex = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *gfields = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(gfields, TRUE);
    gtk_box_append(GTK_BOX(gfields), make_field_row("GPU Name", "-", 82, NULL, &st->lbl_gpu_name));
    gtk_box_append(GTK_BOX(gfields), make_field_row("Board Partner", "-", 82, NULL, &st->lbl_gpu_sub));
    gtk_box_append(GTK_BOX(gfields), make_field_row("Device ID", "-", 82, NULL, &st->lbl_gpu_id));
    gtk_box_append(GTK_BOX(gflex), gfields);

    st->gpu_logo_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(st->gpu_logo_box, "hw-logo-box");
    gtk_widget_set_size_request(st->gpu_logo_box, 74, 74);
    st->gpu_logo_pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(st->gpu_logo_pic), GTK_CONTENT_FIT_CONTAIN);
    gtk_box_append(GTK_BOX(st->gpu_logo_box), st->gpu_logo_pic);
    gtk_box_append(GTK_BOX(gflex), st->gpu_logo_box);
    gtk_box_append(GTK_BOX(fs_gdev), gflex);

    gtk_box_append(GTK_BOX(fs_gdev), make_grid_2(
        make_field_row("GPU Chip", "-", 82, NULL, &st->lbl_gpu_chip),
        make_field_row("Technology", "-", 82, "clock-val", &st->lbl_gpu_litho)
    ));
    gtk_box_append(GTK_BOX(fs_gdev), make_grid_2(
        make_field_row("Kernel Driver", "-", 82, NULL, &st->lbl_gpu_drv),
        make_field_row("Bus Interface", "-", 82, NULL, &st->lbl_gpu_pcie)
    ));

    GtkWidget *fs_gclk, *fs_gsens;
    GtkWidget *wgclk = make_fieldset("Clocks (Real-Time)", &fs_gclk);
    GtkWidget *wgsen = make_fieldset("Sensors & Load", &fs_gsens);
    gtk_box_append(GTK_BOX(fs_gclk), make_field_row("GPU Core", "-", 82, "clock-val", &st->lbl_gpu_sclk));
    gtk_box_append(GTK_BOX(fs_gclk), make_field_row("Memory", "-", 82, NULL, &st->lbl_gpu_mclk));
    gtk_box_append(GTK_BOX(fs_gsens), make_field_row("GPU Load", "-", 82, NULL, &st->lbl_gpu_busy));
    gtk_box_append(GTK_BOX(fs_gsens), make_field_row("Temp / Power", "-", 82, NULL, &st->lbl_gpu_tp));
    gtk_box_append(GTK_BOX(t_gpu), make_grid_2(wgclk, wgsen));

    GtkWidget *fs_vram;
    gtk_box_append(GTK_BOX(t_gpu), make_fieldset("Memory (VRAM)", &fs_vram));
    gtk_box_append(GTK_BOX(fs_vram), make_grid_2(
        make_field_row("Size", "-", 82, NULL, &st->lbl_gpu_vtot),
        make_field_row("Type / Vendor", "-", 88, NULL, &st->lbl_gpu_vtype)
    ));
    gtk_box_append(GTK_BOX(fs_vram), make_field_row("Used VRAM", "-", 82, NULL, &st->lbl_gpu_vused));
    st->bar_gpu_vram = gtk_level_bar_new();
    gtk_box_append(GTK_BOX(fs_vram), st->bar_gpu_vram);
    gtk_stack_add_named(GTK_STACK(st->stack), t_gpu, "tab-gpu");

    /* ==================== TAB 8: DRIVES ==================== */
    GtkWidget *t_drv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_drv, "tab-content");
    GtkWidget *fs_drv;
    gtk_box_append(GTK_BOX(t_drv), make_fieldset("Storage Device Selection", &fs_drv));

    const char *drv_items[MAX_DRIVES + 1];
    char drv_labels[MAX_DRIVES][220];
    for (int i = 0; i < st->dyn.drive_count; i++) {
        snprintf(drv_labels[i], sizeof(drv_labels[i]), "%s — %s", st->dyn.drives[i].device, st->dyn.drives[i].model);
        drv_items[i] = drv_labels[i];
    }
    if (st->dyn.drive_count == 0) { drv_items[0] = "No Drives"; drv_items[1] = NULL; }
    else drv_items[st->dyn.drive_count] = NULL;

    st->drv_dropdown = gtk_drop_down_new_from_strings(drv_items);
    gtk_widget_set_hexpand(st->drv_dropdown, TRUE);
    g_signal_connect(st->drv_dropdown, "notify::selected", G_CALLBACK(on_drv_changed), st);

    GtkWidget *drow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *dlbl = gtk_label_new("Drive");
    gtk_widget_add_css_class(dlbl, "field-label");
    gtk_widget_set_size_request(dlbl, 96, -1);
    gtk_label_set_xalign(GTK_LABEL(dlbl), 0.0f);
    gtk_box_append(GTK_BOX(drow), dlbl);
    gtk_box_append(GTK_BOX(drow), st->drv_dropdown);
    gtk_box_append(GTK_BOX(fs_drv), drow);

    gtk_box_append(GTK_BOX(fs_drv), make_field_row("Model", "-", 96, "bold-text", &st->lbl_drv_model));
    gtk_box_append(GTK_BOX(fs_drv), make_grid_2(
        make_field_row("Type", "-", 96, NULL, &st->lbl_drv_type),
        make_field_row("Capacity", "-", 88, NULL, &st->lbl_drv_size)
    ));
    gtk_box_append(GTK_BOX(fs_drv), make_field_row("Interface", "-", 96, NULL, &st->lbl_drv_iface));
    gtk_box_append(GTK_BOX(fs_drv), make_grid_2(
        make_field_row("Firmware", "-", 96, NULL, &st->lbl_drv_fw),
        make_field_row("Temperature", "-", 88, "clock-val", &st->lbl_drv_temp)
    ));
    gtk_box_append(GTK_BOX(fs_drv), make_grid_2(
        make_field_row("Serial Number", "-", 96, NULL, &st->lbl_drv_serial),
        make_field_row("Device Node", "-", 88, NULL, &st->lbl_drv_node)
    ));
    gtk_box_append(GTK_BOX(fs_drv), make_grid_2(
        make_field_row("S.M.A.R.T. Health", "-", 96, "clock-val", &st->lbl_drv_health),
        make_field_row("Power-On Time", "-", 88, NULL, &st->lbl_drv_hours)
    ));
    gtk_box_append(GTK_BOX(fs_drv), make_field_row("Total Host Writes", "-", 96, NULL, &st->lbl_drv_tbw));

    GtkWidget *fs_parts;
    gtk_box_append(GTK_BOX(t_drv), make_fieldset("Partitions & Mount Points", &fs_parts));
    GtkWidget *psw = gtk_scrolled_window_new();
    gtk_widget_set_size_request(psw, -1, 115);
    st->drv_parts_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(psw), st->drv_parts_box);
    gtk_box_append(GTK_BOX(fs_parts), psw);
    gtk_stack_add_named(GTK_STACK(st->stack), t_drv, "tab-drives");

    /* ==================== TAB 9: SENSORS ==================== */
    GtkWidget *t_sens = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_sens, "tab-content");
    GtkWidget *fs_pwr, *fs_hwmon;
    gtk_box_append(GTK_BOX(t_sens), make_fieldset("Power Consumption (RAPL / HWMON)", &fs_pwr));
    gtk_box_append(GTK_BOX(fs_pwr), make_grid_2(
        make_field_row("CPU Package", "-", 88, "clock-val", &st->lbl_cpu_pwr),
        make_field_row("GPU Board", "-", 88, NULL, &st->lbl_gpu_pwr)
    ));

    gtk_box_append(GTK_BOX(t_sens), make_fieldset("Hardware Temperatures (HWMON)", &fs_hwmon));
    GtkWidget *ssw = gtk_scrolled_window_new();
    gtk_widget_set_size_request(ssw, -1, 250);
    st->sensors_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ssw), st->sensors_box);
    gtk_box_append(GTK_BOX(fs_hwmon), ssw);
    gtk_stack_add_named(GTK_STACK(st->stack), t_sens, "tab-sensors");

    /* ==================== TAB 10: BENCH ==================== */
    GtkWidget *t_bench = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_bench, "tab-content");
    GtkWidget *fs_b1, *fs_b2;
    gtk_box_append(GTK_BOX(t_bench), make_fieldset("CPU Benchmark (Native C Multi-Thread Engine)", &fs_b1));

    GtkWidget *btop = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    st->btn_bench = gtk_button_new_with_label("Bench CPU");
    gtk_widget_add_css_class(st->btn_bench, "btn-action");
    g_signal_connect(st->btn_bench, "clicked", G_CALLBACK(on_run_bench), st);
    st->lbl_bench_status = gtk_label_new("Ready to start (~5s)");
    gtk_widget_add_css_class(st->lbl_bench_status, "muted-text");
    gtk_widget_set_hexpand(st->lbl_bench_status, TRUE);
    gtk_label_set_xalign(GTK_LABEL(st->lbl_bench_status), 1.0f);
    gtk_box_append(GTK_BOX(btop), st->btn_bench);
    gtk_box_append(GTK_BOX(btop), st->lbl_bench_status);
    gtk_box_append(GTK_BOX(fs_b1), btop);

    gtk_box_append(GTK_BOX(fs_b1), make_grid_2(
        make_field_row("CPU Single Thread", "-", 112, "clock-val", &st->lbl_bench_st),
        make_field_row("CPU Multi Thread", "-", 112, "accent-bold", &st->lbl_bench_mt)
    ));
    gtk_box_append(GTK_BOX(fs_b1), make_grid_2(
        make_field_row("Multi Thread Ratio", "-", 112, NULL, &st->lbl_bench_ratio),
        make_field_row("Threads Tested", "-", 112, NULL, &st->lbl_bench_threads)
    ));

    gtk_box_append(GTK_BOX(t_bench), make_fieldset("Reference Comparison", &fs_b2));
    const char *ref_items[G_N_ELEMENTS(BENCH_REFS) + 1];
    for (guint i = 0; i < G_N_ELEMENTS(BENCH_REFS); i++) ref_items[i] = BENCH_REFS[i].label;
    ref_items[G_N_ELEMENTS(BENCH_REFS)] = NULL;
    st->bench_ref_dd = gtk_drop_down_new_from_strings(ref_items);
    gtk_widget_set_hexpand(st->bench_ref_dd, TRUE);
    g_signal_connect(st->bench_ref_dd, "notify::selected", G_CALLBACK(on_ref_changed), st);

    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *rlbl = gtk_label_new("Reference CPU");
    gtk_widget_add_css_class(rlbl, "field-label");
    gtk_widget_set_size_request(rlbl, 96, -1);
    gtk_label_set_xalign(GTK_LABEL(rlbl), 0.0f);
    gtk_box_append(GTK_BOX(rrow), rlbl);
    gtk_box_append(GTK_BOX(rrow), st->bench_ref_dd);
    gtk_box_append(GTK_BOX(fs_b2), rrow);

    /* 4 Barras de comparação iguais ao HTML */
    const char *blabels[4] = { "Your CPU (Single)", "Reference (Single)", "Your CPU (Multi)", "Reference (Multi)" };
    GtkWidget **vlbls[4]   = { &st->lbl_bar_st_you, &st->lbl_bar_st_ref, &st->lbl_bar_mt_you, &st->lbl_bar_mt_ref };
    GtkWidget **vbars[4]   = { &st->bar_st_you, &st->bar_st_ref, &st->bar_mt_you, &st->bar_mt_ref };
    const char *bcls[4]    = { "bar-blue", "bar-gray", "bar-purple", "bar-gray" };

    for (int i = 0; i < 4; i++) {
        GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget *l = gtk_label_new(blabels[i]);
        gtk_widget_set_hexpand(l, TRUE);
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        *vlbls[i] = gtk_label_new("-");
        gtk_box_append(GTK_BOX(hdr), l);
        gtk_box_append(GTK_BOX(hdr), *vlbls[i]);
        gtk_box_append(GTK_BOX(fs_b2), hdr);

        *vbars[i] = gtk_level_bar_new();
        gtk_widget_add_css_class(*vbars[i], "thin-bar");
        gtk_widget_add_css_class(*vbars[i], bcls[i]);
        gtk_box_append(GTK_BOX(fs_b2), *vbars[i]);
    }
    update_bench_bars(st);
    gtk_stack_add_named(GTK_STACK(st->stack), t_bench, "tab-bench");

    /* ==================== TAB 11: ABOUT ==================== */
    GtkWidget *t_about = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(t_about, "tab-content");
    GtkWidget *fs_ab1, *fs_ab2, *fs_ab3;
    gtk_box_append(GTK_BOX(t_about), make_fieldset("LHWDI — Linux Hardware Detection & Information", &fs_ab1));

    GtkWidget *ab_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_top(ab_top, 8);
    gtk_widget_set_margin_bottom(ab_top, 4);
    GtkWidget *badge = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(badge, "lhwdi-badge");
    gtk_widget_set_size_request(badge, 46, 46);
    GtkWidget *b1 = gtk_label_new("LHWDI");
    GtkWidget *b2 = gtk_label_new("GTK4/C");
    gtk_widget_add_css_class(b2, "badge-sub");
    gtk_box_append(GTK_BOX(badge), b1);
    gtk_box_append(GTK_BOX(badge), b2);

    GtkWidget *ab_txt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *ab_t1 = gtk_label_new("LHWDI - Linux Hardware Detection & Information v1.0");
    gtk_widget_add_css_class(ab_t1, "bold-text");
    gtk_label_set_xalign(GTK_LABEL(ab_t1), 0.0f);
    GtkWidget *ab_t2 = gtk_label_new("Native C11 + GTK4 telemetry, SPD/EEPROM, storage, and CPU benchmark utility.");
    gtk_widget_add_css_class(ab_t2, "muted-small");
    gtk_label_set_wrap(GTK_LABEL(ab_t2), TRUE);
    gtk_label_set_xalign(GTK_LABEL(ab_t2), 0.0f);
    gtk_box_append(GTK_BOX(ab_txt), ab_t1);
    gtk_box_append(GTK_BOX(ab_txt), ab_t2);
    gtk_box_append(GTK_BOX(ab_top), badge);
    gtk_box_append(GTK_BOX(ab_top), ab_txt);
    gtk_box_append(GTK_BOX(fs_ab1), ab_top);

    GtkWidget *credits = gtk_label_new(
        "Author & Engineering: David Martinz (gandhimartinz.eng.br)\n"
        "Co-Development & Architecture: Google Gemini AI\n"
        "Tech Stack: C11 Native Engine (gcc -O3) • GTK4 • Linux sysfs / procfs\n"
        "Shortcuts: Press F2 or click 📷 F2 to save a PNG screenshot to ~/Downloads"
    );
    gtk_widget_add_css_class(credits, "credits-box");
    gtk_label_set_xalign(GTK_LABEL(credits), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(credits), TRUE);
    gtk_box_append(GTK_BOX(fs_ab1), credits);

    gtk_box_append(GTK_BOX(t_about), make_fieldset("Operating System & Runtime Environment", &fs_ab2));
    gtk_box_append(GTK_BOX(fs_ab2), make_field_row("Distribution", st->mb.os_desc, 96, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_ab2), make_grid_2(
        make_field_row("Kernel", st->mb.kernel, 96, NULL, NULL),
        make_field_row("Uptime", st->mb.uptime, 84, NULL, NULL)
    ));
    gtk_box_append(GTK_BOX(fs_ab2), make_field_row("Host / Desktop", st->mb.desktop, 96, NULL, NULL));
    gtk_box_append(GTK_BOX(fs_ab2), make_field_row("Native Compiler", st->mb.gcc_ver, 96, NULL, NULL));

    gtk_box_append(GTK_BOX(t_about), make_fieldset("Tools & Validation", &fs_ab3));
    GtkWidget *trow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *tl = gtk_label_new("Export full report to ~/Downloads:");
    gtk_widget_add_css_class(tl, "muted-small");
    gtk_widget_set_hexpand(tl, TRUE);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    GtkWidget *bt1 = gtk_button_new_with_label("Save Report (.TXT)");
    GtkWidget *bt2 = gtk_button_new_with_label("Validation (.HTML)");
    gtk_widget_add_css_class(bt1, "btn-action");
    gtk_widget_add_css_class(bt2, "btn-action");
    g_signal_connect(bt1, "clicked", G_CALLBACK(on_save_txt), st);
    g_signal_connect(bt2, "clicked", G_CALLBACK(on_save_html), st);
    gtk_box_append(GTK_BOX(trow), tl);
    gtk_box_append(GTK_BOX(trow), bt1);
    gtk_box_append(GTK_BOX(trow), bt2);
    gtk_box_append(GTK_BOX(fs_ab3), trow);
    gtk_stack_add_named(GTK_STACK(st->stack), t_about, "tab-about");

    /* FOOTER */
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(footer, "footer");
    st->lbl_os_footer = gtk_label_new(st->mb.os_desc);
    gtk_widget_set_hexpand(st->lbl_os_footer, TRUE);
    gtk_label_set_xalign(GTK_LABEL(st->lbl_os_footer), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(st->lbl_os_footer), PANGO_ELLIPSIZE_END);

    GtkWidget *f_txt = gtk_button_new_with_label("Save TXT");
    GtkWidget *f_htm = gtk_button_new_with_label("Save HTML");
    gtk_widget_add_css_class(f_txt, "btn-save-txt");
    gtk_widget_add_css_class(f_htm, "btn-save-html");
    g_signal_connect(f_txt, "clicked", G_CALLBACK(on_save_txt), st);
    g_signal_connect(f_htm, "clicked", G_CALLBACK(on_save_html), st);

    gtk_box_append(GTK_BOX(footer), st->lbl_os_footer);
    gtk_box_append(GTK_BOX(footer), f_txt);
    gtk_box_append(GTK_BOX(footer), f_htm);
    gtk_box_append(GTK_BOX(st->capture_root), footer);

    update_dynamic_ui(st);
    g_timeout_add_seconds(1, on_timer_1s, st);

    sync_dropdown_popover_theme(st->spd_dropdown, TRUE);
    sync_dropdown_popover_theme(st->gpu_dropdown, TRUE);
    sync_dropdown_popover_theme(st->drv_dropdown, TRUE);
    sync_dropdown_popover_theme(st->bench_ref_dd, TRUE);
    gtk_window_present(GTK_WINDOW(st->window));
}

static int run_cli_export(const char *fmt) {
    CpuStatic cpu;
    BoardStatic mb;
    DynamicTelemetry dyn;
    SpdSlot slots[MAX_SLOTS];
    char out_path[1024];

    collect_static_info(&cpu, &mb);
    collect_dynamic_telemetry(&cpu, &dyn);
    int slot_count = collect_spd_slots(slots, MAX_SLOTS, 0);
    if (slot_count < 0) slot_count = 0;

    if (export_report_file(fmt, &cpu, &mb, &dyn, slots, slot_count, out_path, sizeof(out_path))) {
        printf("Report (%s) saved to: %s\n", fmt, out_path);
        return 0;
    }

    fprintf(stderr, "Failed to export %s report.\n", fmt);
    return 1;
}

int main(int argc, char **argv) {
    const char *export_fmt = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--floating") == 0 || strcmp(argv[i], "-w") == 0) {
            g_win_mode = WIN_MODE_FLOATING;
        } else if (strcmp(argv[i], "--tiled") == 0 || strcmp(argv[i], "-t") == 0) {
            g_win_mode = WIN_MODE_TILED;
        } else if (strcmp(argv[i], "--fullscreen") == 0 || strcmp(argv[i], "-f") == 0) {
            g_win_mode = WIN_MODE_FULLSCREEN;
        } else if (strcmp(argv[i], "--export-txt") == 0) {
            export_fmt = "txt";
        } else if (strcmp(argv[i], "--export-html") == 0) {
            export_fmt = "html";
        } else if (strncmp(argv[i], "--export=", 9) == 0) {
            const char *val = argv[i] + 9;
            if (strcmp(val, "txt") == 0 || strcmp(val, "html") == 0) {
                export_fmt = val;
            } else {
                fprintf(stderr, "Invalid export format '%s'. Expected 'txt' or 'html'.\n", val);
                return 1;
            }
        } else if (strcmp(argv[i], "--export") == 0 || strcmp(argv[i], "-e") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Option %s requires an argument: txt or html\n", argv[i]);
                return 1;
            }
            const char *val = argv[++i];
            if (strcmp(val, "txt") == 0 || strcmp(val, "html") == 0) {
                export_fmt = val;
            } else {
                fprintf(stderr, "Invalid export format '%s'. Expected 'txt' or 'html'.\n", val);
                return 1;
            }
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("LHWDI - Linux Hardware Detection & Information (GTK4 Native C)\n"
                   "Usage: %s [OPTIONS]\n\n"
                   "Options:\n"
                   "  -w, --floating           Compact 520x620 floating window (default)\n"
                   "  -t, --tiled              Resizable window for tiling WMs (i3 / Hyprland / Sway)\n"
                   "  -f, --fullscreen         Start in fullscreen mode (F11 toggles)\n"
                   "  -e, --export <txt|html>  Export system report to ~/Downloads (headless CLI) and exit\n"
                   "      --export-txt         Shortcut for --export txt\n"
                   "      --export-html        Shortcut for --export html\n"
                   "  -h, --help               Show this help message\n", argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s (use --help for usage)\n", argv[i]);
            return 1;
        }
    }

    if (export_fmt != NULL) {
        return run_cli_export(export_fmt);
    }

    GtkApplication *app = gtk_application_new("br.eng.gandhimartinz.lhwdi", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), 0, NULL);
    g_object_unref(app);
    return status;
}
