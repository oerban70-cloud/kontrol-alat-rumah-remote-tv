# Kontrol Alat Rumah Pakai Remote TV Bekas — ESP32 + TSOP1838 + Relay

Remote TV bekas yang sudah tidak dipakai ternyata masih berguna: tiap tombolnya
mengirim kode unik lewat cahaya inframerah (protokol NEC). Sensor TSOP1838
menangkap sinyal itu, ESP32 menerjemahkan kodenya, lalu menyalakan atau
mematikan relay sesuai tombol yang ditekan. Dari sofa, lampu dan kipas bisa
dikendalikan tanpa beli remote baru.

Video: https://youtube.com/shorts/pXhsMTj_tco

## Yang dibutuhkan

| Komponen | Keterangan |
| --- | --- |
| ESP32 DevKit | WiFi + Bluetooth, dicatu USB 5V |
| Sensor IR TSOP1838 | Penerima inframerah 38 kHz |
| Modul relay 2 channel | Aktif LOW, 10A 250V, optocoupler |
| Remote TV bekas apa saja | Yang memakai protokol NEC |
| Lampu 220V | Beban channel 1 |
| Kipas 220V | Beban channel 2 |
| Adaptor 5V 2A | Catu daya USB untuk ESP32 |

## Wiring

| TSOP1838 | ESP32 |
| --- | --- |
| OUT | GPIO15 |
| VCC | 3V3 |
| GND | GND |

| Modul relay | ESP32 |
| --- | --- |
| IN1 (lampu) | GPIO26 |
| IN2 (kipas) | GPIO27 |
| VCC | 5V (pin VIN) |
| GND | GND |

| Beban 220V | Relay |
| --- | --- |
| Lampu | Terminal NO1 |
| Kipas | Terminal NO2 |
| Fasa PLN | Terminal COM1 dan COM2 (digabung) |
| Netral PLN | Langsung ke lampu dan kipas |

Lihat `schematic.png` untuk skema lengkapnya.

> PERHATIAN: bagian 220V hanya lewat terminal NO/COM relay. Jangan sentuh
> terminal relay atau kabel PLN saat alat menyala. Pastikan modul relay yang
> dipakai ber-optocoupler dan sisi tegangan rendah terpisah dari sisi 220V.

## Cara kerja

Remote TV mengirim tiap tekanan tombol sebagai satu frame NEC: leader 9 ms LOW
+ 4,5 ms HIGH, diikuti 32 bit (tiap bit diawali LOW 560 us, lalu HIGH 560 us
untuk 0 atau 1690 us untuk 1). TSOP1838 mengubah sinyal inframerah itu menjadi
pulsa digital yang dibaca ESP32 dengan `pulseIn`. Sketch ini menerjemahkan
protokol NEC secara manual — tanpa library eksternal — jadi tidak ada yang
perlu diinstal selain board ESP32.

Menahan tombol mengirim frame ulang (leader sama, HIGH 2,25 ms, tanpa 32 bit);
frame ulang itu diabaikan supaya satu tekanan tidak dihitung dua kali.

## Pemetaan tombol

| Tombol remote | Aksi |
| --- | --- |
| POWER | Matikan SEMUA alat sekaligus |
| 1 | Lampu ON / OFF (toggle) |
| 2 | Kipas ON / OFF (toggle) |
| CH+ | Lampu ON |
| CH- | Lampu OFF |
| VOL+ | Kipas ON |
| VOL- | Kipas OFF |

Kode di atas adalah kode NEC yang umum untuk tombol-tombol itu (remote kit
HX1838). Remote TV tiap merek bisa berbeda kodenya. Cara menyesuaikan:
tekan tombol sambil melihat Serial Monitor (115200 baud) — kode yang tampil
itulah yang harus dipakai mengganti konstanta `KODE_*` di sketch.

## Konfigurasi

Semua pengaturan ada di bagian atas sketch `KontrolAlatRumahRemoteTv.ino`:

- `PIN_IR = 15` — pin data TSOP1838
- `PIN_RELAY_LAMPU = 26`, `PIN_RELAY_KIPAS = 27` — pin kontrol relay
- `RELAY_NYALA = LOW` — modul relay aktif LOW
- `KODE_POWER`, `KODE_ANGKA_1`, `KODE_ANGKA_2`, `KODE_CH_PLUS`,
  `KODE_CH_MINUS`, `KODE_VOL_PLUS`, `KODE_VOL_MINUS` — kode NEC tiap tombol
- Konstanta timing NEC (`NEC_LEADER_LOW_US`, `NEC_BIT_ONE_HIGH_US`, dan
  lain-lain) — jangan diubah kecuali remote-mu memakai protokol non-NEC

Tidak ada Telegram di proyek ini: kontrolnya murni dari remote IR, jadi tidak
butuh WiFi, token bot, atau koneksi internet sama sekali.

## Hasil compile (terverifikasi)

```
Sketch uses 292609 bytes (22%) of program storage space. Maximum is 1310720 bytes.
Global variables use 23208 bytes (7%) of dynamic memory, leaving 304472 bytes for local variables. Maximum is 327680 bytes.
```

Diverifikasi compile dengan arduino-cli 1.6.0, ESP32 core 4.0.0, board
`esp32:esp32:esp32`. Tidak ada library eksternal — folder `libraries/` kosong
karena decode NEC ditulis manual di sketch.

## Lisensi

MIT — lihat `LICENSE`.
