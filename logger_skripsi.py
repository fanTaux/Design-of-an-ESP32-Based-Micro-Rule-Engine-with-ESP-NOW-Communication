import csv
import math
import queue
import threading
import time
from datetime import datetime

import serial
from serial.tools import list_ports


DEFAULT_PORTS = {
    "TRIGGER": "COM15",
    "SERVO": "COM8",
    "BUZZER": "COM22",
}

BAUD_RATE = 115200
WINDOW_TIMEOUT = 15.0
PENDING_TTL = 5.0
SERVO_METHODS = {"putar_servo", "set_servo"}
TARGETS = ("SERVO", "BUZZER")

SCENARIOS = {
    "1": {
        "name": "Skenario 1 (Suhu)",
        "activate_angle": 180,
        "clear_angle": 90,
        "trigger_desc": "Panaskan DHT11 hingga suhu >35 C",
        "clear_desc": "Dinginkan DHT11 hingga suhu <30 C",
    },
    "2": {
        "name": "Skenario 2 (Suhu dan Kelembapan)",
        "activate_angle": 180,
        "clear_angle": 0,
        "trigger_desc": "Atur suhu >=35 C dan kelembapan <=50%",
        "clear_desc": "Atur suhu <=32 C dan kelembapan >=65%",
    },
    "3": {
        "name": "Skenario 3 (Kelembapan)",
        "activate_angle": 90,
        "clear_angle": 0,
        "trigger_desc": "Naikkan kelembapan hingga >=85%",
        "clear_desc": "Turunkan kelembapan hingga <=75%",
    },
}

TRIAL_HEADERS = [
    "timestamp", "skenario", "trial_id", "mode", "suhu_c",
    "kelembapan_pct", "rx_servo", "rx_buzzer", "pdr_trial_pct",
    "act_servo", "act_buzzer", "ssr_trial", "delay_servo_ms",
    "delay_buzzer_ms", "rule_execution_delay_ms",
]

CLEAR_HEADERS = [
    "timestamp_clear", "skenario", "trial_id", "mode", "sumber_clear",
]


def timestamp():
    return datetime.now().isoformat(sep=" ", timespec="milliseconds")


def pilih_skenario():
    for nomor, cfg in SCENARIOS.items():
        print(f"[{nomor}] {cfg['name']}")

    while True:
        nomor = input("Pilih skenario [Enter = 1]: ").strip() or "1"
        if nomor in SCENARIOS:
            return nomor
        print("Masukkan 1, 2, atau 3.")


def pilih_port():
    tersedia = [p.device for p in list_ports.comports()]
    print("Port terdeteksi:", ", ".join(tersedia) or "tidak ada")
    ports = {}
    for node, default in DEFAULT_PORTS.items():
        pilihan = input(f"Port {node} [Enter = {default}]: ").strip()
        ports[node] = pilihan.upper() or default
    return ports


def baca_serial(node, port, events, stop):
    """Baca sampai newline agar timeout tidak memotong satu pesan CSVLOG."""
    try:
        with serial.Serial() as ser:
            ser.port = port
            ser.baudrate = BAUD_RATE
            ser.timeout = 0.1
            ser.dtr = False
            ser.rts = False
            ser.open()
            print(f"[TERHUBUNG] {node} pada {port}")
            buffer = bytearray()

            while not stop.is_set():
                chunk = ser.read(ser.in_waiting or 1)
                if not chunk:
                    continue
                buffer.extend(chunk)

                while b"\n" in buffer:
                    line, _, rest = buffer.partition(b"\n")
                    buffer = bytearray(rest)
                    awal = line.find(b"CSVLOG,")
                    if awal < 0:
                        continue
                    teks = line[awal:].decode("utf-8", errors="replace")
                    parts = [p.strip() for p in teks.strip().split(",")]
                    if len(parts) >= 2:
                        events.put((time.perf_counter(), timestamp(), node, parts))

    except (serial.SerialException, OSError) as exc:
        print(f"[ERROR SERIAL] {node} ({port}): {exc}")


