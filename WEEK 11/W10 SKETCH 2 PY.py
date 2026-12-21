"""Week 10 Modbus RTU master: text status display + servo control buttons + CSV log."""
import csv
import struct
import time
from datetime import datetime

import matplotlib.pyplot as plt
import serial
from matplotlib.animation import FuncAnimation
from matplotlib.widgets import Button, TextBox


# ---- minimal Modbus RTU master on pyserial (FC3 read, FC6 write) ----
def crc16(data):
    """Modbus CRC-16, returned low byte first."""
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc.to_bytes(2, "little")


class ModbusMaster:
    def _init_(self, port, slave, baud, timeout=0.3):
        self.ser = serial.Serial(port, baud, timeout=0)   # non-blocking reads
        self.slave = slave
        self.timeout = timeout

    def _transact(self, pdu, n_reply):
        frame = bytes([self.slave]) + pdu
        frame += crc16(frame)
        self.ser.reset_input_buffer()
        self.ser.write(frame)
        buf = b""
        end = time.monotonic() + self.timeout
        while len(buf) < n_reply and time.monotonic() < end:
            waiting = self.ser.in_waiting
            if waiting:
                buf += self.ser.read(waiting)
                if len(buf) >= 5 and buf[1] & 0x80:      # exception reply
                    raise IOError(f"Modbus exception code {buf[2]}")
            else:
                time.sleep(0.002)
        if len(buf) < n_reply:
            raise IOError(f"No answer ({len(buf)} of {n_reply} bytes)")
        reply = buf[:n_reply]
        if crc16(reply[:-2]) != reply[-2:]:
            raise IOError("CRC error in reply")
        return reply

    def read_registers(self, address, count):            # FC3
        reply = self._transact(struct.pack(">BHH", 3, address, count), 5 + 2 * count)
        return list(struct.unpack(f">{count}H", reply[3:3 + 2 * count]))

    def write_register(self, address, value):             # FC6
        self._transact(struct.pack(">BHH", 6, address, int(value)), 8)

    def wait_until_ready(self, tries=20):
        """The Uno reboots when the port opens; poll until it answers."""
        t0 = time.monotonic()
        for _ in range(tries):
            try:
                self.read_registers(13, 1)
                return time.monotonic() - t0
            except IOError:
                time.sleep(0.25)
        raise SystemExit("No answer: check Sketch 2 is uploaded, the port, and the baud rate.")

    def close(self):
        self.ser.close()
# ----------------------------------------------------------------------

PORT = "/dev/cu.usbmodem101"     # check Arduino IDE > Tools > Port
SLAVE_ID = 1
BAUD = 9600
POLL_MS = 300                      # how often the display refreshes
R_MODE, R_CMD, R_THRESH = 10, 11, 12

uno = ModbusMaster(PORT, SLAVE_ID, BAUD)
print(f"Opened {PORT}, waiting for the Uno to reboot...")
print(f"Uno answered after {uno.wait_until_ready():.1f} s")


def s16(v):
    return v - 65536 if v > 32767 else v


state = {"errors": 0, "polls": 0, "last_cmd": "-"}


def send(reg, value, label):
    """FC6 write with 3 tries, so one noisy frame doesn't lose a command."""
    err = None
    for _ in range(3):
        try:
            uno.write_register(reg, value)
            state["last_cmd"] = f"{label}  (sent OK)"
            print("Command:", label, "OK")
            return
        except (OSError, ValueError) as e:
            err = e
            time.sleep(0.05)
    state["last_cmd"] = f"{label}  FAILED: {err}"
    print("Command:", label, "FAILED:", err)


t0 = time.time()
stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
log_file = open(f"modbus_log_{stamp}.csv", "w", newline="")
log = csv.writer(log_file)
log.writerow(["t_s", "limit", "dist_cm", "amp", "ax_g", "ay_g", "az_g",
              "servo_open", "mode", "cmd", "thresh_cm", "rtt_ms", "errors"])

