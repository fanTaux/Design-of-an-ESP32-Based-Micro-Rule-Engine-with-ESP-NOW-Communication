<p align="center"><strong>SISTEM TERTANAM &nbsp; / &nbsp; INTERNET OF THINGS</strong></p>

<h1 align="center">ESP32 Micro Rule Engine</h1>

<p align="center">
  Eksekusi aturan otomasi saat koneksi MQTT terputus<br>
  <sub>3 ESP32 &nbsp; • &nbsp; 2 jalur komunikasi &nbsp; • &nbsp; 2 program pencatat data</sub>
</p>

<p align="center">
  <a href="#arsitektur">Arsitektur</a> &nbsp;·&nbsp;
  <a href="#persiapan">Persiapan</a> &nbsp;·&nbsp;
  <a href="#distribusi-aturan">Distribusi aturan</a> &nbsp;·&nbsp;
  <a href="#pengujian">Pengujian</a> &nbsp;·&nbsp;
  <a href="#metrik">Metrik</a> &nbsp;·&nbsp;
  <a href="#keamanan">Keamanan</a>
</p>

**Ketika broker MQTT tidak terjangkau, apakah kenaikan suhu masih dapat memicu gerak servo dan bunyi buzzer?** Prototipe ini menguji pertanyaan tersebut dengan memindahkan evaluasi aturan ke ESP32 pemicu. Selama koneksi tersedia, platform IoT mengevaluasi data DHT11. Saat koneksi terputus, pemicu menggunakan salinan aturan yang tersimpan di perangkat dan mengirim perintah langsung melalui ESP-NOW.

![Arsitektur tiga ESP32. Jalur MQTT melalui platform IoT ditandai garis hijau utuh. Jalur ESP-NOW langsung dari pemicu ditandai garis jingga putus-putus.](docs/arsitektur.svg)

