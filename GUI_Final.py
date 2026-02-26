import tkinter as tk
from tkinter import ttk
import paho.mqtt.client as mqtt
import time

# ================= GLOBAL =================
client = None
connected = False
channel_widgets = []
master_mode = True

# ================= ROOT =================
root = tk.Tk()
root.title("Scalable Haptic Metronome")
root.geometry("1600x900")
root.configure(bg="#111111")

root.columnconfigure(0, weight=1)
root.rowconfigure(1, weight=1)

# ================= LOG =================
def log(msg):
    log_box.insert(tk.END, msg + "\n")
    log_box.see(tk.END)

def log_event(tag, msg):
    log(f"[{tag}] {msg}")

# ================= MQTT =================
def connect_mqtt():
    global client, connected
    try:
        client = mqtt.Client()
        client.connect(broker_entry.get(), int(port_entry.get()), 60)
        client.loop_start()
        connected = True
        status_label.config(text="Connected", fg="#00ff66")
        log_event("MQTT", "Connected")
    except Exception as e:
        log_event("ERROR", str(e))

def disconnect_mqtt():
    global client, connected
    if client:
        client.loop_stop()
        client.disconnect()
    connected = False
    status_label.config(text="Disconnected", fg="#ff3333")
    log_event("MQTT", "Disconnected")

def publish(topic, value):
    if connected:
        client.publish(topic, value)
        log_event("MQTT", f"{topic} → {value}")

# ================= CONTROL =================

def scheduled_start():
    if not connected:
        log_event("WARNING", "Not connected")
        return

    future_time = int(time.perf_counter() * 1000) + 3000
    publish("haptic/start_at", future_time)
    log_event("CONTROL", "Scheduled START (3s)")

    # future_time = int(time.perf_counter() * 1000) + 3000
    # publish("haptic/start_at", future_time)
    # log_event("CONTROL", f"Scheduled START at {future_time}")

def toggle_master():
    global master_mode
    master_mode = not master_mode
    if master_mode:
        publish("haptic/use_master", 1)
        master_button.config(text="MASTER ON", bg="#00cc66")
    else:
        publish("haptic/use_master", 0)
        master_button.config(text="MASTER OFF", bg="#cc3333")


# ================= UPDATE FUNCTIONS =================

def auto_sync():
    if connected:
        publish("haptic/sync", 1)
    root.after(10000, auto_sync)


def metron_start():
    if not connected:
        log_event("WARNING", "Not connected")
        return

    publish("haptic/use_master", 0)

    base_bpm = 40
    step = 20

    for ch in range(1, 12):
        bpm_value = base_bpm + (ch - 1) * step
        publish(f"haptic/channel{ch}_bpm", bpm_value)
        publish(f"haptic/channel{ch}_intensity", 255)

    log_event("CONTROL", "Metron Spread Started")


def sequential_stop():
    if not connected:
        log_event("WARNING", "Not connected")
        return

    channels = list(range(1, 12))

    def stop_next():
        if not channels:
            log_event("CONTROL", "Sequential stop complete")
            return

        ch = channels.pop(0)

        publish(f"haptic/channel{ch}_bpm", 0)
        publish(f"haptic/channel{ch}_intensity", 0)

        log_event("CONTROL", f"Stopped channel {ch}")

        root.after(1000, stop_next)

    stop_next()







def update_bpm(channel, value):
    publish(f"haptic/channel{channel}_bpm", int(float(value)))

def update_intensity(channel, value):
    publish(f"haptic/channel{channel}_intensity", int(float(value)))

def update_pulse_duration(value):
    publish("haptic/pulse_duration", int(float(value)))


# ================= PRESET UPDATE FUNCTIONS =================


def preset_clock():
    publish("haptic/use_master", 1)
    publish("haptic/master_bpm", 60)
    publish("haptic/master_intensity", 180)
    publish("haptic/pulse_duration", 80)
    log_event("PRESET", "Clock Mode")

def preset_heartbeat():
    publish("haptic/use_master", 1)
    publish("haptic/master_bpm", 72)
    publish("haptic/master_intensity", 240)
    publish("haptic/pulse_duration", 150)
    log_event("PRESET", "Heartbeat Mode")