class DataLogger:
    def __init__(self, nomor, trial_file, clear_file):
        self.nomor = nomor
        self.cfg = SCENARIOS[nomor]
        self.trial_file = trial_file
        self.clear_file = clear_file
        self.writer = csv.DictWriter(trial_file, fieldnames=TRIAL_HEADERS)
        self.clear_writer = csv.writer(clear_file)
        self.writer.writeheader()
        self.clear_writer.writerow(CLEAR_HEADERS)
        trial_file.flush()
        clear_file.flush()

        self.trial = None
        self.counter = 0
        self.rows = []
        self.mqtt_armed = False
        self.espnow_off = False
        self.mqtt_sample = (None, "", "")

        # Buffer event aktuator ESP-NOW yang datang sebelum TX_ESPNOW dari TRIGGER
        self.pending = []
        # Pelacak seq agar sisa retry perintah lama tidak memulai trial baru
        self.espnow_last_seq = 0
        self.espnow_clear_seq = 0

    def mulai(self, mode, t0, waktu, suhu="", hum=""):
        if self.trial is not None:
            return

        self.counter += 1
        self.trial = {
            "id": self.counter,
            "mode": mode,
            "waktu": waktu,
            "suhu": suhu,
            "hum": hum,
            "t0": t0,
            "tx": {},
            "rx": set(),
            "act": {},
            "seq": {},
            "tercatat": False,
        }
        print(f"[MULAI] Trial {self.counter} | {mode} | T={suhu} C | H={hum}%")

    def aktif(self, mode):
        r = self.trial
        return r is not None and r["mode"] == mode and not r["tercatat"]

    def catat_trial(self):
        r = self.trial
        if r is None or r["tercatat"]:
            return

        delay = {}
        for node in TARGETS:
            awal = r["tx"].get(node, r["t0"])
            delay[node] = (
                round((r["act"][node] - awal) * 1000, 3)
                if node in r["act"] else ""
            )

        ssr = int(all(node in r["act"] for node in TARGETS))
        rule_delay = ""
        if ssr:
            awal = min(r["tx"].get(node, r["t0"]) for node in TARGETS)
            rule_delay = round((max(r["act"].values()) - awal) * 1000, 3)

        row = {
            "timestamp": r["waktu"],
            "skenario": self.nomor,
            "trial_id": r["id"],
            "mode": r["mode"],
            "suhu_c": r["suhu"],
            "kelembapan_pct": r["hum"],
            "rx_servo": int("SERVO" in r["rx"]),
            "rx_buzzer": int("BUZZER" in r["rx"]),
            "pdr_trial_pct": 100.0 * len(r["rx"]) / len(TARGETS),
            "act_servo": int("SERVO" in r["act"]),
            "act_buzzer": int("BUZZER" in r["act"]),
            "ssr_trial": ssr,
            "delay_servo_ms": delay["SERVO"],
            "delay_buzzer_ms": delay["BUZZER"],
            "rule_execution_delay_ms": rule_delay,
        }
        self.writer.writerow(row)
        self.trial_file.flush()
        self.rows.append(row)
        r["tercatat"] = True

        print(f"[TERCATAT] Trial {r['id']} | PDR={row['pdr_trial_pct']:.0f}% "
              f"| SSR={ssr} | Delay={rule_delay} ms")

    def clear(self, mode, waktu, sumber):
        if mode == "MQTT":
            self.mqtt_armed = False
        elif mode == "ESPNOW":
            self.espnow_off = True
            self.espnow_clear_seq = self.espnow_last_seq

        r = self.trial
        if r is None or r["mode"] != mode:
            return

        self.catat_trial()
        self.clear_writer.writerow([waktu, self.nomor, r["id"], mode, sumber])
        self.clear_file.flush()
        self.trial = None

        print(f"[CLEAR] Trial {r['id']} | {sumber}")
        print(f"[SIAP TRIAL BERIKUTNYA] {self.cfg['trigger_desc']}.")

    def cek_selesai(self, sekarang):
        r = self.trial
        if r is None or r["tercatat"]:
            return
        if len(r["act"]) == len(TARGETS) or sekarang - r["t0"] >= WINDOW_TIMEOUT:
            self.catat_trial()
            print(f"[MENUNGGU CLEAR] {self.cfg['clear_desc']}.")

    def terapkan_espnow(self, node, tag, p, t):
        """Terapkan satu event RX/ACT ESP-NOW ke trial yang sedang aktif."""
        if tag == "RX_ESPNOW":
            self.trial["rx"].add(node)
        elif int(float(p[4])) == 1:
            self.trial["act"].setdefault(node, t)

    def putar_ulang(self, seq, node):
        """Proses event aktuator yang datang lebih dulu dari TX_ESPNOW miliknya."""
        sisa = []
        for ev in self.pending:
            t, n, tag, p, s = ev
            if n == node and s == seq:
                self.terapkan_espnow(n, tag, p, t)
            else:
                sisa.append(ev)
        self.pending = sisa

    def proses_trigger(self, tag, p, t, waktu):
        if tag == "MODE":
            print(f"[TRANSISI MODE] {p[2]}")
            self.espnow_last_seq = 0
            self.espnow_clear_seq = 0
            return

        if tag == "TX_MQTT":
            suhu = p[2]
            hum = p[3] if len(p) > 3 else ""
            if self.nomor == "1":
                nilai = float(suhu)
                if not math.isfinite(nilai):
                    raise ValueError("suhu tidak valid")
                if nilai < 30.0:
                    self.clear("MQTT", waktu, f"TX_MQTT suhu={suhu} C")
                elif nilai > 35.0:
                    self.mqtt_armed = True
            self.mqtt_sample = (t, suhu, hum)
            return

        if tag == "RULE_OFF":
            mode = p[-1].upper()
            if mode in ("MQTT", "ESPNOW"):
                self.clear(mode, waktu, f"RULE_OFF ({mode})")
            return

        if tag == "RULE_ON":
            mode = p[-1].upper()
            suhu = p[2]
            hum = p[3] if len(p) >= 5 else ""
            if mode == "MQTT":
                self.mqtt_armed = True
                if self.mqtt_sample[0] is None:
                    self.mqtt_sample = (t, suhu, hum)
            elif mode == "ESPNOW":
                self.espnow_off = False
                self.espnow_last_seq = 0
                self.espnow_clear_seq = 0
                self.mulai(mode, t, waktu, suhu, hum)
            return

        if tag != "TX_ESPNOW":
            return

        seq, method = int(p[2]), p[3].lower()
        nilai = int(float(p[4]))
        target = "SERVO" if method in SERVO_METHODS else "BUZZER"
        self.espnow_last_seq = max(self.espnow_last_seq, seq)

        if target == "SERVO" and nilai == self.cfg["clear_angle"]:
            if self.nomor == "1":
                self.clear("ESPNOW", waktu, f"TX_ESPNOW servo={nilai} deg")
            self.espnow_clear_seq = max(self.espnow_clear_seq, seq)
            return

        # Setelah clear, hanya perintah baru (seq lebih besar) yang boleh memulai trial.
        # Sisa retry perintah lama dibuang, tanpa bergantung pada urutan servo/buzzer.
        if self.espnow_off:
            if seq <= self.espnow_clear_seq:
                return
            self.espnow_off = False

        self.mulai("ESPNOW", t, waktu)
        if self.aktif("ESPNOW"):
            self.trial["seq"][seq] = target
            self.trial["tx"].setdefault(target, t)
            self.putar_ulang(seq, target)

    def proses_aktuator(self, node, tag, p, t, waktu):
        if node == "SERVO" and tag.startswith("CLEAR_"):
            r = self.trial
            if r is None:
                return

            # Di skenario 1, servo MQTT dapat kembali sendiri setelah 3 s.
            # Tunggu bukti clear dari node TRIGGER untuk mode ini.
            if self.nomor == "1" and r["mode"] == "MQTT":
                return

            sumber = ",".join(p[1:])
            mode_pesan = sumber.upper()
            if any(m in mode_pesan and m != r["mode"] for m in ("MQTT", "ESPNOW")):
                return
            self.clear(r["mode"], waktu, sumber)
            return

        if tag == "RX_MQTT":
            if self.nomor == "1" and not self.mqtt_armed:
                return
            t0, suhu, hum = self.mqtt_sample
            self.mulai("MQTT", t if t0 is None else t0, waktu, suhu, hum)
            if self.aktif("MQTT"):
                self.trial["rx"].add(node)

        elif tag == "ACT_MQTT" and self.aktif("MQTT"):
            if int(float(p[4])) == 1:
                self.trial["act"].setdefault(node, t)

        elif tag in ("RX_ESPNOW", "ACT_ESPNOW"):
            seq = int(p[2])
            r = self.trial
            terdaftar = r["seq"] if r is not None else {}
            if self.aktif("ESPNOW") and terdaftar.get(seq) == node:
                self.terapkan_espnow(node, tag, p, t)
            elif seq not in terdaftar:
                # TX_ESPNOW untuk seq ini belum terbaca: tahan dulu
                self.pending.append((t, node, tag, p, seq))

    def proses(self, event):
        t, waktu, node, parts = event
        tag = parts[1].upper()
        self.pending = [e for e in self.pending if t - e[0] < PENDING_TTL]
        try:
            if node == "TRIGGER":
                self.proses_trigger(tag, parts, t, waktu)
            else:
                self.proses_aktuator(node, tag, parts, t, waktu)
        except (ValueError, IndexError):
            print(f"[FORMAT SERIAL] {node}: pesan diabaikan karena format tidak valid.")

        self.cek_selesai(t)

    def ringkasan(self):
        for mode in ("MQTT", "ESPNOW"):
            rows = [r for r in self.rows if r["mode"] == mode]
            if not rows:
                continue
            n = len(rows)
            pdr = sum(r["pdr_trial_pct"] for r in rows) / n
            ssr = 100 * sum(r["ssr_trial"] for r in rows) / n
            delays = [
                r["rule_execution_delay_ms"] for r in rows
                if r["rule_execution_delay_ms"] != ""
            ]
            rata_delay = f"{sum(delays) / len(delays):.3f} ms" if delays else "-"
            print(f"{mode} | N={n} | PDR={pdr:.2f}% | SSR={ssr:.2f}% "
                  f"| Rata-rata delay={rata_delay}")


