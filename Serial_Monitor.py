import serial
import threading
from collections import deque
import tkinter as tk
from tkinter import ttk
import matplotlib.pyplot as plt
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg

# ================= SERIAL =================
PORT = "COM3"
BAUD = 115200
ser = serial.Serial(PORT, BAUD, timeout=1)

# ================= DADOS =================
max_len = 300

t_data = deque(maxlen=max_len)
x_data = deque(maxlen=max_len)

last_ts = deque(maxlen=2)

freq_suavizada = 0.0
max_freq = 0.0
ALPHA = 0.05

# ================= THREAD SERIAL =================
def read_serial():
    global freq_suavizada, max_freq

    while True:
        try:
            if ser.in_waiting:
                line = ser.readline().decode(errors="ignore").strip()

                if line.startswith("D:"):
                    _, payload = line.split(":")
                    ts_str, x_str = payload.split(",")

                    ts = int(ts_str) / 1000.0
                    x = float(x_str)

                    t_data.append(ts)
                    x_data.append(x)

                    last_ts.append(ts)

                    if len(last_ts) == 2:
                        dt = last_ts[-1] - last_ts[-2]
                        if dt > 0:
                            freq_bruta = 1.0 / dt
                            freq_suavizada = (ALPHA * freq_bruta) + ((1 - ALPHA) * freq_suavizada)

                            if freq_suavizada > max_freq:
                                max_freq = freq_suavizada

        except:
            pass

threading.Thread(target=read_serial, daemon=True).start()

# ================= INTERFACE =================
root = tk.Tk()
root.title("Monitor Acelerômetro (Corrigido)")

stats_frame = ttk.Frame(root)
stats_frame.pack(pady=10)

freq_label = ttk.Label(stats_frame, text="Freq média: 0.00 Hz", font=("Arial", 12))
freq_label.pack(side=tk.LEFT, padx=10)

max_freq_label = ttk.Label(stats_frame, text="Freq máxima: 0.00 Hz",
                            font=("Arial", 12, "bold"), foreground="red")
max_freq_label.pack(side=tk.LEFT, padx=10)

# ================= PLOT =================
fig, ax = plt.subplots(figsize=(8, 4))
line, = ax.plot([], [], lw=2)

ax.set_title("Acelerômetro X (tempo relativo)")
ax.set_xlabel("Tempo (s)")
ax.set_ylabel("Accel X")
ax.grid(True)

canvas = FigureCanvasTkAgg(fig, master=root)
canvas.get_tk_widget().pack(fill=tk.BOTH, expand=True)

# ================= UPDATE LOOP =================
def update_plot():
    if len(t_data) > 2:

        # 🔥 CONVERSÃO PARA TEMPO RELATIVO (CORREÇÃO PRINCIPAL)
        t0 = t_data[0]
        t = [ti - t0 for ti in t_data]

        line.set_data(t, x_data)

        # janela deslizante estável
        ax.set_xlim(max(0, t[-1] - 5), t[-1] + 0.1)

        # escala Y fixa (evita "pulos estranhos")
        ax.set_ylim(-2, 2)

        freq_label.config(text=f"Freq média: {freq_suavizada:.2f} Hz")
        max_freq_label.config(text=f"Freq máxima: {max_freq:.2f} Hz")

    canvas.draw_idle()
    root.after(50, update_plot)

# ================= START =================
update_plot()
root.mainloop()