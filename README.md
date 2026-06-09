# Daikin IR ESP-IDF Web Controller

ESP-IDF project untuk mengontrol AC Daikin dari ESP32 dengan IR transmitter.
Implementasi ini mem-port format frame dari `blafois/Daikin-IR-Reverse` ke driver RMT ESP-IDF 5.x.
Kontrol utama tersedia lewat web UI yang disajikan langsung dari ESP32 dalam mode WiFi SoftAP.

## Hardware

- ESP32 / ESP32-Sx / ESP32-Cx yang didukung ESP-IDF 5.x
- IR LED 940 nm
- Driver transistor/MOSFET untuk IR LED
- Resistor pembatas arus LED

Jangan drive IR LED langsung dari GPIO jika ingin jangkauan yang baik. Pakai transistor/MOSFET, terutama jika memakai arus pulse lebih besar.

Default Kconfig GPIO transmitter adalah `GPIO_NUM_4`, tetapi nilai di `sdkconfig` bisa override. Ubah lewat:

```bash
idf.py menuconfig
```

Lalu buka `Daikin IR Example -> IR transmitter GPIO`.
Jika rangkaian driver IR aktif-low, aktifkan juga `Invert IR transmitter output`.

## Build dan flash

Untuk ESP32-C3:

```bash
. $IDF_PATH/export.sh
idf.py set-target esp32c3
idf.py build
idf.py flash monitor
```

Untuk target ESP32 biasa, pakai `idf.py set-target esp32`.

## Web UI

Setelah flash, ESP32 membuat WiFi access point:

```text
SSID: Daikin-IR
Password: 12345678
URL: http://192.168.4.1
```

Hubungkan HP/laptop ke WiFi `Daikin-IR`, lalu buka `http://192.168.4.1`.

Fungsi yang tersedia di web:

- Power on/off dan resend state terakhir
- Mode: auto, cool, heat, dry, fan
- Temperature 10..30 C
- Fan: auto, silent, 1..5
- Vertical swing dan horizontal swing
- Econo, powerful, comfort
- Outdoor silent dan eco sensing
- Jam remote, timer on, dan timer off

Pengaturan WiFi AP bisa diubah lewat:

```bash
idf.py menuconfig
```

Lalu buka `Daikin IR Example -> Web UI SoftAP ...`.

## HTTP API

Web UI memakai API lokal berikut:

```text
GET  /api/state
POST /api/state
POST /api/send
```

Contoh update state dan langsung kirim IR:

```bash
curl -X POST http://192.168.4.1/api/state \
  -H 'Content-Type: application/json' \
  -d '{"power":true,"mode":"cool","temperature":24,"fan":"auto","swingVertical":false,"swingHorizontal":false}'
```

Tambahkan `"send":false` kalau hanya mau menyimpan state tanpa mengirim IR.

## Command serial debug

Saat monitor terbuka, ketik command berikut:

```text
on
off
mode cool
mode heat
mode dry
mode fan
mode auto
temp 24
fan auto
fan silent
fan 3
swing on
hswing off
econo on
powerful off
comfort on
send
state
help
```

Setiap command yang mengubah state akan langsung mengirim frame IR. `send` mengirim ulang state terakhir.

Command sekaligus:

```text
set cool 24 auto
```

## Struktur clean architecture

Kode dipisah berdasarkan tanggung jawab:

- `components/daikin_ir`: driver/protocol IR Daikin memakai RMT.
- `components/ac_control`: domain state AC dan use case controller.
- `main/web_server.c`: adapter HTTP/JSON untuk web UI.
- `main/wifi_manager.c`: adapter WiFi SoftAP.
- `main/console_adapter.c`: adapter serial CLI.
- `main/main.c`: composition root yang wiring semua dependency.

## Catatan protokol

Port ini mengikuti varian frame Daikin 3 bagian:

- Frame 1: header + code `0xC5` + comfort flag
- Frame 2: header + code `0x42` + waktu remote
- Frame 3: header + code `0x00` + setting AC

Timing carrier default:

- Carrier: 38 kHz, duty 33%
- Mark bit: 450 us
- Space bit `0`: 420 us
- Space bit `1`: 1286 us
- Leader frame: 3500 us mark + 1700 us space
- Jeda antar frame: 35 ms

Sebagian remote Daikin memakai varian protokol berbeda. Jika AC tidak merespons, rekam frame remote asli dengan IR receiver dan bandingkan byte frame 3, terutama byte flag model di offset payload akhir.
