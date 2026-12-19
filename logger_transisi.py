import csv
import os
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
TOTAL_SIKLUS = 5
SETTLE_S = 12.0   # jendela pengamatan aktuator SETELAH mode terdeteksi (> 1 siklus DHT = 10 s)

SCENARIOS = {
    "1": {
        "name": "Skenario 1 (Suhu)",
        "normal_label": "Suhu Normal (<= 30 C)",
        "active_label": "Suhu Aktif (>= 35 C)",
        "trigger_instr": "Panaskan DHT11 hingga >= 35.0 C sampai servo bergerak ke 180 deg dan buzzer berbunyi dalam mode ESPNOW.",
        "clear_instr": "Dinginkan DHT11 <= 30.0 C hingga platform mengirim Clear dan servo kembali ke 90 deg sebelum masuk ke siklus berikutnya.",
    },
    "2": {
        "name": "Skenario 2 (Suhu & Kelembapan)",
        "normal_label": "Kondisi Normal (T <= 32 C & H >= 65%)",
        "active_label": "Kondisi Aktif (T >= 35 C & H <= 50%)",
        "trigger_instr": "Atur DHT11 hingga T >= 35.0 C dan H <= 50.0% sampai servo ke 180 deg dan buzzer berbunyi dalam mode ESPNOW.",
        "clear_instr": "Kembalikan DHT11 ke T <= 32.0 C dan H >= 65.0% hingga platform mengirim Clear dan servo kembali ke 0 deg.",
    },
    "3": {
        "name": "Skenario 3 (Kelembapan)",
        "normal_label": "Kelembapan Normal (<= 75%)",
        "active_label": "Kelembapan Aktif (>= 85%)",
        "trigger_instr": "Lembapkan DHT11 hingga >= 85.0% sampai servo bergerak ke 90 deg dan buzzer berbunyi 3 detik dalam mode ESPNOW.",
        "clear_instr": "Turunkan kelembapan DHT11 <= 75.0% hingga platform mengirim Clear dan servo kembali ke 0 deg.",
    },
}

lock = threading.Lock()
stop_event = threading.Event()
mode_detected_event = threading.Event()

state = {
    "target_mode": None,
    "t_action": None,
    "t_detected": None,
    "ts_detected": None,
    "actuator_events": [],
    "last_mode": None,
    "last_mode_t": None,
    "last_mode_ts": None,
    "rx_lines": {"TRIGGER": 0, "SERVO": 0, "BUZZER": 0},
}


def now_str():
    return datetime.now().strftime("%Y-%m-%d %H:%M:%S.%f")[:-3]


def normalize_mode(raw_mode):
    val = raw_mode.strip().upper()
    if val in ("MQTT", "MODE_MQTT"):
        return "MQTT"
    if val in ("ESPNOW", "MODE_ESPNOW"):
        return "ESPNOW"
    return val


def pilih_skenario():
    print("Pilih Skenario Pengujian Transisi:")
    for k, v in SCENARIOS.items():
        print(f"  [{k}] {v['name']}")
    while True:
        pilihan = input("Masukkan nomor skenario (1/2/3) [Enter = 1]: ").strip()
        if pilihan == "":
            return "1", SCENARIOS["1"]
        if pilihan in SCENARIOS:
            return pilihan, SCENARIOS[pilihan]
        print("Pilihan tidak valid. Masukkan 1, 2, atau 3.")


def pilih_port_com():
    available = [p.device for p in list_ports.comports()]
    print("\nPort COM terdeteksi di Windows:", ", ".join(available) if available else "TIDAK ADA")
    ports = dict(DEFAULT_PORTS)

    for node, default_port in DEFAULT_PORTS.items():
        if available and default_port not in available:
            inp = input(f"Port default {node} ({default_port}) tidak ditemukan. Masukkan COM untuk {node}: ").strip().upper()
            if inp:
                ports[node] = inp
        else:
            inp = input(f"Port {node} [Enter = {default_port}]: ").strip().upper()
            if inp:
                ports[node] = inp
    return ports


