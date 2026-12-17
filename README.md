# Sistem Deteksi & Pemantauan Gas Berbasis ESP32 (MQ-2)

Proyek sistem pemantauan kebocoran gas menggunakan mikrokontroler **ESP32** dan sensor gas **MQ-2**, dilengkapi tampilan **LCD 16x2 I2C**, indikator **LED 3 warna**, **buzzer PWM**, **aktuator relay (kipas exhaust)**, **tombol mute berbasis interrupt**, penyimpanan konfigurasi pada **NVS Flash**, serta **Watchdog Timer (WDT)**.

---

## Daftar Isi

- [Fitur Utama](#fitur-utama)
- [Struktur Repositori](#struktur-repositori)
- [Informasi Platform, Board, dan Dependensi](#informasi-platform-board-dan-dependensi)
- [Diagram Rangkaian & Pemetaan Pin](#diagram-rangkaian--pemetaan-pin)
- [Arsitektur & Alur Kerja Sistem](#arsitektur--alur-kerja-sistem)
- [Petunjuk Kompilasi, Konfigurasi, dan Menjalankan Sistem](#petunjuk-kompilasi-konfigurasi-dan-menjalankan-sistem)
- [Perintah Serial Monitor](#perintah-serial-monitor)
- [Dokumentasi Perangkat Keras](#dokumentasi-perangkat-keras)

---

## Fitur Utama

- **Pembacaan Sensor MQ-2 dengan Moving Average Filter**: Mengambil sampel ADC setiap `200 ms` dan merata-ratakan `10` sampel terakhir (`SAMPLE_COUNT = 10`) untuk meredam noise pembacaan.
- **Mesin Status (State Machine) dengan Histeresis**: Tiga level status (`AMAN`, `WASPADA`, `BAHAYA`) dengan nilai histeresis `100` agar status tidak berosilasi di sekitar ambang batas.
- **Indikator Audio-Visual & Aktuator**:
  - **AMAN**: LED hijau (`GPIO25`) menyala, aktuator (`GPIO19`) bernilai `HIGH`, buzzer mati.
  - **WASPADA**: LED kuning (`GPIO26`) menyala, aktuator `LOW`, buzzer berbunyi lambat (`1500 Hz`, interval `600 ms`).
  - **BAHAYA**: LED merah (`GPIO27`) berkedip cepat (`150 ms`), aktuator `LOW`, buzzer berbunyi cepat (`2800 Hz`, interval `150 ms`).
- **Tombol Mute Berbasis Interrupt (`GPIO4`)**: Mematikan suara buzzer sementara dengan debounce perangkat lunak `250 ms` (hanya aktif saat status bukan `BAHAYA`, dan otomatis reset saat memasuki `BAHAYA` atau kembali ke `AMAN`).
- **Penyimpanan Non-Volatile (NVS Flash)**: Menyimpan nilai ambang batas (`waspada`, `bahaya`) dan penghitung total kejadian bahaya (`insiden`) menggunakan library `Preferences` pada namespace `"gas"`.
- **Konfigurasi Dinamis via Serial Monitor**: Mengubah ambang batas `WASPADA` dan `BAHAYA` secara real-time tanpa perlu upload ulang firmware.
- **Task Watchdog Timer (WDT)**: Batas waktu `5 detik` (`WDT_TIMEOUT_SEC = 5`) untuk me-reset sistem secara otomatis apabila terjadi hang pada firmware.

---

## Struktur Repositori

```text
Gas-Monitoring-Using-ESP32/
├── Gas_Monitoring_ESP32/
│   └── Gas_Monitoring_ESP32.ino   # Source code utama mikrokontroler ESP32
├── docs/
│   └── images/
│       ├── skematik-rangkaian.jpg # Diagram rangkaian (Cirkit Designer)
│       ├── arsitektur-sistem.jpg  # Diagram blok arsitektur firmware
│       ├── alur-setup.jpg         # Diagram alur inisialisasi setup()
│       ├── flowchart-loop.jpg     # Flowchart eksekusi loop()
│       └── state-machine.jpg      # Diagram transisi status & histeresis
├── .gitignore                     # Aturan file yang diabaikan Git
└── README.md                      # Dokumentasi proyek
```

---

## Informasi Platform, Board, dan Dependensi

### 1. Platform & Konfigurasi Board

| Parameter            | Keterangan                                                                                                                                      |
| :------------------- | :---------------------------------------------------------------------------------------------------------------------------------------------- |
| **IDE / Toolchain**  | Arduino IDE (disarankan versi 2.x)                                                                                                              |
| **Platform Board**   | `esp32` by **Espressif Systems** **versi 3.x** _(wajib v3.x karena menggunakan API `ledcAttach`, `ledcWriteTone`, dan `esp_task_wdt_config_t`)_ |
| **Target Board**     | `ESP32 Dev Module`                                                                                                                              |
| **Upload Speed**     | `115200` (atau `921600` sesuai stabilitas port USB)                                                                                             |
| **Baud Rate Serial** | `115200 bps`                                                                                                                                    |

### 2. Daftar Library & Dependensi

| Library / Header      | Sumber                                | Fungsi                                                                         |
| :-------------------- | :------------------------------------ | :----------------------------------------------------------------------------- |
| `Arduino.h`           | Bawaan ESP32 Arduino Core             | Fungsi dasar Arduino (`pinMode`, `digitalWrite`, `analogRead`, `millis`, dll.) |
| `Wire.h`              | Bawaan ESP32 Arduino Core             | Komunikasi antarmuka I2C                                                       |
| `LiquidCrystal_I2C.h` | Library Eksternal _(Library Manager)_ | Mengendalikan modul LCD 16x2 I2C (alamat `0x27`)                               |
| `Preferences.h`       | Bawaan ESP32 Arduino Core             | Membaca & menyimpan data ambang batas serta total insiden ke NVS Flash         |
| `esp_task_wdt.h`      | Bawaan ESP32 Arduino Core / ESP-IDF   | Konfigurasi dan reset Task Watchdog Timer (`5 detik`)                          |

> **Catatan Konfigurasi Proyek:** Proyek ini menggunakan struktur standar sketch Arduino (`.ino`), sehingga nama folder sketch (`Gas_Monitoring_ESP32`) harus sama dengan nama file (`Gas_Monitoring_ESP32.ino`) tanpa memerlukan file konfigurasi build eksternal tambahan.

---

## Diagram Rangkaian & Pemetaan Pin

### Skematik Rangkaian

![Diagram Rangkaian Sistem Deteksi Gas ESP32](docs/images/skematik-rangkaian.jpeg)

### Tabel Pemetaan Pin (Pinout)

| Komponen                   | Pin Komponen                           | Pin ESP32           | Keterangan                                                                                   |
| :------------------------- | :------------------------------------- | :------------------ | :------------------------------------------------------------------------------------------- |
| **Sensor Gas MQ-2**        | `AO` _(via pembagi tegangan 2x 10 kΩ)_ | `GPIO34`            | Input analog ADC (pembagi tegangan menurunkan sinyal 5V MQ-2 ke batas aman ADC ESP32 ≤ 3.3V) |
| **LED Hijau (Aman)**       | Anoda _(via resistor 330 Ω)_           | `GPIO25`            | Output digital indikator status `AMAN`                                                       |
| **LED Kuning (Waspada)**   | Anoda _(via resistor 330 Ω)_           | `GPIO26`            | Output digital indikator status `WASPADA`                                                    |
| **LED Merah (Bahaya)**     | Anoda _(via resistor 330 Ω)_           | `GPIO27`            | Output digital indikator status `BAHAYA`                                                     |
| **Buzzer**                 | Positif (`+`)                          | `GPIO18`            | Output PWM (`ledcAttach` 2 kHz, 8-bit)                                                       |
| **Modul Relay / Aktuator** | `IN`                                   | `GPIO19`            | Output digital kontrol aktuator (kipas DC)                                                   |
| **Push Button Mute**       | Satu sisi ke pin, sisi lain ke `GND`   | `GPIO4`             | Input `INPUT_PULLUP` dengan interupsi eksternal (`FALLING`)                                  |
| **LCD 16x2 I2C (`0x27`)**  | `SDA` / `SCL`                          | `GPIO21` / `GPIO22` | Komunikasi I2C standar ESP32                                                                 |

---

## Arsitektur & Alur Kerja Sistem

### 1. Diagram Blok Arsitektur Sistem

![Arsitektur Sistem Firmware ESP32](docs/images/arsitektur-sistem.jpg)

### 2. Alur Inisialisasi (`setup()`)

![Alur Inisialisasi setup()](docs/images/alur-setup.jpg)

1. Inisialisasi komunikasi Serial (`115200 bps`, timeout `50 ms`), mode pin GPIO, dan interrupt tombol mute (`GPIO4`).
2. Konfigurasi PWM buzzer pada `GPIO18` (`2 kHz`, resolusi `8-bit`).
3. Membuka namespace `"gas"` pada NVS untuk memuat `threshWaspada` (default `1200`), `threshBahaya` (default `2200`), dan `totalInsiden` (default `0`).
4. Menampilkan pesan pembuka pada LCD 16x2 selama 2 detik (`Deteksi Gas MQ-2` / `Siap Beroperasi`), lalu mengaktifkan Task Watchdog Timer (`5 detik`).

### 3. Flowchart Program Utama (`loop()`)

![Flowchart loop()](docs/images/flowchart-loop.jpg)

### 4. Diagram Transisi Status (State Machine)

![State Machine Status Gas](docs/images/state-machine.jpg)

| Status      | Kondisi Masuk                          | Kondisi Keluar (Histeresis `100`)                        | Perilaku Output                                                                                           |
| :---------- | :------------------------------------- | :------------------------------------------------------- | :-------------------------------------------------------------------------------------------------------- |
| **AMAN**    | Nilai awal / `< 1100` dari status lain | `≥ 1200` → `WASPADA`<br>`≥ 2200` → `BAHAYA` _(langsung)_ | LED Hijau ON, Aktuator `HIGH`, Buzzer OFF                                                                 |
| **WASPADA** | `1200 ≤ nilai < 2200`                  | `< 1100` → `AMAN`<br>`≥ 2200` → `BAHAYA`                 | LED Kuning ON, Aktuator `LOW`, Buzzer beep lambat (`1500 Hz` / `600 ms`)                                  |
| **BAHAYA**  | `nilai ≥ 2200`                         | `< 2100` → `WASPADA`<br>`< 1100` → `AMAN` _(langsung)_   | LED Merah berkedip (`150 ms`), Aktuator `LOW`, Buzzer beep cepat (`2800 Hz` / `150 ms`), `totalInsiden++` |

---

## Petunjuk Kompilasi, Konfigurasi, dan Menjalankan Sistem

### 1. Persiapan Arduino IDE

1. Unduh dan pasang **Arduino IDE**.
2. Tambahkan URL Board Manager ESP32 pada **File → Preferences → Additional Boards Manager URLs**:
   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
3. Buka **Tools → Board → Boards Manager**, cari **`esp32`**, lalu instal **esp32 by Espressif Systems versi 3.x**.
4. Instal library **`LiquidCrystal I2C`** (mis. oleh Frank de Brabander / Marco Schwartz yang kompatibel dengan konstruktor `LiquidCrystal_I2C(0x27, 16, 2)` dan `lcd.init()`) melalui **Sketch → Include Library → Manage Libraries**.

### 2. Kompilasi & Upload Program

1. Clone repositori ini atau unduh sebagai ZIP:
   ```bash
   git clone https://github.com/kukuhsatrio-05/Gas-Monitoring-Using-ESP32.git
   ```
2. Buka file `Gas_Monitoring_ESP32/Gas_Monitoring_ESP32.ino` menggunakan Arduino IDE.
3. Pilih board melalui **Tools → Board → esp32 → ESP32 Dev Module**.
4. Pilih port COM yang terhubung ke ESP32 pada **Tools → Port**.
5. Klik tombol **Verify** untuk memastikan kompilasi berhasil tanpa error, lalu klik **Upload** untuk mengunggah program ke ESP32.

### 3. Menjalankan Sistem

1. Hubungkan seluruh komponen sesuai diagram rangkaian pada bagian [Diagram Rangkaian & Pemetaan Pin](#diagram-rangkaian--pemetaan-pin).
2. Nyalakan catu daya sistem; LCD akan menampilkan pesan inisialisasi selama 2 detik, kemudian menampilkan:
   - Baris 1: `Gas:<nilai_ADC> Ins:<total_insiden>`
   - Baris 2: `<AMAN/WASPADA/BAHAYA>` dan indikator `MUTE` jika tombol mute ditekan pada status `WASPADA`.
3. Buka **Serial Monitor** (`115200 bps`) untuk memantau log pembacaan secara berkala (`ADC:<nilai> Status:<0/1/2> Mute:<0/1>`).

---

## Perintah Serial Monitor

Anda dapat mengubah nilai ambang batas secara dinamis melalui Serial Monitor (`115200 bps`, akhiran baris Newline / `\n`):

| Perintah                | Format                | Batasan Validasi               | Keterangan                              |
| :---------------------- | :-------------------- | :----------------------------- | :-------------------------------------- |
| Ubah ambang **WASPADA** | `SET_WASPADA:<nilai>` | `0 < nilai < threshBahaya`     | Menyimpan nilai baru ke NVS (`waspada`) |
| Ubah ambang **BAHAYA**  | `SET_BAHAYA:<nilai>`  | `threshWaspada < nilai ≤ 4095` | Menyimpan nilai baru ke NVS (`bahaya`)  |

Contoh:

```text
SET_WASPADA:1300
SET_BAHAYA:2400
```

---

## Dokumentasi Perangkat Keras

![Rangkaian Fisik Sistem Monitoring](docs/images/status_aman.jpeg)