# ---- window: rows of LABEL : VALUE, then buttons ----
fig = plt.figure(figsize=(8, 6.2))
fig.canvas.manager.set_window_title("MCTA3203 Week 10 - Modbus RTU status")
fig.text(0.06, 0.93, "Modbus RTU status (Uno slave 1)", fontsize=16, weight="bold")
ROWS = ["LIMIT SWITCH", "LUNA DISTANCE", "LUNA SIGNAL", "TILT X / Y / Z",
        "SERVO", "MODE", "MANUAL CMD", "THRESHOLD", "LINK", "LAST COMMAND"]
val = {}
for i, name in enumerate(ROWS):
    y = 0.84 - i * 0.063
    fig.text(0.06, y, f"{name:<14}:", family="monospace", fontsize=13)
    val[name] = fig.text(0.40, y, "...", family="monospace", fontsize=13, weight="bold")


def button(rect, label, fn):
    b = Button(fig.add_axes(rect), label)
    b.on_clicked(lambda _event: fn())
    return b


widgets = [
    button([0.06, 0.07, 0.16, 0.08], "AUTO", lambda: send(R_MODE, 0, "AUTO")),
    button([0.24, 0.07, 0.16, 0.08], "MANUAL", lambda: send(R_MODE, 1, "MANUAL")),
    button([0.42, 0.07, 0.16, 0.08], "SERVO 90°", lambda: send(R_CMD, 1, "SERVO 90°")),
    button([0.60, 0.07, 0.16, 0.08], "SERVO 0°", lambda: send(R_CMD, 0, "SERVO 0°")),
]
tb = TextBox(fig.add_axes([0.80, 0.07, 0.12, 0.08]), "", initial="30")
fig.text(0.80, 0.16, "Threshold cm", fontsize=9)
tb.on_submit(lambda txt: send(R_THRESH, int(txt), f"THRESHOLD {txt} cm")
             if txt.strip().isdigit() else None)
widgets.append(tb)


def show(name, text, colour="black"):
    val[name].set_text(text)
    val[name].set_color(colour)


def update(_frame):
    t_req = time.perf_counter()
    try:
        r = uno.read_registers(0, 15)
    except (OSError, ValueError) as e:
        state["errors"] += 1
        show("LINK", f"NO REPLY ({state['errors']} errors)", "red")
        show("LAST COMMAND", state["last_cmd"])
        return
    rtt = (time.perf_counter() - t_req) * 1000
    state["polls"] += 1
    acc = [s16(v) / 16384 for v in r[3:6]]
    luna_ok = bool(r[14] & 2)

    show("LIMIT SWITCH", "PRESSED" if r[0] else "RELEASED", "red" if r[0] else "black")
    show("LUNA DISTANCE", f"{r[1]} cm" if luna_ok else f"{r[1]} cm (unreliable)",
         "black" if luna_ok else "orange")
    show("LUNA SIGNAL", f"{r[2]}")
    show("TILT X / Y / Z", f"{acc[0]:+.2f}  {acc[1]:+.2f}  {acc[2]:+.2f} g")
    show("SERVO", "90° (open)" if r[9] else "0° (closed)", "green" if r[9] else "black")
    show("MODE", "MANUAL" if r[10] else "AUTO")
    show("MANUAL CMD", "90°" if r[11] else "0°")
    show("THRESHOLD", f"{r[12]} cm")
    show("LINK", f"OK  {rtt:.0f} ms  ({state['polls']} polls, {state['errors']} errors)", "green")
    show("LAST COMMAND", state["last_cmd"], "red" if "FAILED" in state["last_cmd"] else "black")

    log.writerow([f"{time.time() - t0:.3f}", r[0], r[1], r[2],
                  *[f"{v:.4f}" for v in acc], r[9], r[10], r[11], r[12],
                  f"{rtt:.1f}", state["errors"]])


def on_close(_event):
    send(R_CMD, 0, "SERVO 0°")
    send(R_MODE, 0, "AUTO")
    log_file.close()
    uno.close()
    print("Log saved:", log_file.name)


fig.canvas.mpl_connect("close_event", on_close)
ani = FuncAnimation(fig, update, interval=POLL_MS, cache_frame_data=False)
plt.show()