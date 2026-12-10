#ifndef LHWDI_H
#define LHWDI_H

#include <gtk/gtk.h>
#include <stdint.h>

#define MAX_CORES    128
#define MAX_CACHES   16
#define MAX_SLOTS    16
#define MAX_TIMINGS  24
#define MAX_GPUS     8
#define MAX_DRIVES   16
#define MAX_PARTS    16
#define MAX_SENSORS  64
#define MAX_PCI_DEVS 48
#define MAX_USB_DEVS 32

typedef struct {
    char level[32];
    char size[32];
    char ways[32];
} CacheInfo;

typedef struct {
    char name[256];
    char vendor[64];
    char codename[128];
    char lithography[64];
    char package[128];
    char architecture[32];
    char family[32];
    char model[32];
    char stepping[32];
    char cores[32];
    int  threads;
    double min_mhz;
    double max_mhz;
    double bus_mhz;
    char bogomips[32];
    char flags[2048];
    CacheInfo caches[MAX_CACHES];
    int cache_count;
} CpuStatic;

typedef struct {
    char slot[32];
    char name[192];
    char link[64];
} PciDeviceInfo;

typedef struct {
    char bus_dev[32];
    char name[192];
    char speed[32];
} UsbDeviceInfo;

typedef struct {
    char manufacturer[128];
    char model[128];
    char version[64];
    char bios_vendor[128];
    char bios_version[64];
    char bios_date[64];
    char os_desc[256];
    char hostname[128];
    char kernel[128];
    char uptime[64];
    char desktop[128];
    char gcc_ver[128];
    PciDeviceInfo pci_devs[MAX_PCI_DEVS];
    int pci_count;
    UsbDeviceInfo usb_devs[MAX_USB_DEVS];
    int usb_count;
} BoardStatic;

typedef struct {
    char freq[48];
    char timings[48];
} JedecTiming;

typedef struct {
    int  installed;
    char locator[64];
    char size[32];
    char type[32];
    char speed[32];
    char configured_speed[32];
    char voltage[32];
    char rank[64];
    char data_width[32];
    char manufacturer[128];
    char part_number[128];
    char xmp[128];
    JedecTiming timings[MAX_TIMINGS];
    int timing_count;
} SpdSlot;

typedef struct {
    char card[32];
    char name[256];
    char codename[128];
    char lithography[64];
    char subvendor[64];
    char pci_id[64];
    char driver[64];
    char pcie[64];
    char vram_total[64];
    char vram_used[64];
    double vram_pct;
    char vram_vendor[32];
    char busy[32];
    char sclk[32];
    char mclk[32];
    char temp[32];
    char power[32];
} GpuInfo;

typedef struct {
    char name[64];
    char fstype[32];
    char size[32];
    char mountpoint[256];
    char used_str[128];
    double used_pct;
} PartitionInfo;

typedef struct {
    char device[64];
    char model[128];
    char type[64];
    char interface_str[128];
    char size[64];
    char serial[64];
    char firmware[64];
    char temp[32];
    char state[32];
    char smart_health[64];
    char smart_tbw[64];
    char smart_hours[64];
    PartitionInfo parts[MAX_PARTS];
    int part_count;
} DriveInfo;

typedef struct {
    char chip[64];
    char label[64];
    double temp;
    double crit;
} SensorInfo;

typedef struct {
    double core_mhz[MAX_CORES];
    int core_count;
    char multiplier[64];
    double mem_total_gb;
    double mem_used_gb;
    double mem_avail_gb;
    double swap_total_gb;
    double mem_pct;
    char imc_mclk[32];
    char imc_uclk[32];
    char imc_fclk[32];
    char imc_ratio[32];
    double cpu_power_w;
    GpuInfo gpus[MAX_GPUS];
    int gpu_count;
    DriveInfo drives[MAX_DRIVES];
    int drive_count;
    SensorInfo sensors[MAX_SENSORS];
    int sensor_count;
} DynamicTelemetry;

void     collect_static_info(CpuStatic *cpu, BoardStatic *mb);
void     collect_dynamic_telemetry(const CpuStatic *cpu, DynamicTelemetry *dyn);
int      collect_spd_slots(SpdSlot *slots, int max_slots, int use_pkexec);
gboolean resolve_logo_path(const char *hw_name, const char *hw_type, char *out_path, size_t out_sz);

void     run_benchmark_async(int num_threads, void (*on_done)(double st, double mt, double sec, void *ud), void *ud);
gboolean capture_widget_png(GtkWidget *widget, const char *tab_slug, char *out_path, size_t out_sz);
gboolean export_report_file(const char *fmt, const CpuStatic *cpu, const BoardStatic *mb,
                            const DynamicTelemetry *dyn, const SpdSlot *slots, int slot_count,
                            char *out_path, size_t out_sz);

#endif
