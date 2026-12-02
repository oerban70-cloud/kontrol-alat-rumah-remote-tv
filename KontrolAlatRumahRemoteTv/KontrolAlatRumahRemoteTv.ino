// KontrolAlatRumahRemoteTv — Kontrol semua alat rumah pakai remote TV bekas
// ESP32 + sensor IR TSOP1838 + modul relay 2 channel (aktif LOW)
// ---------------------------------------------------------------------------
// Remote TV bekas yang sudah tidak dipakai ternyata masih berguna: tiap
// tombolnya mengirim kode unik lewat cahaya inframerah (protokol NEC).
// Sensor TSOP1838 menangkap sinyal itu, ESP32 menerjemahkan kodenya,
// lalu menyalakan atau mematikan relay sesuai tombol yang ditekan.
//
// Pemetaan tombol (remote NEC umum, mis. remote kit HX1838):
//   POWER  -> matikan SEMUA alat sekaligus
//   1      -> lampu ON / OFF (toggle)
//   2      -> kipas ON / OFF (toggle)
//   CH+    -> lampu ON        CH- -> lampu OFF
//   VOL+   -> kipas ON        VOL- -> kipas OFF
// Kode di bawah ini adalah kode NEC yang umum untuk tombol-tombol itu.
// Remote TV tiap merek bisa berbeda kodenya: tekan tombol sambil melihat
// Serial Monitor (115200 baud) — kode yang tampil itulah yang harus
// dipakai mengganti konstanta KODE_* di bawah.
//
// Cara kerja decode NEC (tanpa library, supaya tidak bergantung pada
// library IR yang belum tentu terinstal):
//   TSOP1838 mengeluarkan pulsa LOW saat menerima sinyal IR.
//   Setiap frame NEC diawali leader: LOW 9 ms lalu HIGH 4,5 ms,
//   diikuti 32 bit. Tiap bit diawali LOW 560 us, lalu HIGH 560 us
//   untuk bit 0 atau HIGH 1690 us untuk bit 1.
//   Menahan tombol mengirim frame ULANG: leader sama, HIGH 2,25 ms,
//   tanpa 32 bit — kode itu diabaikan supaya tombol tidak berulang
//   sendiri (tidak ada toggle ganda dari satu tekanan).
//
// Wiring (lihat schematic.png):
//   TSOP1838  OUT -> GPIO15, VCC -> 3V3, GND -> GND
//   Relay 1 (lampu)  IN1 -> GPIO26, VCC -> 5V, GND -> GND
//   Relay 2 (kipas)  IN2 -> GPIO27, VCC -> 5V, GND -> GND
//   Beban: lampu 220 V ke terminal NO relay 1, kipas 220 V ke NO relay 2.
//   COM tiap relay ke kabel fasa PLN.
//   PERHATIAN: jangan sentuh terminal 220 V saat alat menyala. Relay
//   modul harus yang optocoupler dan terpisah dari sisi tegangan rendah.
//   ESP32 dicatu USB 5V; relay dicatu 5V dari pin VIN ESP32 (bukan 3V3).
//
// Library yang dipakai: TIDAK ADA library eksternal — decode NEC ditulis
// manual dengan pulseIn, jadi sketch ini compile tanpa instalasi apa pun.
// ---------------------------------------------------------------------------

// ------------------------- Konfigurasi -------------------------------------
// Pin data sensor IR TSOP1838 (OUT aktif LOW saat menerima sinyal).
constexpr uint8_t PIN_IR = 15;

// Pin kontrol relay (modul relay aktif LOW: LOW = relay ON).
constexpr uint8_t PIN_RELAY_LAMPU = 26;
constexpr uint8_t PIN_RELAY_KIPAS = 27;

// LED bawaan ESP32, berkedip tiap kali kode remote diterima.
constexpr uint8_t PIN_LED_STATUS = 2;

// Logika relay aktif LOW.
constexpr uint8_t RELAY_NYALA = LOW;
constexpr uint8_t RELAY_MATI  = HIGH;

