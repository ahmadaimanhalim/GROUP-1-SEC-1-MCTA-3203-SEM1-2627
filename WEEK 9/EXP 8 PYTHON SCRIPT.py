import csv
import queue
import threading
import time
import tkinter as tk

import matplotlib.pyplot as plt
import serial

PORT = '/dev/cu.ESP32-DHT22'
ser = serial.Serial(PORT, 115200, timeout=1)

temperatures = []
humidities = []
times = []
events = []
data_queue = queue.Queue()
running = True
t0 = time.time()

def read_temperature():
    while running:
        try:
            data = ser.readline().decode('utf-8', errors='ignore').strip()
            if not data:
                continue
            t = round(time.time() - t0, 2)
            if data.startswith('OK FAN') or data.startswith('#OK FAN'):
                data_queue.put(('reply', t, data.lstrip('#')))
                continue
            parts = data.split(',')
            temp = float(parts[0])
            hum = float(parts[1]) if len(parts) > 1 else float('nan')
            temperatures.append(temp)
            humidities.append(hum)
            times.append(t)
            data_queue.put(('temp', t, (temp, hum)))
        except ValueError:
            pass
        except Exception:
            break

def send_command(cmd):
    if running and ser.is_open:
        try:
            ser.write((cmd + "\n").encode('utf-8'))
            t = round(time.time() - t0, 2)
            events.append((t, 'SENT ' + cmd))
            status_label.config(text=f"Fan Status: {cmd[4:]} (waiting for reply)", fg="orange")
            print(f">> Command sent: {cmd}")
        except Exception as e:
            print(f"Failed to send command: {e}")


def on_close():
    global running
    running = False
    try:
        if ser.is_open:
            ser.close()
    except Exception:
        pass
    root.destroy()


def update_gui():
    while not data_queue.empty():
        kind, t, value = data_queue.get()
        if kind == 'temp':
            temp, hum = value
            temp_label.config(text=f"{temp:.1f} °C")
            hum_label.config(text=f"Humidity: {hum:.1f} %" if hum == hum else "Humidity: not sent by sketch")
            time_label.config(text=f"Elapsed Time: {t:.0f} s   Readings: {len(temperatures)}")
            print(f"Time: {t:.1f}s | Temperature: {temp} °C | Humidity: {hum} %")
        else:
            events.append((t, 'REPLY ' + value))
            on = value.endswith('ON')
            status_label.config(text=f"Fan Status: {'ON' if on else 'OFF'} (confirmed)",
                                fg="green" if on else "red")
            print(f"<< Board replied: {value}")
    if running:
        root.after(200, update_gui)

thread = threading.Thread(target=read_temperature, daemon=True)
thread.start()

root = tk.Tk()
root.title("ESP32 Bluetooth Temperature Monitor")
root.geometry("380x300")
root.resizable(False, False)

tk.Label(root, text="Live DHT22 Temperature", font=("Arial", 12)).pack(pady=(15, 0))
temp_label = tk.Label(root, text="--.- °C", font=("Arial", 32, "bold"), fg="#1f77b4")
temp_label.pack(pady=5)

hum_label = tk.Label(root, text="Humidity: --.- %", font=("Arial", 13), fg="#2ca02c")
hum_label.pack()

time_label = tk.Label(root, text="Elapsed Time: 0 s", font=("Arial", 10), fg="gray")
time_label.pack()

status_label = tk.Label(root, text="Fan Status: OFF", font=("Arial", 11, "bold"), fg="red")
status_label.pack(pady=(8, 12))

btn_frame = tk.Frame(root)
btn_frame.pack(pady=5)

tk.Button(
    btn_frame, text="FAN ON", width=12, height=2, bg="#28a745", fg="white",
    font=("Arial", 10, "bold"), command=lambda: send_command("FAN ON")
).pack(side=tk.LEFT, padx=8)

tk.Button(
    btn_frame, text="FAN OFF", width=12, height=2, bg="#dc3545", fg="white",
    font=("Arial", 10, "bold"), command=lambda: send_command("FAN OFF")
).pack(side=tk.LEFT, padx=8)

tk.Button(
    root, text="Stop & Plot Graph", width=27, height=1,
    font=("Arial", 10), command=on_close
).pack(pady=(12, 10))

root.protocol("WM_DELETE_WINDOW", on_close)
root.after(200, update_gui)
root.mainloop()

thread.join(timeout=1.5)
if temperatures:
    stamp = time.strftime('%Y%m%d_%H%M%S')
    with open(f'temperature_log_{stamp}.csv', 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['time_s', 'temperature_C', 'humidity_pct'])
        w.writerows(zip(times, temperatures, humidities))
    with open(f'command_log_{stamp}.csv', 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['time_s', 'event'])
        w.writerows(events)
    print(f"Saved temperature_log_{stamp}.csv and command_log_{stamp}.csv")

    fig, (ax1, ax2) = plt.subplots(2, 1, sharex=True, figsize=(8, 6))
    ax1.plot(times, temperatures, marker='o', color='tab:red')
    ax2.plot(times, humidities, marker='o', color='tab:green')
    for t, e in events:                              # mark when each command was sent
        if e.startswith('SENT'):
            for ax in (ax1, ax2):
                ax.axvline(t, color='gray', linestyle=':', linewidth=1)
            ax1.text(t, max(temperatures), e[5:], rotation=90, va='top', ha='right', fontsize=8)
    ax1.set_title('Temperature and Humidity Monitoring (ESP32 + DHT22)')
    ax1.set_ylabel('Temperature (°C)')
    ax2.set_ylabel('Humidity (%)')
    ax2.set_xlabel('Time (s)')
    ax1.grid(True)
    ax2.grid(True)
    fig.tight_layout()
    plt.savefig(f'temperature_plot_{stamp}.png', dpi=200)
    plt.show()
else:
    print("No temperature data recorded.")