def preset_heavy():
    publish("haptic/use_master", 1)
    publish("haptic/master_bpm", 100)
    publish("haptic/master_intensity", 255)
    publish("haptic/pulse_duration", 200)
    log_event("PRESET", "Heavy Mode")

def preset_rehearsal():
    publish("haptic/use_master", 1)
    publish("haptic/master_bpm", 80)
    publish("haptic/master_intensity", 120)
    publish("haptic/pulse_duration", 70)
    log_event("PRESET", "Rehearsal Mode")






# ================= TOP BAR =================
top_frame = tk.Frame(root, bg="#111111")
top_frame.grid(row=0, column=0, sticky="ew")

tk.Label(top_frame, text="Broker:", fg="white", bg="#111111").pack(side="left")
broker_entry = tk.Entry(top_frame, width=15)
broker_entry.insert(0, "192.168.1.210")
broker_entry.pack(side="left")

tk.Label(top_frame, text="Port:", fg="white", bg="#111111").pack(side="left")
port_entry = tk.Entry(top_frame, width=6)
port_entry.insert(0, "1883")
port_entry.pack(side="left")

tk.Button(top_frame, text="CONNECT",
          bg="#00cc00", fg="black",
          command=connect_mqtt).pack(side="left", padx=5)

tk.Button(top_frame, text="DISCONNECT",
          bg="#cc0000", fg="black",
          command=disconnect_mqtt).pack(side="left", padx=5)

status_label = tk.Label(top_frame,
                        text="Disconnected",
                        fg="#ff3333",
                        bg="#111111")
status_label.pack(side="left", padx=10)

tk.Label(top_frame, text="Channels:", fg="white", bg="#111111").pack(side="left")
channel_entry = tk.Entry(top_frame, width=5)
channel_entry.insert(0, "10")
channel_entry.pack(side="left")

# ================= CHANNEL AREA =================
channel_container = tk.Frame(root, bg="#111111")
channel_container.grid(row=1, column=0, sticky="nsew")

canvas = tk.Canvas(channel_container, bg="#111111", highlightthickness=0)
scrollbar = ttk.Scrollbar(channel_container, orient="vertical", command=canvas.yview)
channel_frame = tk.Frame(canvas, bg="#111111")

def _on_mousewheel(event):
    canvas.yview_scroll(int(-1 * (event.delta / 120)), "units")

canvas.bind("<Enter>", lambda e: canvas.bind("<MouseWheel>", _on_mousewheel))
canvas.bind("<Leave>", lambda e: canvas.unbind("<MouseWheel>"))

channel_frame.bind("<Configure>",
                   lambda e: canvas.configure(scrollregion=canvas.bbox("all")))

canvas.create_window((0, 0), window=channel_frame, anchor="nw")
canvas.configure(yscrollcommand=scrollbar.set)

canvas.pack(side="left", fill="both", expand=True)
scrollbar.pack(side="right", fill="y")

# ================= MASTER CONTROLLER =================
master_frame = tk.Frame(channel_frame, bg="#222222", bd=3)
master_frame.grid(row=0, column=0, columnspan=6, sticky="ew", pady=15)

tk.Label(master_frame,
         text="MASTER CONTROLLER",
         fg="#00ffff",
         bg="#222222",
         font=("Helvetica",14,"bold")).pack(pady=5)

master_button = tk.Button(master_frame,
                          text="MASTER ON",
                          bg="#00cc66",
                          fg="black",
                          font=("Helvetica",11,"bold"),
                          command=toggle_master)
master_button.pack(pady=5)

tk.Label(master_frame, text="Master BPM",
         fg="white", bg="#222222").pack()

tk.Scale(master_frame,
         from_=1, to=240,
         resolution=1,
         orient="horizontal",
         length=600,
         bg="#333333",
         fg="white",
         command=lambda v: publish("haptic/master_bpm", int(float(v)))
         ).pack(padx=30)

tk.Label(master_frame, text="Master Intensity",
         fg="white", bg="#222222").pack()

