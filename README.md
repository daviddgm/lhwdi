# LHWDI — Linux Hardware Detection & Information

A lightweight, native-feeling hardware telemetry, system inspection, and CPU benchmarking utility for Linux, designed with a clean desktop interface inspired by the classic **CPUID CPU-Z** for Windows.

LHWDI is available in **two editions**:
1. **Native C11 + GTK4 Edition (`lhwdi-gtk`):** Standalone compiled binary with embedded CSS styling, zero Python/browser runtime overhead, native Wayland/X11 support, and CLI window-mode flags.
2. **Hybrid Python + Webview Edition (`lhwdi.py`):** Flask REST backend paired with `pywebview` and an on-the-fly compiled C11 benchmark library.

## Overview & Design Philosophy

**LHWDI** brings the familiar, compact, tabbed layout of **CPU-Z** to Linux desktops—combining real-time `/sys` and `/proc` kernel telemetry with an ergonomic, low-overhead interface.

* **CPU-Z Inspired Interface:** Compact fixed-window layout (`520×620`) with categorized tabs (*CPU, Caches, Mainboard, Memory, SPD, Graphics, Drives, Sensors, Bench, About*), real-time per-core frequency grids, and both **Dark Mode** and **Light Mode** themes.
* **Processor & GPU Badges:** Features dedicated hardware logo boxes alongside processor and graphics adapter headers, dynamically matching detected CPU/GPU models against a local badge index.
* **Native C11 Benchmark Engine:** Multi-threaded `pthreads` FPU/ALU stress test compiled with `-O3 -march=native` for accurate, GIL-free Single-Thread and Multi-Thread CPU benchmarking against reference processors.

## Key Features

* **CPU:** Detailed processor identification (Name, Vendor, Architecture, Family/Model/Stepping, Instruction Flags), min/max frequency limits, core/thread topology, BogoMIPS, and live 1-second per-core clock polling.
* **Caches:** Full L1d, L1i, L2, and L3 cache hierarchy breakdown with size and associativity ways.
* **Mainboard & BIOS:** Motherboard manufacturer, model, revision, and UEFI/BIOS vendor, version, and release date via DMI sysfs.
* **Memory & SPD:** Live RAM/Swap usage bars plus slot-by-slot DIMM inspection (`dmidecode` + `decode-dimms` EEPROM parsing for JEDEC/XMP timings, rank, voltage, and DRAM manufacturer), automatically pre-selecting the first populated memory slot.
* **Graphics (GPU):** Multi-GPU selector showing board partner, PCI Device ID, active kernel driver, PCIe link width/speed, real-time core/memory clocks (`pp_dpm_sclk` / `pp_dpm_mclk`), GPU load, temperature, board power, and VRAM utilization.
* **Drives (Storage):** NVMe and SATA/USB drive detection with PCIe link negotiation, firmware revision, drive temperature, serial number, and mounted partition space usage bars.
* **Sensors:** Grouped hardware temperature readings (`k10temp`, `zenpower`, `amdgpu`, `nvme`, Super I/O) with critical threshold indicators and RAPL/hwmon power draw.
* **Native Benchmark:** Built-in Single-Thread and Multi-Thread FPU/ALU benchmark calibrated against reference processors (AMD Ryzen, Intel Core, and ARM SoCs).
* **Validation Reports & Screenshots:** One-click export of complete hardware snapshots to `~/Downloads` in both `.TXT` and formatted `.HTML` validation report formats, plus instant `F2` PNG window capture.

---

## Edition 1: Native C11 + GTK4 (`lhwdi-gtk`)

The native C edition compiles into a single self-contained binary (`lhwdi-gtk`) with `style.css` embedded directly at compile time.

### Build Dependencies

* **C11 Compiler:** `gcc` or `clang`
* **GTK4 Development Libraries:** `gui-libs/gtk:4` (Gentoo) / `libgtk-4-dev` (Debian/Ubuntu) / `gtk4` (Arch/Fedora)
* **Build Tools:** `pkg-config`, `python3` (for generating the embedded CSS header)
* **Runtime CLI Utilities (optional):** `pciutils` (`lspci`), `util-linux` (`lsblk`), `dmidecode`, and `i2c-tools` (`decode-dimms` with `ee1004` / `i2c-piix4` kernel modules)

