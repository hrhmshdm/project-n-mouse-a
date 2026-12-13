# Hardware Reference — Project N-Mouse(a)

This directory stores the hardware design references for **Project N-Mouse(a)** (V2).

<img width="2755" height="2066" alt="IMG_5955" src="https://github.com/user-attachments/assets/01d458a0-a6f7-4b15-bf36-d3631db9d92a" />

> **License Notice**: All files in this `hardware/` directory are licensed under **[CC BY-NC-ND 4.0](LICENSE)**. Commercial use, redistribution of derivatives, or reuse/modification of PCB designs and 3D enclosure shapes requires prior contact via [GitHub Issues](https://github.com/hrhmshdm/project-n-mouse-a/issues) or `gamiiiiii68@gmail.com`.

## Directory Structure / フォルダ構成

- `schematics/` — Circuit schematics (KiCad PDF / images) / 回路図
- `pcb/` — 2-layer 51×51 mm PCB layout reference images / 基板レイアウト参考画像
- `3d/` — 3D enclosure reference renders and assembly views (55×55 mm footprint) / 3D筐体参考画像
- `photos/` — Prototype & completed build photos / 実機写真

## Key Hardware Specifications / 主なハードウェア仕様

- **Outer Dimensions**: 55 × 55 mm (square transparent shell)
- **PCB**: 51 × 51 mm 2-layer single asymmetric PCB (JLCPCB)
- **MCU**: Seeed Studio XIAO nRF52840 (BLE), rotated 90° for left-side USB-C access
- **Sensor**: PixArt PMW3610 + `LM18-LSI` lens, centered at `(0, 0)`
- **Power**: `TLV74318PDBVR` (1.8V LDO), 061230 Li-Po battery (rear-mounted), bottom power switch
- **Switches**: Kailh Silent Micro Switches (5 buttons: Left, Right, Middle, Side, EX)
- **Encoder**: TTC Gold 12-pulse / 24-notch rotary encoder with external 100kΩ pull-up resistors