> [!IMPORTANT]
> Repositori ini memuat tiga *sketch* Arduino dan dua program Python. Eksperimen memerlukan broker MQTT dan layanan eksternal yang dapat mengevaluasi serta mendistribusikan aturan. Simpan kredensial setiap ESP32 hanya di `secrets.h` lokal. [Lihat panduan keamanan](#keamanan).

## Arsitektur

| Program | Peran dalam eksperimen | Antarmuka |
| :--- | :--- | :--- |
| [Pemicu DHT11](firmware/trigger_sensor_dht11/trigger_sensor_dht11.ino) | Membaca suhu dan kelembapan, memilih mode komunikasi, serta menjalankan aturan lokal. | GPIO 4 |
| [Aktuator servo](firmware/receiver_aktuator_servo/receiver_aktuator_servo.ino) | Menjalankan `putar_servo` dan memulihkan sudut `CLEAR` dari aturan yang tersimpan. | GPIO 18 |
| [Aktuator buzzer](firmware/receiver_aktuator_buzzer/receiver_aktuator_buzzer.ino) | Menjalankan `bunyi_buzzer` lalu mematikan keluaran setelah durasi perintah berakhir. | GPIO 25 |
| [Pencatat eksekusi](logger/logger_skripsi.py) | Memasangkan kejadian pengiriman, penerimaan, dan tindakan untuk setiap percobaan. | Serial → CSV |
| [Pencatat transisi](logger/logger_transisi.py) | Mencatat perubahan mode dan aktivitas aktuator selama masa pengamatan. | Serial → CSV |

### Perpindahan mode

Pemicu memantau status sesi MQTT. Status ini menunjukkan keterjangkauan broker dari pemicu. Gangguan layanan otomasi yang masih mempertahankan sesi MQTT aktif dapat luput dari deteksi.

| Keadaan | Keputusan pemicu |
| :--- | :--- |
| **MQTT terhubung** | Setiap 10 detik, pemicu membaca DHT11 dan mengirim telemetri yang valid. Platform mengevaluasi aturan dan mengirim perintah ke aktuator. |
| **MQTT terputus selama ≥ 30 detik** | Pemicu beralih ke ESP-NOW (*failover*). Perubahan status aturan lokal menentukan kapan perintah dikirim. |
| **MQTT kembali stabil selama ≥ 15 detik** | Pemicu menghentikan pengiriman ulang lokal yang masih tertunda dan kembali mengirim telemetri melalui MQTT (*failback*). |

Nilai 30 dan 15 detik adalah **ambang pada program**. Durasi transisi yang terukur juga dipengaruhi waktu deteksi, upaya penyambungan kembali, dan interval pemeriksaan. Untuk ESP-NOW, pemicu mencocokkan balasan berdasarkan alamat tujuan dan nomor urut. Tanpa balasan yang sesuai, pemicu mencoba mengirim hingga 10 kali dengan interval nominal 300 ms.

## Persiapan

### 1. Siapkan lingkungan

Gunakan tiga papan ESP32, satu sensor DHT11, satu servo SG90, satu modul buzzer dengan masukan digital, serta komputer dengan tiga koneksi serial. Pilih **ESP32 Dev Module** dan gunakan [panduan instalasi Arduino-ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html) untuk memasang dukungan papan.

| Komponen | Versi yang digunakan untuk verifikasi |
| :--- | :--- |
| Arduino CLI / Arduino-ESP32 | `1.2.2` / `3.3.7` dengan target `esp32:esp32:esp32` |
| Komunikasi dan JSON | PubSubClient `2.8` · ArduinoJson `7.4.2` |
| Sensor | DHT sensor library `1.4.6` · Adafruit Unified Sensor `1.1.15` |
| Servo | ESP32Servo `3.0.9` |
| Pencatatan | Python `3.12.16` · [pySerial `3.5`](requirements.txt) |

Pasang pustaka sesuai peran papan melalui *Library Manager*. Wi-Fi, TLS, ESP-NOW, dan `Preferences` sudah tersedia dalam paket Arduino-ESP32.

### 2. Buat konfigurasi privat

Di **masing-masing** direktori `firmware/<nama_sketch>/`, salin `secrets.h.example` menjadi `secrets.h`. Biarkan contoh tetap kosong. Skrip PowerShell berikut dapat dijalankan dari direktori utama tanpa menimpa konfigurasi yang sudah ada.

```powershell
Get-ChildItem -Path .\firmware -Recurse -Filter secrets.h.example | ForEach-Object {
    $target = Join-Path $_.DirectoryName 'secrets.h'
    if (-not (Test-Path -LiteralPath $target)) {
        Copy-Item -LiteralPath $_.FullName -Destination $target
    }
}
```

| Isian privat | Nilai yang dibutuhkan |
| :--- | :--- |
| `WIFI_SSID` dan `WIFI_PASSWORD` | Nama dan kata sandi jaringan Wi-Fi pengujian. |
| `MQTT_HOST` | Nama host broker tanpa skema, jalur, atau nomor port. Firmware menggunakan MQTT melalui TLS pada port `8883`. |
| `ACCESS_TOKEN` | Token unik untuk setiap perangkat. Klien memakai token perangkat tersebut sebagai nama pengguna dan kata sandi MQTT. |
| `SERVO_MAC` dan `BUZZER_MAC` | Hanya pada pemicu. Isi alamat Wi-Fi STA kedua aktuator dalam enam oktet heksadesimal. |
| `TRIGGER_MAC` | Pada masing-masing aktuator. Isi alamat Wi-Fi STA milik pemicu. |

Berkas `secrets.h` hanya diperlukan saat kompilasi. Nilai di dalamnya dapat tertanam dalam berkas biner. Simpan hasil kompilasi secara privat.

Gunakan alamat antarmuka **STA** yang tercatat pada perangkat atau platform. Ketiga radio harus berada pada kanal yang sama. Konfigurasi `channel = 0` mengikuti kanal radio saat ini. Untuk uji awal, pertahankan titik akses pada kanal tetap dan putuskan akses ke broker tanpa mematikan titik akses.

### 3. Kompilasi dan unggah

Buka setiap `.ino` dari direktori yang namanya sama dengan *sketch*, pilih port yang benar, lalu unggah ke papan sesuai peran. Kompilasi akan berhenti jika konfigurasi hilang, nilai wajib kosong, atau alamat tujuan masih seluruhnya nol.

Buka *Serial Monitor* pada **115200 baud**. Pastikan setiap papan menampilkan `MQTT connected` dan `ESP-NOW ready=1`. Cocokkan nomor kanal antarpapan. Jika TLS gagal, periksa resolusi nama, sinkronisasi waktu melalui NTP, serta kesesuaian rantai sertifikat broker dengan [ISRG Root X1](https://letsencrypt.org/certificates/) yang disertakan.

## Distribusi aturan

1. Buat aturan *Event–Condition–Action* (ECA) di platform. Pilih DHT11 sebagai sumber data dan tambahkan tindakan untuk kedua aktuator.
2. Buka **Rules → nama aturan → JSON → Publish again**. Pada platform yang digunakan dalam penelitian, menu ini mengirim JSON melalui MQTT ke perangkat yang terlibat.
3. Periksa balasan pada tab **Devices**. Di pemicu, cari `NVS rule tersimpan` saat aturan baru diterima. Mulai ulang pemicu dan periksa `NVS rule loaded` beserta nilai *hash* yang sama untuk mengonfirmasi bahwa salinan dapat dibaca kembali.
4. Uji satu siklus aktivasi dan pemulihan sebelum memutus koneksi. Untuk mengganti aturan, gunakan **Withdraw** pada aturan lama, terbitkan aturan baru, lalu verifikasi kembali isi konfigurasi melalui respons sistem.

> [!NOTE]
> Balasan penerimaan JSON dapat terkirim sebelum penulisan ke NVS selesai. Pesan kosong saat *withdraw* diabaikan oleh *firmware*, sehingga salinan lokal lama dapat tetap tersimpan. Pemicu menggunakan satu salinan terakhir. Terbitkan satu aturan uji pada satu waktu.

<details>
<summary><strong>Topik MQTT dan contoh JSON aturan</strong></summary>

Gunakan awalan `iot/<token>/` dengan token milik perangkat terkait. Tanda kurung sudut menandai nilai yang harus diganti secara privat.

| Akhiran topik | Arah dari sudut pandang perangkat | Isi |
| :--- | :--- | :--- |
| `telemetry` | Terbit | Data sensor atau status aktuator |
| `rules/+` | Terima | JSON aturan |
| `rules/<id>/ack` | Terbit | Balasan penerimaan aturan |
| `commands/+` | Terima | Perintah dan parameter |
| `commands/<id>/response` | Terbit | Hasil pemrosesan perintah |

Potongan berikut memperlihatkan struktur yang dibaca oleh evaluator lokal. Platform dapat menambahkan identitas publikasi, daftar perangkat, dan metadata lain saat mendistribusikan aturan. Gunakan hasil ekspor platform untuk proses impor.

```json
{
  "eca": {
    "when":  [[{"variable": "temperature", "operator": ">=", "threshold": 35}]],
    "clear": [[{"variable": "temperature", "operator": "<=", "threshold": 30}]]
  },
  "actions": [
    {"run_on": "ACTIVATE", "kind": "SEND_COMMAND", "method": "putar_servo", "params": {"angle": 180}},
    {"run_on": "ACTIVATE", "kind": "SEND_COMMAND", "method": "bunyi_buzzer", "params": {"duration_ms": 1000}},
    {"run_on": "CLEAR", "kind": "SEND_COMMAND", "method": "putar_servo", "params": {"angle": 90}}
  ]
}
```

Pada suhu 35 °C, aturan yang semula tidak aktif akan aktif. Jika suhu turun ke 33 °C, aturan tetap aktif. Saat suhu mencapai 30 °C, servo kembali ke 90°. Selisih kedua ambang membentuk histeresis. Pemicu menggabungkan kondisi di dalam satu kelompok dengan **AND** dan antarkelompok dengan **OR**. Evaluator lokal hanya memproses bagian ECA yang diimplementasikan, termasuk dua metode di atas. Pengaturan seperti *cooldown* platform tidak diterapkan oleh evaluator lokal.

</details>

<details>
<summary><strong>Data yang dipertahankan setelah ESP32 dimulai ulang</strong></summary>

Pemicu menyimpan JSON aturan dan nilai *hash* FNV-1a 32 bit melalui [Preferences dan NVS](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html). Nilai *hash* membantu menghindari penulisan ulang pesan yang sama. Pemeriksaan tersebut tidak mengautentikasi pengirim.

Servo menyimpan JSON dan *hash* untuk memperoleh sudut `CLEAR`, dengan nilai bawaan 90°. Buzzer memeriksa pesan aturan dan mengirim balasan tanpa menyimpan aturan ke NVS. Durasi bunyi dibatasi pada 1–5.000 ms. Keluaran buzzer berupa sinyal digital sehingga parameter `frequency` tidak mengatur frekuensi nada.

</details>

## Pengujian

### Siapkan pencatat serial

Dari direktori utama, jalankan perintah berikut di PowerShell. Kedua program menggunakan nama port Windows, misalnya `COM4`. Pilih port berdasarkan papan yang terhubung ke komputer Anda.

```powershell
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -m serial.tools.list_ports
```

Tutup *Serial Monitor*. Jalankan **satu pencatat pada satu waktu** karena keduanya membuka ketiga port yang sama.

| Tujuan | Perintah PowerShell |
| :--- | :--- |
| Mengukur eksekusi aturan | `.\.venv\Scripts\python.exe .\logger\logger_skripsi.py` |
| Mengamati perpindahan mode | `.\.venv\Scripts\python.exe .\logger\logger_transisi.py` |

### Pilih satu skenario

Tabel berikut merupakan contoh konfigurasi platform. Simbol *T* menyatakan suhu dalam °C dan *H* menyatakan kelembapan relatif dalam persen. Kolom servo menunjukkan urutan sudut aktivasi dan pemulihan.

| Skenario | Aktivasi | Pemulihan | Servo | Durasi buzzer |
| :--- | :--- | :--- | :---: | ---: |
| 1 · Suhu | T ≥ 35 | T ≤ 30 | 180° → 90° | 1 s |
| 2 · Suhu dan kelembapan | T ≥ 35 **dan** H ≤ 50 | T ≤ 32 **dan** H ≥ 65 | 180° → 90° | 1 s |
| 3 · Kelembapan | H ≥ 85 | H ≤ 75 | 90° → 0° | 3 s |

> [!WARNING]
> **Selaraskan dua pengaturan sebelum merekam data.** Pada skenario 1, `logger_skripsi.py` menggunakan `> 35` dan `< 30` untuk telemetri MQTT. Jika memakai tabel di atas, ubah kedua pembanding dan petunjuknya agar mencakup titik batas. Pada skenario 2, `clear_angle` di pencatat eksekusi dan petunjuk pencatat transisi masih menggunakan 0°. Jika aturan menggunakan 90°, sesuaikan keduanya ke 90°. Catat konfigurasi yang benar-benar digunakan pada setiap sesi.

**Eksekusi aturan.** Mulai dari kondisi normal, capai kondisi aktivasi, lalu kembalikan sensor ke kondisi pemulihan. Tunggu pesan `SIAP TRIAL BERIKUTNYA` sebelum mengulangi percobaan. Ulangi prosedur setelah pemicu melaporkan `CSVLOG,MODE,ESPNOW` untuk mengamati jalur lokal. Tekan `Ctrl+C` ketika sesi selesai.

**Transisi komunikasi.** Tekan Enter bersamaan dengan perubahan konektivitas sesuai petunjuk program. Pencatat memandu lima siklus, tiga pada kondisi normal dan dua pada kondisi aktif. Jendela pengamatan aktuator selama 12 detik setelah deteksi mode terpisah dari durasi transisi. Catat jenis gangguan yang digunakan karena memutus akses broker dan mematikan titik akses dapat memengaruhi radio secara berbeda.

<details>
<summary><strong>Berkas keluaran dan pemeriksaan kualitas data</strong></summary>

| Pola nama CSV di direktori kerja | Isi |
| :--- | :--- |
| `skenario{n}_{waktu}.csv` | Satu baris per percobaan yang tercatat, termasuk `rx_*`, `act_*`, `pdr_trial_pct`, `ssr_trial`, dan waktu eksekusi. |
| `skenario{n}_{waktu}_clear.csv` | Penanda pemulihan dan sumber kejadian. |
| `skenario{n}_transisi_{waktu}.csv` | Waktu awal dan deteksi, arah transisi, durasi, serta aktivitas aktuator. |

- Bandingkan jumlah percobaan yang direncanakan dan yang tercatat. Pada MQTT, percobaan dimulai ketika pencatat menerima kejadian `RX_MQTT` yang memenuhi syarat. Apabila kedua laporan penerimaan hilang, satu percobaan dapat luput dari CSV.
- Periksa baris dengan `act_* = 1` dan `rx_* = 0` pada aktuator yang sama. Kejadian serial dapat terlewat atau tiba di luar urutan. Simpan catatan asli dan telusuri penyebabnya sebelum menafsirkan hasil.
- Biarkan nilai waktu yang tidak tersedia tetap kosong. Menggantinya dengan nol akan menurunkan rata-rata secara keliru.

</details>

## Metrik

Hitung metrik per skenario dan mode komunikasi. Untuk $N$ percobaan yang tercatat, $r_{i,s}$ dan $r_{i,b}$ bernilai 1 jika laporan penerimaan servo dan buzzer teramati pada percobaan $i$. Variabel $a_{i,s}$ dan $a_{i,b}$ menyatakan laporan tindakan yang berhasil.

| Metrik | Definisi operasional |
| :--- | :--- |
| **Packet Delivery Ratio (PDR)** | $100 \times \frac{\sum_{i=1}^{N}(r_{i,s}+r_{i,b})}{2N}$ persen. Setiap tujuan dihitung maksimal satu kali per percobaan, termasuk jika ada pengiriman ulang. |
| **Service Success Ratio (SSR)** | $100 \times \frac{\sum_{i=1}^{N} a_{i,s} a_{i,b}}{N}$ persen. Percobaan berhasil jika kedua aktuator melaporkan tindakan yang berhasil. |
| **Rule Execution Delay** | $1000 \times (\max_j t_{ACT,j} - \min_j t_{TX,j})$ milidetik untuk percobaan yang berhasil. Waktu masukan dalam detik dan $j$ menunjukkan aktuator. |

**Ilustrasi perhitungan.** Jika hanya servo yang melaporkan penerimaan dan tindakan, PDR percobaan itu 50%, SSR bernilai 0, dan waktu eksekusi keseluruhan kosong.

Dalam mode MQTT, titik awal mengacu pada pengiriman telemetri terakhir saat percobaan dimulai. Pada ESP-NOW, pencatat menggunakan pengiriman pertama untuk setiap tujuan. Bila penanda pengiriman tidak tersedia, program memakai waktu awal percobaan. Jendela tunggu pencatat eksekusi adalah 15 detik.

Waktu dicatat ketika komputer membaca peristiwa serial. Nilainya mencakup pengaruh antrean serial dan penjadwalan komputer. Laporan `ACT` menandai eksekusi perintah oleh *firmware*. Verifikasi gerak mekanis servo atau waktu berakhirnya bunyi memerlukan pengamatan terpisah.

## Keamanan

- **Berkas publik.** Pertahankan [`.gitignore`](.gitignore), tiga templat kosong, dan kode sumber. Saat mengunggah lewat peramban, pilih isi paket publik yang masih bersih. Hindari menyertakan `secrets.h`, hasil kompilasi, ekspor platform, CSV, rekaman serial, dan tangkapan layar perangkat.
- **Kredensial perangkat.** Token menjadi bagian dari topik MQTT. Batasi akses topik per perangkat di broker. Jika token atau kata sandi pernah terekspos, [cabut atau ganti kredensial tersebut](https://docs.github.com/en/authentication/keeping-your-account-and-data-secure/removing-sensitive-data-from-a-repository). [Aturan pengabaian Git](https://docs.github.com/en/get-started/git-basics/ignoring-files) tidak menghapus riwayat yang telah tersimpan.
- **Batas penggunaan.** MQTT memakai TLS. Konfigurasi [ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html) pada prototipe ini tidak mengaktifkan enkripsi antarpasangan. Gunakan lingkungan pengujian terkendali dan hindari pengiriman rahasia melalui jalur tersebut.

Untuk publikasi awal melalui Git, jalankan perintah berikut dari direktori utama repositori yang baru diinisialisasi. Pastikan ketiga templat masih kosong.

```console
git check-ignore -v firmware/trigger_sensor_dht11/secrets.h firmware/receiver_aktuator_servo/secrets.h firmware/receiver_aktuator_buzzer/secrets.h
git add -- .gitignore README.md requirements.txt docs/arsitektur.svg firmware/*/*.ino firmware/*/secrets.h.example logger/logger_skripsi.py logger/logger_transisi.py
git status --short
git diff --cached --name-only
```

Perintah pertama seharusnya mencantumkan ketiga berkas privat sebagai berkas yang diabaikan. Pada publikasi awal, daftar berkas yang siap masuk ke *commit* seharusnya berisi 12 berkas. Periksa kembali isi setiap berkas sebelum mengirimkannya ke GitHub.

---

**Cakupan verifikasi** · Ketiga *sketch* berhasil dikompilasi dengan konfigurasi sintetis. Kedua program Python diperiksa dengan simulasi peristiwa serial. Pengujian pada papan fisik, broker, dan platform diperlukan untuk memperoleh hasil eksperimen.