master_intensity_slider = tk.Scale(master_frame,
                                   from_=0, to=255,
                                   resolution=1,
                                   orient="horizontal",
                                   length=600,
                                   bg="#333333",
                                   fg="white",
                                   command=lambda v: publish("haptic/master_intensity",
                                                             int(float(v))))
master_intensity_slider.set(255)
master_intensity_slider.pack(padx=30)

# ===== NEW PULSE DURATION SLIDER =====
tk.Label(master_frame,
         text="Pulse Duration (ms)",
         fg="white",
         bg="#222222").pack()

pulse_slider = tk.Scale(master_frame,
                        from_=20, to=300,
                        resolution=1,
                        orient="horizontal",
                        length=600,
                        bg="#333333",
                        fg="white",
                        command=update_pulse_duration)

pulse_slider.set(120)
pulse_slider.pack(padx=30, pady=(0,10))

# ================= CONTROL BAR =================
control_bar = tk.Frame(root, bg="#111111")
control_bar.grid(row=2, column=0, pady=10)

def round_button(parent, text, color, command):
    c = tk.Canvas(parent, width=80, height=80,
                  bg="#111111", highlightthickness=0)
    c.create_oval(8, 8, 72, 72, fill=color, outline="")
    c.create_text(40, 40, text=text,
                  fill="white",
                  font=("Helvetica", 10, "bold"))
    c.bind("<Button-1>", lambda e: command())
    c.pack(side="left", padx=20)

round_button(control_bar, "START", "#00cc44", scheduled_start)
round_button(control_bar, "STOP", "#cc0000",
             lambda: publish("haptic/stop", 1))


round_button(control_bar, "CLOCK", "#3399ff", preset_clock)
round_button(control_bar, "HEART", "#ff3366", preset_heartbeat)
round_button(control_bar, "HEAVY", "#ff8800", preset_heavy)
round_button(control_bar, "SOFT", "#66ccff", preset_rehearsal)



round_button(control_bar, "METRON", "#ffaa00", metron_start)
round_button(control_bar, "SEQ STOP", "#ff4444", sequential_stop)


# ================= LOG =================
log_frame = tk.Frame(root, bg="#000000")
log_frame.grid(row=3, column=0, sticky="ew")

log_box = tk.Text(log_frame,
                  height=8,
                  bg="#000000",
                  fg="#00ff00")
log_box.pack(fill="both", expand=True)

# ================= CHANNEL BUILD =================
def build_channels():
    for w in channel_widgets:
        w.destroy()
    channel_widgets.clear()

    num = int(channel_entry.get())
    columns = 4

    for col in range(columns):
        channel_frame.columnconfigure(col, weight=1)

    for i in range(1, num + 1):
        row = (i - 1) // columns + 1
        col = (i - 1) % columns

        frame = tk.Frame(channel_frame,
                         bg="#1a1a1a",
                         bd=2)
        frame.grid(row=row, column=col,
                   sticky="nsew",
                   padx=10, pady=10)

        channel_widgets.append(frame)

        tk.Label(frame,
                 text=f"CHANNEL {i}",
                 fg="#ffcc00",
                 bg="#1a1a1a",
                 font=("Helvetica",12,"bold")).pack(pady=5)

        tk.Label(frame, text="BPM",
                 fg="white", bg="#1a1a1a").pack()

        tk.Scale(frame,
                 from_=1, to=240,
                 resolution=1,
                 orient="horizontal",
                 length=300,
                 bg="#333333",
                 fg="white",
                 command=lambda v, ch=i: update_bpm(ch, v)
                 ).pack(fill="x", padx=10)

        tk.Label(frame, text="Intensity",
                 fg="white", bg="#1a1a1a").pack()

        slider = tk.Scale(frame,
                          from_=0, to=255,
                          resolution=1,
                          orient="horizontal",
                          length=300,
                          bg="#333333",
                          fg="white",
                          command=lambda v, ch=i: update_intensity(ch, v))
        slider.set(255)
        slider.pack(fill="x", padx=10)

tk.Button(top_frame, text="Create",
          bg="#ffaa00",
          command=build_channels).pack(side="left", padx=5)

build_channels()
auto_sync()
root.mainloop()