### Building from Source

1. **Clone the repository:**
   ```bash
   git clone https://github.com/daviddgm/lhwdi.git
   cd lhwdi
   ```

2. **Generate the embedded CSS header (`style_css.h`):**
   ```bash
   python3 -c 'data=open("style.css","rb").read()+b"\x00"; print("static const unsigned char style_css[] = {\n  " + ", ".join(f"0x{b:02x}" for b in data) + "\n};")' > style_css.h
   ```

3. **Compile the native binary:**
   ```bash
   gcc -O3 -march=native main.c hw_detect.c bench_export.c -o lhwdi-gtk \
       $(pkg-config --cflags --libs gtk4) -lpthread -lm
   ```

4. *(Optional)* **Install system-wide:**
   ```bash
   sudo install -Dm755 lhwdi-gtk /usr/local/bin/lhwdi-gtk
   ```

### Command-Line Options & Shortcuts

```bash
./lhwdi-gtk [OPTIONS]
```

| Flag | Short | Description |
| :--- | :---: | :--- |
| `--floating` | `-w` | Compact `520×620` floating window (default) |
| `--tiled` | `-t` | Resizable window suited for tiling WMs (Hyprland, Sway, i3) |
| `--fullscreen` | `-f` | Start in fullscreen mode |
| `--help` | `-h` | Display CLI usage information |

* **Privileged SPD/DMI access:** Run with `sudo ./lhwdi-gtk` (or click **Read SPD Modules** in the **SPD** tab to authenticate via PolicyKit).
* **Keyboard Shortcuts:**
  * `F2` — Save a PNG screenshot of the active tab to `~/Downloads`.
  * `F11` — Toggle fullscreen mode.

---

## Edition 2: Hybrid Python + Webview (`lhwdi.py`)

### Dependencies

* **Python 3.10+**
* `flask` — Local backend server and REST API (`/api/static`, `/api/dynamic`, `/api/bench`, `/api/export`)
* `pywebview` *(optional, recommended)* — Renders the UI in a standalone native desktop window; falls back automatically to the default web browser if unavailable.
* `gcc` — Compiles the native C11 benchmark engine (`/tmp/cpuid_native_bench.so`) on first run.

### Installation & Usage

1. **Install Python dependencies:**
   ```bash
   pip install flask pywebview
   ```
   *(On Gentoo Linux, you can install `dev-python/flask` via Portage and `pywebview` in a virtual environment or user site-packages.)*

2. **Run the application:**
   ```bash
   python3 lhwdi.py
   ```
   The app starts a local server on `http://127.0.0.1:5055` and opens the desktop window automatically.

---

## Customizing CPU & GPU Logos

Hardware logos are stored in `static/logos/` and mapped via `static/logos/logos_index.json`:

```json
{
  "cpu": [
    { "file": "amd_ryzen_9.png", "keywords": ["ryzen", "9"] },
    { "file": "intel_core_i7.png", "keywords": ["i7"] }
  ],
  "gpu": [
    { "file": "gpu_radeon_rx.png", "keywords": ["radeon"] },
    { "file": "gpu_nvidia_rtx.png", "keywords": ["rtx"] }
  ]
}
```

When hardware data is loaded, the application tokenizes the detected CPU or GPU name and selects the entry with the highest keyword match score.

## Screenshots

| CPU | Graphics | Bench |
| :---: | :---: | :---: |
| ![CPU](screenshots/lhwdi-cpu-ryzen-20261123-220304.png) | ![Graphics](screenshots/lhwdi-graphics-ryzen-20261123-220315.png) | ![Bench](screenshots/lhwdi-bench-ryzen-20261123-220323.png) |

## License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.

```text
MIT License

Copyright (c) 2026 David Martinz

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Credits & Acknowledgments

* **Author & Engineering:** David Martinz ([gandhimartinz.eng.br](https://gandhimartinz.eng.br))
* **UI Inspiration:** Inspired by the iconic layout and ergonomics of **CPUID CPU-Z**.
* **Trademark Notice:** *AMD, Ryzen, Radeon, Intel, Core, NVIDIA, GeForce,* and *CPU-Z* are trademarks of their respective owners and are used solely for hardware identification purposes.