def buka_serial_aman(port_name):
    ser = serial.Serial()
    ser.port = port_name
    ser.baudrate = BAUD_RATE
    ser.timeout = 0.1
    ser.dtr = False
    ser.rts = False
    ser.open()
    time.sleep(0.1)
    ser.reset_input_buffer()
    return ser


def trigger_detected(new_mode, t_now, ts_now):
    state["last_mode"] = new_mode
    state["last_mode_t"] = t_now
    state["last_mode_ts"] = ts_now
    if state["target_mode"] == new_mode and not mode_detected_event.is_set():
        state["t_detected"] = t_now
        state["ts_detected"] = ts_now
        mode_detected_event.set()


def read_serial_port(node_name, port_name):
    try:
        ser = buka_serial_aman(port_name)
        print(f"[TERHUBUNG] {node_name} pada {port_name}")
    except serial.SerialException as e:
        print(f"[ERROR] Gagal membuka {node_name} ({port_name}): {e}")
        print("        Pastikan Serial Monitor Arduino IDE sudah ditutup dan nomor COM benar.")
        return

    with ser:
        while not stop_event.is_set():
            try:
                raw_bytes = ser.readline()
                if not raw_bytes:
                    continue

                raw_line = raw_bytes.decode("utf-8", errors="ignore").strip()
                if not raw_line:
                    continue

                t_now = time.perf_counter()
                ts_now = now_str()

                with lock:
                    state["rx_lines"][node_name] += 1

                if "CSVLOG," in raw_line:
                    csv_part = raw_line[raw_line.index("CSVLOG,"):]
                    parts = csv_part.split(",")
                    if len(parts) < 2:
                        continue
                    tag = parts[1].strip().upper()

                    with lock:
                        if node_name == "TRIGGER":
                            if tag == "MODE" and len(parts) >= 3:
                                new_mode = normalize_mode(parts[2])
                                print(f"\n[{ts_now}] >>> [TRIGGER] Masuk mode: {new_mode} <<<")
                                trigger_detected(new_mode, t_now, ts_now)

                            elif tag == "TX_MQTT":
                                print(f"[{ts_now}] [TRIGGER] {csv_part}")
                                if state["target_mode"] == "MQTT":
                                    trigger_detected("MQTT", t_now, ts_now)

                            elif tag in ("TX_ESPNOW", "RULE_ON", "RULE_OFF"):
                                print(f"[{ts_now}] [TRIGGER] {csv_part}")
                                if state["target_mode"] == "ESPNOW":
                                    trigger_detected("ESPNOW", t_now, ts_now)

                        elif node_name in ("SERVO", "BUZZER") and (
                            tag in ("ACT_MQTT", "ACT_ESPNOW") or tag.startswith("CLEAR_")
                        ):
                            info = f"{node_name}:{csv_part.replace('CSVLOG,', '')}"
                            state["actuator_events"].append(info)
                            print(f"[{ts_now}] [AKTUATOR] {info}")
                else:
                    if node_name == "TRIGGER":
                        # Hindari meneruskan isi log bebas, misalnya topik MQTT atau konfigurasi.
                        with lock:
                            if "MODE_ESPNOW" in raw_line:
                                trigger_detected("ESPNOW", t_now, ts_now)
                            elif "MODE_MQTT" in raw_line:
                                trigger_detected("MQTT", t_now, ts_now)

            except serial.SerialException as e:
                print(f"[TERPUTUS] Koneksi serial {node_name} ({port_name}) terputus: {e}")
                break
            except (ValueError, IndexError):
                continue


def tunggu_pengamatan():
    print(f"[PENGAMATAN] Memantau aktuator {SETTLE_S:.0f} detik setelah transisi (deteksi false trigger)...")
    end = time.perf_counter() + SETTLE_S
    while not stop_event.is_set() and time.perf_counter() < end:
        time.sleep(0.1)


