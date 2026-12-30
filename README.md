# Project N-Mouse(a) (ZMK Firmware)

[🇯🇵 日本語版 README はこちら (README_ja.md)](README_ja.md)

Ultra-compact square DIY wireless mouse firmware powered by **ZMK Firmware (v0.4)** and Zephyr RTOS (4.1).  
**Project N-Mouse(a)** is the V2 successor to [Project N-Mouse](https://github.com/hrhmshdm/project-n-mouse), redesigned around a single asymmetric 2-layer PCB, a **PixArt PMW3610** low-power optical sensor, an index-finger **EX** button, and per-profile persistent Windows/Mac OS keymap switching.

---

## ✨ Design Highlights (V2 Evolution)

<img width="2755" height="2066" alt="IMG_5955" src="https://github.com/user-attachments/assets/01d458a0-a6f7-4b15-bf36-d3631db9d92a" />

- **Compact 55 × 55 mm Square Form Factor**: Keeps the transparent Nothing Ear-inspired square silhouette (55 × 55 mm measured outer dimensions).
- **Single Asymmetric 2-Layer PCB (51 × 51 mm)**: Consolidates MCU, sensor, switches, encoder, and power circuitry onto one custom PCB (JLCPCB).
- **Left-Side USB-C Port**: Seeed Studio XIAO nRF52840 rotated 90° so USB-C exits the left side—supporting charging and wired operation with a right-angle L-shaped cable.
- **Centered Sensor & Balanced Weight**: PixArt PMW3610 + `LM18-LSI` lens positioned at `(0, 0)`, scroll wheel offset to the right, and a 061230 Li-Po battery placed at the rear.
- **Index-Finger EX Button**: Removed the bottom physical Bluetooth switch (bottom now has only the power switch) and added a top `BTN_EX` next to left click for fingertip-grip productivity.
- **Per-Profile Persistent OS Mode**: Remembers Windows or Mac mode per Bluetooth profile in internal flash (Zephyr Settings API), surviving power cycles and deep sleep.

---

## 🛠️ Hardware Specifications (BOM)

- **MCU**: Seeed Studio XIAO nRF52840 (BLE)
- **Optical Sensor**: PixArt PMW3610 + `LM18-LSI` lens (3-wire SPI)
- **Power Regulation**: `TLV74318PDBVR` 1.8V LDO + 061230 Li-Po battery + slide power switch
- **Switches**: Kailh Silent Micro Switches (5 buttons: Left, Right, Middle, Side, EX; `6×6×4.3 mm` Yellow dot on Middle)
- **Encoder**: TTC Gold mechanical rotary encoder (12 pulses / 24 detents) with external 100kΩ pull-up resistors
- **Enclosure (Prototype)**: JLC3DP 8001 Resin shell (`Clear Dyeing (Black)` + `Oil Spraying`) + `MJF PA12-HP` Nylon bearing block

See [`hardware/`](hardware/) for schematics, PCB, and 3D reference files.

---

## 📌 Pin Assignment (XIAO nRF52840)

| Pin | Signal | Description |
| :--- | :--- | :--- |
| `D0` | `BTN_SIDE` | SW4: Side button |
| `D1` / `D2` | `ENC_A` / `ENC_B` | Rotary encoder (external 100kΩ pull-up) |
| `D3` | `MOTION` | PMW3610 motion interrupt |
| `D4` / `D5` / `D6` | `nCS` / `SCLK` / `SDIO` | PMW3610 3-wire SPI (`spi2`; `i2c0` & `uart0` disabled) |
| `D7` | `BTN_MIDDLE` | SW3: Middle click |
| `D8` | `BTN_RIGHT` | SW2: Right click |
| `D9` | `BTN_LEFT` | SW1: Left click |
| `D10` | `BTN_EX` | SW5: EX button |

---

## ⚙️ Firmware Architecture (ZMK v0.4)

- **Build Target**: `xiao_ble//zmk` (`snippet: studio-rpc-usb-uart`)
- **External Modules (`config/west.yml`)**:
  - [`badjeff/zmk-pmw3610-driver`](https://github.com/badjeff/zmk-pmw3610-driver) — PMW3610 sensor driver (CPI `1000`, 12ms report interval, `invert-x` / `invert-y`, `force-awake`)
  - [`hrhmshdm/zmk-detent-encoder`](https://github.com/hrhmshdm/zmk-detent-encoder) — Detent-locked quadrature rotary encoder driver (`zmk,detent-encoder`, half-step 24 detents, IRQ wake + 2 kHz active sampling)
  - [`kot149/zmk-scroll-snap`](https://github.com/kot149/zmk-scroll-snap) — X/Y axis snapping for drag scroll (`&zip_scroll_snap`)
  - [`caksoylar/zmk-rgbled-widget`](https://github.com/caksoylar/zmk-rgbled-widget) — Battery and BLE status LED indicator
- **Power & Cross-OS Stability**:
  - Internal DC/DC converter enabled via Devicetree (`&reg1` in `xiao_ble.overlay`)
  - BLE TX power `-4 dBm`, peripheral latency `30`, PHY 2M, idle timeout `10 s`, deep sleep `10 min`
  - Asymmetric button debounce (`1 ms` press / `5 ms` release) for lower click latency
  - Smooth scrolling disabled (`CONFIG_ZMK_POINTING_SMOOTH_SCROLLING` off) for consistent 1-notch stepping across Windows and macOS; Mac layers invert both wheel and drag scroll directions relative to Windows
- **Custom Modules (`config/src/`)**:
  - **`behavior_nmouse_scroll.c` (`zmk,behavior-nmouse-scroll`)**: Direct 1-detent integer wheel scroll with single-tick reverse-glitch suppression (all layers) and Windows `L1` exclusive scroll enhancement modes (**Auto Free-Spin** 3-level cruise with instant forward/reverse/button/Ctrl brake & re-flick gear-up, or classic 2-stage velocity acceleration)
  - **`behavior_os_mode.c` (`zmk,behavior-os-mode`)**: Persists Windows/Mac preference per BLE profile in internal flash (`nmouse/os_modes`; defaults: Profile 0 = Windows, Profile 1 = Mac) and auto-restores on boot, wake, and `BT_SEL`
  - **`input_processor_nmouse_tuning.c` & `nmouse_web_serial.c`**: Runtime-adjustable sensor rotation (`-30°..+30°`), pointer speed (`50%..200%`), Windows L1 wheel mode (Auto Free-Spin / Velocity Accel / OFF), reverse filter, and drag scroll divisor (`1/1..1/8`) persisted in flash (`nmouse_tune/cfg`) and controlled over USB Web Serial

---

## 🌐 Browser Configuration (Web Configurator & ZMK Studio)

- **N-Mouse Web Configurator (`docs/index.html`)**: Open **[https://hrhmshdm.github.io/project-n-mouse-a/](https://hrhmshdm.github.io/project-n-mouse-a/)** in Chrome/Edge over USB-C to tune sensor rotation (with horizontal trajectory pad), pointer speed, Windows L1 wheel mode (Auto Free-Spin / Velocity Acceleration / OFF), reverse-glitch filter, and drag scroll speed in real time with automatic flash persistence and one-click reset.
- **ZMK Studio**: Enabled (`CONFIG_ZMK_STUDIO=y`, `CONFIG_ZMK_STUDIO_LOCKING=n`) for live button remapping at **[https://zmk.studio/](https://zmk.studio/)** via the secondary USB CDC-ACM port.

---

## 🗺️ Keymap & Combos (Windows / Mac JIS)

### Combos (50 ms window)

| Mode | Action | Function |
| :--- | :--- | :--- |
| **Base (Windows)** | Left + Right | Copy (`Ctrl + C`) |
| **Base (Mac)** | Left + Right | Copy (`Cmd + C`) |
| **Nav (Side Hold, Windows)** | Left + Right | Snipping Tool (`Win + Shift + S`) |
| **Nav (Side Hold, Mac)** | Left + Right | Screenshot Selection (`Cmd + Shift + 4`) |

### Layers

| Input | Windows Base (L1) | Mac Base / JIS (L2) | Windows Nav (L3: Side Hold) | Mac Nav / JIS (L4: Side Hold) | System & Drag Scroll (L5 Win / L6 Mac: Side + Right Hold) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Left (`SW1`)** | Left Click | Left Click | Forward (`MB5`) | Forward (`Cmd + ]`) | Tap: `BT_SEL 0` (Win) / Hold 3s: Clear P0 |
| **Right (`SW2`)** | Right Click | Right Click | Tap: Paste (`Ctrl+V`) / Hold: L5 | Tap: Paste (`Cmd+V`) / Hold: L6 | *(Held)* |
| **Middle (`SW3`)** | Middle Click | Middle Click | Task View (`Win + Tab`) | Mission Control (`Ctrl + ↑`) | Tap: `BT_SEL 1` (Mac) / Hold 3s: Clear P1 |
| **Side (`SW4`)** | Tap: Back (`MB4`) / Hold: L3 | Tap: Back (`Cmd + [`) / Hold: L4 | *(Held)* | *(Held)* | *(Held)* |
| **EX (`SW5`)** | Tap: `BS` / Hold: `Ctrl` | Tap: `BS` / Hold: `Cmd` | `Delete` | `Forward Delete` | Tap: **Toggle Win/Mac (Save)** / Hold 2s: **Bootloader** |
| **Wheel** | Vertical Scroll (Free-Spin / Accel + Filter) | Vertical Scroll (Inverted, Filter) | Horizontal Scroll | Horizontal Scroll (Inverted) | Vertical Scroll (L6 Inverted) |
| **Sensor** | Cursor (Rot + Speed) | Cursor (Rot + Speed) | Cursor (Rot + Speed) | Cursor (Rot + Speed) | Drag Scroll (Rot, X/Y Snap, `1/1..1/8`; L6 Inverted) |

> **Note (macOS Back/Forward)**: Uses `LG(LBKT)` (`Cmd + [`) and `LG(RBKT)` (`Cmd + ]`) so Safari and Finder navigation works natively when macOS recognizes the mouse as a standard ANSI HID device.

---

## 🙏 Acknowledgments & Credits

- **[badjeff/zmk-pmw3610-driver](https://github.com/badjeff/zmk-pmw3610-driver)**: PMW3610 optical sensor driver for ZMK.
- **[elekit-official/zmk_encoder](https://github.com/elekit-official/zmk_encoder) (`elek1t`)**: Reference implementation for direct one-shot integer encoder mouse scrolling (inspiration for `behavior_nmouse_scroll.c`).
- **[kot149/zmk-scroll-snap](https://github.com/kot149/zmk-scroll-snap)**: X/Y axis-snapping input processor for drag scrolling.
- **[caksoylar/zmk-rgbled-widget](https://github.com/caksoylar/zmk-rgbled-widget)**: On-board RGB LED battery and Bluetooth status indicator widget.
- **[ZMK Firmware](https://github.com/zmkfirmware/zmk)**: The underlying open-source keyboard and pointing device firmware project.

---

## 📄 License & Terms / ライセンス

This project utilizes a dual-licensing model to protect hardware designs while keeping firmware open:

- **Firmware Source Code & Configuration**: Licensed under the **[MIT License](LICENSE)**.
- **Hardware Reference, Schematics, PCB & 3D Enclosure Shapes (`hardware/`)**: Licensed under **[Creative Commons Attribution-NonCommercial-NoDerivatives 4.0 International (CC BY-NC-ND 4.0)](hardware/LICENSE)**.

### 🚫 Restrictions & Prior Contact / 制限事項・事前連絡のお願い
- **Allowed / 許可される事項**: Personal viewing, learning, and non-commercial reference.
- **Prohibited without Prior Permission / 禁止事項**: Commercial use, mass production, kit reselling, or redistributing modified/derivative PCB designs or 3D enclosure shapes without prior permission.
- **Contact / 連絡先**: If you wish to reuse, modify, or commercially use any hardware design, please contact the author in advance via **[GitHub Issues](https://github.com/hrhmshdm/project-n-mouse-a/issues)** or **gamiiiiii68@gmail.com**.