// ------------------------- Timing protokol NEC (mikrodetik) ----------------
constexpr unsigned long NEC_LEADER_LOW_US   = 9000;  // leader: LOW 9 ms
constexpr unsigned long NEC_LEADER_HIGH_US  = 4500;  // leader: HIGH 4,5 ms
constexpr unsigned long NEC_REPEAT_HIGH_US  = 2250;  // frame ulang: HIGH 2,25 ms
constexpr unsigned long NEC_BIT_LOW_US      = 560;   // tiap bit: LOW 560 us
constexpr unsigned long NEC_BIT_ONE_HIGH_US = 1690;  // bit 1: HIGH 1690 us
constexpr unsigned long NEC_BIT_ZERO_HIGH_US = 560;  // bit 0: HIGH 560 us
constexpr unsigned long NEC_TOLERANSI_US    = 500;   // toleransi ukur pulsa
constexpr unsigned long NEC_TIMEOUT_US      = 100000; // 100 ms, tunggu pulsa
constexpr uint8_t       NEC_JUMLAH_BIT      = 32;

// Kode khusus: frame ulang saat tombol ditahan (diabaikan).
constexpr uint32_t KODE_ULANG = 0xFFFFFFFFUL;

// ------------------------- Kode tombol remote (NEC, umum) ------------------
// Ganti nilai-nilai ini dengan kode remote TV-mu sendiri (lihat Serial
// Monitor saat menekan tombol).
constexpr uint32_t KODE_POWER = 0xFFA25DUL;  // POWER: matikan semua
constexpr uint32_t KODE_ANGKA_1 = 0xFF30CFUL; // tombol 1: toggle lampu
constexpr uint32_t KODE_ANGKA_2 = 0xFF18E7UL; // tombol 2: toggle kipas
constexpr uint32_t KODE_CH_PLUS  = 0xFFC23DUL; // CH+: lampu ON
constexpr uint32_t KODE_CH_MINUS = 0xFF22DDUL; // CH-: lampu OFF
constexpr uint32_t KODE_VOL_PLUS  = 0xFF629DUL; // VOL+: kipas ON
constexpr uint32_t KODE_VOL_MINUS = 0xFFA857UL; // VOL-: kipas OFF

// ------------------------- State -------------------------------------------
bool lampuNyala = false;
bool kipasNyala = false;

// ------------------------- Helper ------------------------------------------
// Cek apakah durasi pulsa terukur mendekati nilai yang diharapkan.
bool dekat(unsigned long terukur, unsigned long target) {
  return terukur >= target - NEC_TOLERANSI_US
      && terukur <= target + NEC_TOLERANSI_US;
}

// Baca satu frame NEC dari sensor IR. Mengembalikan kode 32 bit, atau
// KODE_ULANG bila itu frame ulang, atau 0 bila sinyal tidak valid.
uint32_t bacaKodeNec() {
  // Tunggu pulsa LOW leader. pulseIn mengembalikan 0 bila timeout.
  unsigned long leaderLow = pulseIn(PIN_IR, LOW, NEC_TIMEOUT_US);
  if (leaderLow == 0 || !dekat(leaderLow, NEC_LEADER_LOW_US)) {
    return 0;
  }
  unsigned long leaderHigh = pulseIn(PIN_IR, HIGH, NEC_TIMEOUT_US);
  if (leaderHigh == 0) {
    return 0;
  }
  // Frame ulang: HIGH 2,25 ms, tanpa 32 bit.
  if (dekat(leaderHigh, NEC_REPEAT_HIGH_US)) {
    return KODE_ULANG;
  }
  if (!dekat(leaderHigh, NEC_LEADER_HIGH_US)) {
    return 0;
  }
  // Baca 32 bit, MSB dulu.
  uint32_t kode = 0;
  for (uint8_t i = 0; i < NEC_JUMLAH_BIT; i++) {
    unsigned long bitLow = pulseIn(PIN_IR, LOW, NEC_TIMEOUT_US);
    if (bitLow == 0 || !dekat(bitLow, NEC_BIT_LOW_US)) {
      return 0;
    }
    unsigned long bitHigh = pulseIn(PIN_IR, HIGH, NEC_TIMEOUT_US);
    if (bitHigh == 0) {
      return 0;
    }
    kode <<= 1;
    if (dekat(bitHigh, NEC_BIT_ONE_HIGH_US)) {
      kode |= 1;
    } else if (!dekat(bitHigh, NEC_BIT_ZERO_HIGH_US)) {
      return 0;  // durasi HIGH bukan 0 maupun 1 -> sinyal rusak
    }
  }
  return kode;
}