def wait_for_target_mode():
    while not stop_event.is_set():
        if mode_detected_event.wait(timeout=0.2):
            return


def jalankan_pengujian_transisi(scenario_cfg, output_csv):
    headers = [
        "siklus",
        "kondisi_suhu",
        "jenis_transisi",
        "mode_awal",
        "mode_tujuan",
        "waktu_aksi",
        "waktu_terdeteksi",
        "durasi_transisi_ms",
        "durasi_transisi_s",
        "aktivitas_aktuator",
    ]

    hasil = []

    with open(output_csv, mode="w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=headers)
        writer.writeheader()
        f.flush()

        print(f"\n[AKTIF] {scenario_cfg['name']} | File output: {output_csv}")
        print("Pastikan jaringan Wi-Fi pengujian MENYALA dan semua node dalam mode MQTT sebelum memulai.")
        print("Tekan Ctrl + C kapan saja untuk menghentikan pengujian dengan aman.\n")

        for siklus in range(1, TOTAL_SIKLUS + 1):
            kondisi = scenario_cfg["normal_label"] if siklus <= 3 else scenario_cfg["active_label"]
            print(f"\n==================== SIKLUS {siklus} / {TOTAL_SIKLUS} [{kondisi}] ====================")

            input(f"[Siklus {siklus} - Failover] Tekan [ENTER] TEPAT saat Anda MEMATIKAN Wi-Fi...")
            t0_fo = time.perf_counter()
            ts0_fo = now_str()

            with lock:
                state["target_mode"] = "ESPNOW"
                state["t_action"] = t0_fo
                state["actuator_events"] = []
                if (
                    state["last_mode"] == "ESPNOW"
                    and state["last_mode_t"] is not None
                    and (t0_fo - state["last_mode_t"]) <= 10.0
                ):
                    state["t_detected"] = state["last_mode_t"]
                    state["ts_detected"] = state["last_mode_ts"]
                    mode_detected_event.set()
                else:
                    state["t_detected"] = None
                    state["ts_detected"] = None
                    mode_detected_event.clear()

            print(f"[{ts0_fo}] Menunggu deteksi offline (>= 30 detik) dan perpindahan ke ESPNOW...")
            wait_for_target_mode()
            tunggu_pengamatan()

            with lock:
                t1_fo = state["t_detected"]
                ts1_fo = state["ts_detected"]
                akt_fo = "; ".join(state["actuator_events"]) if state["actuator_events"] else "Tidak ada (Aman)"
                state["target_mode"] = None

            if t1_fo < t0_fo:
                print("[PERINGATAN] Mode terdeteksi SEBELUM ENTER ditekan (durasi negatif, dicatat 0). Ulangi siklus ini.")
            dur_fo_ms = round(max(0.0, (t1_fo - t0_fo) * 1000), 3)
            dur_fo_s = round(dur_fo_ms / 1000, 3)

            row_fo = {
                "siklus": siklus,
                "kondisi_suhu": kondisi,
                "jenis_transisi": "Failover",
                "mode_awal": "MQTT",
                "mode_tujuan": "ESPNOW",
                "waktu_aksi": ts0_fo,
                "waktu_terdeteksi": ts1_fo,
                "durasi_transisi_ms": dur_fo_ms,
                "durasi_transisi_s": dur_fo_s,
                "aktivitas_aktuator": akt_fo,
            }
            writer.writerow(row_fo)
            f.flush()
            hasil.append(row_fo)
            print(f"[TERCATAT] Failover Siklus {siklus}: {dur_fo_ms} ms ({dur_fo_s} detik) | Aktuator: {akt_fo}")

            if siklus >= 4:
                print(f"\n[INSTRUKSI KONDISI AKTIF] {scenario_cfg['trigger_instr']}")

            input(f"\n[Siklus {siklus} - Failback] Tekan [ENTER] TEPAT saat Anda MENYALAKAN kembali Wi-Fi...")
            t0_fb = time.perf_counter()
            ts0_fb = now_str()

            with lock:
                state["target_mode"] = "MQTT"
                state["t_action"] = t0_fb
                state["actuator_events"] = []
                if (
                    state["last_mode"] == "MQTT"
                    and state["last_mode_t"] is not None
                    and (t0_fb - state["last_mode_t"]) <= 10.0
                ):
                    state["t_detected"] = state["last_mode_t"]
                    state["ts_detected"] = state["last_mode_ts"]
                    mode_detected_event.set()
                else:
                    state["t_detected"] = None
                    state["ts_detected"] = None
                    mode_detected_event.clear()

            print(f"[{ts0_fb}] Menunggu koneksi ulang MQTT & masa stabilisasi (15 detik)...")
            wait_for_target_mode()
            tunggu_pengamatan()

            with lock:
                t1_fb = state["t_detected"]
                ts1_fb = state["ts_detected"]
                akt_fb = "; ".join(state["actuator_events"]) if state["actuator_events"] else "Tidak ada (Aman)"
                state["target_mode"] = None

            if t1_fb < t0_fb:
                print("[PERINGATAN] Mode terdeteksi SEBELUM ENTER ditekan (durasi negatif, dicatat 0). Ulangi siklus ini.")
            dur_fb_ms = round(max(0.0, (t1_fb - t0_fb) * 1000), 3)
            dur_fb_s = round(dur_fb_ms / 1000, 3)

            row_fb = {
                "siklus": siklus,
                "kondisi_suhu": kondisi,
                "jenis_transisi": "Failback",
                "mode_awal": "ESPNOW",
                "mode_tujuan": "MQTT",
                "waktu_aksi": ts0_fb,
                "waktu_terdeteksi": ts1_fb,
                "durasi_transisi_ms": dur_fb_ms,
                "durasi_transisi_s": dur_fb_s,
                "aktivitas_aktuator": akt_fb,
            }
            writer.writerow(row_fb)
            f.flush()
            hasil.append(row_fb)
            print(f"[TERCATAT] Failback Siklus {siklus}: {dur_fb_ms} ms ({dur_fb_s} detik) | Aktuator: {akt_fb}")

            if siklus >= 4:
                print(f"\n[PEMULIHAN KONDISI] {scenario_cfg['clear_instr']}")

    print("\n================ RINGKASAN PENGUJIAN TRANSISI (N=5 SIKLUS) ================")
    for jenis in ("Failover", "Failback"):
        sub = [r["durasi_transisi_s"] for r in hasil if r["jenis_transisi"] == jenis]
        print(
            f"{jenis:<10} | N={len(sub)} | Rata-rata={sum(sub)/len(sub):.3f} s | "
            f"Min={min(sub):.3f} s | Max={max(sub):.3f} s"
        )
    print(f"File CSV tersimpan di: {output_csv}")
    stop_event.set()


if __name__ == "__main__":
    sid, scfg = pilih_skenario()
    out_file = f"skenario{sid}_transisi_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"
    active_ports = pilih_port_com()

    for name, port in active_ports.items():
        t = threading.Thread(target=read_serial_port, args=(name, port), daemon=True)
        t.start()

    time.sleep(2.0)
    with lock:
        rx_trigger = state["rx_lines"]["TRIGGER"]
    if rx_trigger == 0:
        print("\n[PERINGATAN] Belum ada data serial masuk dari TRIGGER dalam 2 detik pertama.")
        print("             Jika ESP32 tertahan setelah kabel dicolok, tekan tombol EN/RST 1x pada board TRIGGER.\n")

    try:
        jalankan_pengujian_transisi(scfg, out_file)
    except KeyboardInterrupt:
        print(f"\n[DIHENTIKAN] Pengujian dihentikan oleh pengguna. Data tersimpan di: {out_file}")
        stop_event.set()
        os._exit(0)