def main():
    nomor = pilih_skenario()
    ports = pilih_port()
    nama = f"skenario{nomor}_{datetime.now():%Y%m%d_%H%M%S_%f}"
    events = queue.Queue()
    stop = threading.Event()

    with open(f"{nama}.csv", "w", newline="", encoding="utf-8") as trial_file, \
         open(f"{nama}_clear.csv", "w", newline="", encoding="utf-8") as clear_file:

        logger = DataLogger(nomor, trial_file, clear_file)
        threads = [
            threading.Thread(
                target=baca_serial, args=(node, port, events, stop), daemon=True
            )
            for node, port in ports.items()
        ]
        for thread in threads:
            thread.start()

        print(f"[AKTIF] {logger.cfg['name']}")
        print(f"[INSTRUKSI] {logger.cfg['trigger_desc']}. Tekan Ctrl+C untuk selesai.")

        try:
            while any(thread.is_alive() for thread in threads) or not events.empty():
                try:
                    event = events.get(timeout=0.1)
                except queue.Empty:
                    logger.cek_selesai(time.perf_counter())
                else:
                    logger.proses(event)
        except KeyboardInterrupt:
            print("\nMengakhiri pencatatan...")
        finally:
            stop.set()
            for thread in threads:
                thread.join(timeout=1)
            while not events.empty():
                logger.proses(events.get_nowait())
            logger.catat_trial()
            logger.ringkasan()

    print(f"Data trial: {nama}.csv")
    print(f"Data clear: {nama}_clear.csv")


if __name__ == "__main__":
    main()
