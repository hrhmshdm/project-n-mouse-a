# Project N-Mouse(a) (ZMK Firmware)

[🇺🇸 English README is available here (README.md)](README.md)

**ZMK Firmware (v0.4)** と Zephyr RTOS (4.1) を採用した、自作超小型ワイヤレスマウスのファームウェアリポジトリです。  
**Project N-Mouse(a)** は [Project N-Mouse](https://github.com/hrhmshdm/project-n-mouse)（V1）の進化版（V2）として、非対称1枚カスタムPCB、低消費電力センサー **PixArt PMW3610**、人差し指用 **EXボタン**、および **BTプロファイル別 Windows/Mac OS記憶機能** を搭載しています。

---

## ✨ 設計の特徴（V1からの進化点）

<img width="2755" height="2066" alt="IMG_5955" src="https://github.com/user-attachments/assets/01d458a0-a6f7-4b15-bf36-d3631db9d92a" />

- **55 × 55 mm 超小型スクエア筐体**: Nothing Earケースに着想を得た透明スクエア形状を継承（実測外寸 55 × 55 mm）。
- **非対称1枚・2層カスタムPCB（51 × 51 mm）**: MCU・センサー・スイッチ・エンコーダ・電源回路を1枚の基板（JLCPCB製造）に集約。
- **左側面USB-Cポート**: Seeed Studio XIAO nRF52840 を90°回転配置し、左側面からUSB-Cポートを出すことでL字ケーブルによる充電・有線利用に対応。
- **センターセンサー＆重心バランス**: PixArt PMW3610 ＋ `LM18-LSI` レンズを中央 `(0, 0)` に配置し、ホイールは右側オフセット、後部に 061230 Li-Poバッテリーを配置。
- **人差し指用 EXボタン (`BTN_EX`)**: 底面の物理Bluetoothボタンを廃止（底面は電源スイッチのみ）し、左クリック横にEXボタンを追加。つまみ持ち（Fingertip grip）での操作性を強化。
- **プロファイル別 OSモード記憶**: BTプロファイルごとに Windows / Mac の設定を内蔵フラッシュ（Zephyr Settings API）へ保存。電源OFFやディープスリープ復帰後でも自動で該当OSのキーマップが有効になります。

---

## 🛠️ ハードウェア仕様（BOM）

- **MCU**: Seeed Studio XIAO nRF52840 (BLE)
- **光学センサー**: PixArt PMW3610 ＋ `LM18-LSI` レンズ（3線SPI）
- **電源回路**: `TLV74318PDBVR`（1.8V LDO）、061230 Li-Poバッテリー、スライド電源スイッチ
- **スイッチ**: Kailh静音マイクロスイッチ（左・右・中・サイド・EXの5ボタン、中クリックは `6×6×4.3 mm` Yellow dot）
- **エンコーダ**: TTC Gold ロータリーエンコーダ（12パルス / 24ノッチ）＋ 外部100kΩプルアップ抵抗
- **筐体（プロトタイプ）**: JLC3DP 8001レジン（`Clear Dyeing (Black)` ＋ `Oil Spraying`）シェル ＋ `MJF PA12-HP` ナイロン製ベアリングブロック

回路図・PCB・3D参考資料は [`hardware/README.md`](hardware/README.md) を参照してください。

---

## 📌 ピンアサイン（XIAO nRF52840）

| ピン | 信号名 | 説明 |
| :--- | :--- | :--- |
| `D0` | `BTN_SIDE` | SW4：サイドボタン |
| `D1` / `D2` | `ENC_A` / `ENC_B` | ロータリーエンコーダ（外部100kΩプルアップ） |
| `D3` | `MOTION` | PMW3610 モーション割り込み |
| `D4` / `D5` / `D6` | `nCS` / `SCLK` / `SDIO` | PMW3610 3線SPI（`spi2` 使用、`i2c0`・`uart0` 無効化） |
| `D7` | `BTN_MIDDLE` | SW3：中クリック |
| `D8` | `BTN_RIGHT` | SW2：右クリック |
| `D9` | `BTN_LEFT` | SW1：左クリック |
| `D10` | `BTN_EX` | SW5：EXボタン |

---

## ⚙️ ファームウェア構成（ZMK v0.4）

- **ビルドターゲット**: `xiao_ble//zmk`（`snippet: studio-rpc-usb-uart`）
- **外部モジュール（`config/west.yml`）**:
  - [`badjeff/zmk-pmw3610-driver`](https://github.com/badjeff/zmk-pmw3610-driver) — PMW3610センサー（CPI `1000`、12msレポート間隔、`invert-x` / `invert-y`、`force-awake`）
  - [`hrhmshdm/zmk-detent-encoder`](https://github.com/hrhmshdm/zmk-detent-encoder) — デテント同期クアドラチャ・エンコーダドライバ（`zmk,detent-encoder`、half-step 24デテント、待機時IRQ＋回転中2 kHzサンプリング）
  - [`kot149/zmk-scroll-snap`](https://github.com/kot149/zmk-scroll-snap) — ドラッグスクロールのX/Y軸ロック（`&zip_scroll_snap`）
  - [`caksoylar/zmk-rgbled-widget`](https://github.com/caksoylar/zmk-rgbled-widget) — バッテリー・BLE状態LED表示
- **省電力＆クロスOS安定化**:
  - 内蔵DC/DCコンバータ有効化（`xiao_ble.overlay` の `&reg1` で設定）
  - BLE送信出力 `-4 dBm`、ペリフェラルレイテンシ `30`、PHY 2M、アイドル `10秒`、ディープスリープ `10分`
  - 非対称デバウンス（押下 `1 ms` / 離上 `5 ms`）によるクリック応答短縮
  - スムーススクロール無効化（`CONFIG_ZMK_POINTING_SMOOTH_SCROLLING` オフ）により、Windows・Mac双方で1ノッチ単位の安定したスクロールを実現（Macレイヤーではホイール・ドラッグスクロールともWindowsに対して上下左右反転）
- **カスタムモジュール（`config/src/`）**:
  - **`behavior_nmouse_scroll.c` (`zmk,behavior-nmouse-scroll`)**: ダイレクト1ノッチ整数スクロール＋全レイヤー単発逆飛び抑制＋Windows（`L1`）限定ホイール拡張モード（**オート・フリースピン** 3段階巡航＆順/逆ノッチ・クリック・Ctrl 即停止＆弾き直しギアアップ、または 2 段階速度加速の排他切替）
  - **`behavior_os_mode.c` (`zmk,behavior-os-mode`)**: BTプロファイルごとの Windows / Mac 設定を内蔵フラッシュ（`nmouse/os_modes`）へ保存（初期値: Profile 0 = Windows / Profile 1 = Mac）し、起動・復帰・切替時に自動復元
  - **`input_processor_nmouse_tuning.c` & `nmouse_web_serial.c`**: センサー角度補正（`-30°〜+30°`）・カーソル感度（`50%〜200%`）・Windows L1 ホイール拡張モード（オート・フリースピン／速度加速／OFF）・逆飛び抑制・ドラッグスクロール速度（`1/1〜1/8`）を USB Web Serial 経由でリアルタイム変更＆フラッシュ保存（`nmouse_tune/cfg`）

---

## 🌐 ブラウザ設定（Web Configurator & ZMK Studio）

- **N-Mouse Web Configurator（`docs/index.html`）**: Chrome / Edge で **[https://hrhmshdm.github.io/project-n-mouse-a/](https://hrhmshdm.github.io/project-n-mouse-a/)** を開き USB-C 接続するだけで、センサー角度補正（水平チェックパッド付き）・カーソル感度・Windows L1 ホイール拡張モード（オート・フリースピン／速度加速／OFF）・逆飛び抑制・ドラッグスクロール速度をリアルタイム調整＆自動フラッシュ保存・一発リセットできます。
- **ZMK Studio**: 有効化済み（`CONFIG_ZMK_STUDIO=y` / `CONFIG_ZMK_STUDIO_LOCKING=n`）。**[https://zmk.studio/](https://zmk.studio/)** から 5 ボタンの割り当てをリアルタイム変更できます。

---

## 🗺️ キーマップ＆コンボ一覧（Windows / Mac JIS両対応）

### 同時押しコンボ（50ms以内）

| 状態 | 操作 | 動作 |
| :--- | :--- | :--- |
| **通常時（Windows）** | 左クリック ＋ 右クリック | コピー（`Ctrl + C`） |
| **通常時（Mac）** | 左クリック ＋ 右クリック | コピー（`Cmd + C`） |
| **サイド長押し中（Windows）** | 左クリック ＋ 右クリック | スニッピングツール（`Win + Shift + S`） |
| **サイド長押し中（Mac）** | 左クリック ＋ 右クリック | 範囲スクリーンショット（`Cmd + Shift + 4`） |

### 各レイヤー割り当て

| 入力 | Windows通常 (L1) | Mac通常・JIS (L2) | Windowsサブ (L3：サイド長押し) | Macサブ・JIS (L4：サイド長押し) | システム＆ドラッグスクロール (L5 Win / L6 Mac：サイド＋右長押し) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **左 (`SW1`)** | 左クリック | 左クリック | 進む（`MB5`） | 進む（`Cmd + ]`） | 短押し：`BT_SEL 0`（初期：Win） / 3秒長押し：P0解除 |
| **右 (`SW2`)** | 右クリック | 右クリック | 短押し：ペースト (`Ctrl+V`) / 長押し：L5 | 短押し：ペースト (`Cmd+V`) / 長押し：L6 | *（ホールド中）* |
| **中 (`SW3`)** | 中クリック | 中クリック | タスクビュー（`Win + Tab`） | Mission Control（`Ctrl + ↑`） | 短押し：`BT_SEL 1`（初期：Mac） / 3秒長押し：P1解除 |
| **サイド (`SW4`)** | 短押し：戻る (`MB4`) / 長押し：L3 | 短押し：戻る (`Cmd + [`) / 長押し：L4 | *（ホールド中）* | *（ホールド中）* | *（ホールド中）* |
| **EX (`SW5`)** | 短押し：`BS` / 長押し：`Ctrl` | 短押し：`BS` / 長押し：`Cmd` | `Delete` | `Delete`（前方削除） | 短押し：**Win/Mac切替（記憶）** / 2秒長押し：**ブートローダー** |
| **ホイール** | 縦スクロール（フリースピン／加速＋逆飛び抑制） | 縦スクロール（反転＋逆飛び抑制） | 横スクロール | 横スクロール（反転） | 縦スクロール（L6は反転） |
| **センサー移動** | カーソル（角度＋感度補正） | カーソル（角度＋感度補正） | カーソル（角度＋感度補正） | カーソル（角度＋感度補正） | ドラッグスクロール（角度・X/Y軸ロック・`1/1〜1/8`・L6反転） |

> **補足（macOS 戻る・進む）**: macOSが外付けHIDデバイスを標準（ANSI）配列として認識する前提で `LG(LBKT)`（`Cmd + [`）と `LG(RBKT)`（`Cmd + ]`）を割り当てており、SafariやFinderでもそのまま動作します。

---

## 🙏 謝辞・参照元

- **[badjeff/zmk-pmw3610-driver](https://github.com/badjeff/zmk-pmw3610-driver)**: ZMK 向け PMW3610 光学センサードライバ
- **[elekit-official/zmk_encoder](https://github.com/elekit-official/zmk_encoder)（`elek1t`）**: ダイレクト 1 ショット整数ホイールスクロールの実装リファレンス（`behavior_nmouse_scroll.c` のベース着想元）
- **[kot149/zmk-scroll-snap](https://github.com/kot149/zmk-scroll-snap)**: ドラッグスクロールの X/Y 軸ロック用 Input Processor モジュール
- **[caksoylar/zmk-rgbled-widget](https://github.com/caksoylar/zmk-rgbled-widget)**: 内蔵 RGB LED によるバッテリー・BLE 状態表示ウィジェット
- **[ZMK Firmware](https://github.com/zmkfirmware/zmk)**: ベースとなっているオープンソースファームウェア

---

## 📄 ライセンス

本プロジェクトは、ファームウェアのオープン性を維持しつつ基板・3次元形状等のハードウェア設計を保護するため、デュアルライセンスを採用しています。

- **ファームウェアソースコード・設定ファイル**: **[MIT License](LICENSE)** に基づき配布されます。
- **ハードウェア資料・回路図・PCB・3次元筐体形状 (`hardware/`)**: **[クリエイティブ・コモンズ 表示 - 非営利 - 改変禁止 4.0 国際 (CC BY-NC-ND 4.0)](hardware/LICENSE)** に基づき配布されます。

### 🚫 制限事項・事前連絡のお願い
- **許可される事項**: 個人の学習・参考目的での閲覧。
- **事前の許可なく禁止される事項**: 商用利用（販売・有償キット化・量産等）、および基板設計や3次元形状を流用・改変した派生物の無断再配布。
- **連絡先**: 基板や3次元形状の流用・改変、または商用利用を希望される場合は、必ず事前に **[GitHub Issues](https://github.com/hrhmshdm/project-n-mouse-a/issues)** または **gamiiiiii68@gmail.com** までご連絡ください。