// Tulis state ke relay (aktif LOW) dan laporkan ke Serial Monitor.
void aturRelay(uint8_t pinRelay, bool nyala, const char *namaAlat) {
  digitalWrite(pinRelay, nyala ? RELAY_NYALA : RELAY_MATI);
  Serial.print(namaAlat);
  Serial.println(nyala ? " NYALA" : " MATI");
}

// Matikan kedua alat sekaligus (tombol POWER).
void matikanSemua() {
  lampuNyala = false;
  kipasNyala = false;
  aturRelay(PIN_RELAY_LAMPU, false, "Lampu");
  aturRelay(PIN_RELAY_KIPAS, false, "Kipas");
  Serial.println("Semua alat dimatikan (POWER).");
}

// Jalankan aksi sesuai kode tombol yang diterima.
void prosesTombol(uint32_t kode) {
  switch (kode) {
    case KODE_POWER:
      matikanSemua();
      break;
    case KODE_ANGKA_1:
      lampuNyala = !lampuNyala;
      aturRelay(PIN_RELAY_LAMPU, lampuNyala, "Lampu");
      break;
    case KODE_ANGKA_2:
      kipasNyala = !kipasNyala;
      aturRelay(PIN_RELAY_KIPAS, kipasNyala, "Kipas");
      break;
    case KODE_CH_PLUS:
      lampuNyala = true;
      aturRelay(PIN_RELAY_LAMPU, true, "Lampu");
      break;
    case KODE_CH_MINUS:
      lampuNyala = false;
      aturRelay(PIN_RELAY_LAMPU, false, "Lampu");
      break;
    case KODE_VOL_PLUS:
      kipasNyala = true;
      aturRelay(PIN_RELAY_KIPAS, true, "Kipas");
      break;
    case KODE_VOL_MINUS:
      kipasNyala = false;
      aturRelay(PIN_RELAY_KIPAS, false, "Kipas");
      break;
    default:
      // Kode tidak dikenal: tampilkan supaya bisa dicatat dan dipakai
      // mengganti konstanta KODE_* di atas.
      Serial.print("Kode tidak dikenal: 0x");
      Serial.println(kode, HEX);
      break;
  }
}

// ------------------------- Setup & loop ------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_IR, INPUT);
  pinMode(PIN_RELAY_LAMPU, OUTPUT);
  pinMode(PIN_RELAY_KIPAS, OUTPUT);
  pinMode(PIN_LED_STATUS, OUTPUT);
  // Relay mati saat start (aktif LOW -> tulis HIGH).
  digitalWrite(PIN_RELAY_LAMPU, RELAY_MATI);
  digitalWrite(PIN_RELAY_KIPAS, RELAY_MATI);
  digitalWrite(PIN_LED_STATUS, LOW);
  Serial.println("Kontrol alat rumah pakai remote TV — siap.");
  Serial.println("Arahkan remote ke TSOP1838 lalu tekan tombol.");
}

void loop() {
  // TSOP1838 OUT turun ke LOW saat sinyal IR masuk.
  if (digitalRead(PIN_IR) == LOW) {
    uint32_t kode = bacaKodeNec();
    if (kode == 0 || kode == KODE_ULANG) {
      return;  // sinyal rusak atau frame ulang tombol ditahan
    }
    digitalWrite(PIN_LED_STATUS, HIGH);
    Serial.print("Kode diterima: 0x");
    Serial.println(kode, HEX);
    prosesTombol(kode);
    digitalWrite(PIN_LED_STATUS, LOW);
  }
}
