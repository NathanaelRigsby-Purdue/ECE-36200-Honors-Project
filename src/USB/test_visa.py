#pip install pyvisa pyvisa-py pyusb libusb-package numpy matplotlib

import time
import numpy as np
import matplotlib.pyplot as plt
import pyvisa

# 1. Resource manager: '@py' selects the pure-Python backend (no NI-VISA needed)
rm = pyvisa.ResourceManager('@py')

# 2. List connected instruments
resources = rm.list_resources()
print(resources)

# 3. Find our board (VID 0xCAFE = 51966 in decimal)
usb = None
for r in resources:
    if r.startswith("USB") and ("51966" in r or "0XCAFE" in r.upper()):
        usb = r
        break
if usb is None:
    raise SystemExit("No 0xCAFE device found")

# 4. Open it and configure the session
inst = rm.open_resource(usb)
inst.timeout = 5000
inst.read_termination = "\n"
inst.write_termination = "\n"

print("*IDN? ->", inst.query("*IDN?"))
mode = inst.query("MODE?").strip()
print("Pico Mode ->", mode)

if mode == "ANA":
    # --------------------------------------------------------------------------
    # RUN SCPI TESTS + CAPTURE ANALOG
    # --------------------------------------------------------------------------
    inst.write("RUN")
    time.sleep(0.3)
    # The test results are collected here and printed after the trigger prompt.
    log = []


    def note(msg):
        log.append(msg)


    def flush_log():
        for line in log:
            print(line)
        log.clear()


    #-------------------------------------------------------------------------------
    # SCPI COMMAND TESTS (silent: results go into 'log')
    #-------------------------------------------------------------------------------
    inst.write("RUN") # no response expected, so use write()
    time.sleep(0.3) # give core 1 time to start capturing
    note("ACQ:STAT? -> " + inst.query("ACQ:STAT?"))
    note("MEAS:FREQ? -> " + inst.query("MEAS:FREQ?"))
    note("MEAS:VOLT:AVER? -> " + inst.query("MEAS:VOLT:AVER?"))

    inst.write("STOP")
    time.sleep(0.1)
    note("ACQ:STAT? -> " + inst.query("ACQ:STAT?"))
    note("SYST:ERR? -> " + inst.query("SYST:ERR?"))

    #-------------------------------------------------------------------------------
    # CAPTURE ANALOG 
    #-------------------------------------------------------------------------------
    dt = float(inst.query("WAV:XINC?"))    # seconds per sample
    dv = float(inst.query("WAV:YINC?"))    # volts per ADC count

    inst.write("SING")                     # one single-shot capture
    for _ in range(40):                    # wait up to ~2 s for DONE
        if inst.query("ACQ:STAT?").strip() == "DONE":
            break
        time.sleep(0.05)
    else:
        note("Timed out waiting for DONE")

    # Binary data can contain the byte 0x0A ('\n'), so the read termination
    # character is turned off for this read. The USBTMC end-of-message bit ends it.
    inst.read_termination = None
    try:
        counts = inst.query_binary_values("WAV:DATA?", datatype="h",
                                        is_big_endian=False, container=np.array)
    finally:
        inst.read_termination = "\n"

    if counts.size == 0:
        flush_log()
        print("No waveform available. SYST:ERR? ->", inst.query("SYST:ERR?"))
        inst.close()
        raise SystemExit

    t_ms = np.arange(counts.size) * dt * 1e3
    volts = counts * dv
    vmin, vmax = volts.min(), volts.max()
    note(f"{counts.size} samples, {t_ms[-1]:.2f} ms span, "
        f"min {vmin:.3f} V, max {vmax:.3f} V")

    #-------------------------------------------------------------------------------
    # TRIGGER PROMPT FIRST, THEN THE REPORT, THEN THE PLOT
    #-------------------------------------------------------------------------------
    first_entry = True
    try:
        while True: # keep asking until a usable level is entered
            s = input(f"Trigger level ({vmin:.3f} to {vmax:.3f} V): ").strip()

            if first_entry: # print the held-back results once, after the first answer
                flush_log()
                first_entry = False

            try:
                trigger = float(s)
            except ValueError:
                print("Enter a number")
                continue

            # A rising edge needs a sample below the level AND one at/above it
            if not (vmin < trigger <= vmax):
                print(f"Level must be above {vmin:.3f} V and at most {vmax:.3f} V")
                continue

            above = volts >= trigger
            cross = np.flatnonzero(~above[:-1] & above[1:]) + 1   # first sample at/above
            if cross.size == 0:
                print("Signal never rises through that level in this capture")
                continue

            break # valid level: leave the loop
    except KeyboardInterrupt: # Ctrl+C quits cleanly
        inst.close()
        raise SystemExit("Cancelled")

    start = cross[0]
    trig_volts = volts[start:]
    trig_t_ms = t_ms[start:] - t_ms[start]  # trigger point at t = 0

    plt.plot(trig_t_ms, trig_volts)
    plt.axhline(y=trigger, color='b', linestyle='--', linewidth=2, label='trigger')
    plt.xlabel("Time (ms)")
    plt.ylabel("Voltage (V)")
    plt.title(f"Rising-edge trigger at {trigger:.3f} V")
    plt.grid(True)
    plt.legend()
    plt.show()                             # blocks until you close the window

#-------------------------------------------------------------------------------
# CAPTURE DIGITAL  
#-------------------------------------------------------------------------------
elif mode == "DIG":
    # --------------------------------------------------------------------------
    # CAPTURE DIGITAL
    # --------------------------------------------------------------------------
    inst.read_termination = None
    try:
        raw_words = inst.query_binary_values("DIG:DATA?", datatype='I',
                                             is_big_endian=False, container=np.array)
    finally:
        inst.read_termination = "\n"

    if raw_words.size == 0:
        print("No digital waveform available. SYST:ERR? ->", inst.query("SYST:ERR?"))
        inst.close()
        raise SystemExit

    # Unpack 8 nibbles (4-bit samples) per 32-bit word
    shifts = np.arange(28, -1, -4, dtype=np.uint32)
    samples = ((raw_words[:, None] >> shifts) & 0x0F).flatten()

    ch0 = (samples >> 0) & 1
    ch1 = (samples >> 1) & 1
    ch2 = (samples >> 2) & 1
    ch3 = (samples >> 3) & 1

    fig, axes = plt.subplots(4, 1, sharex=True)
    for i, ch in enumerate([ch0, ch1, ch2, ch3]):
        axes[i].step(np.arange(len(ch)), ch, where='post')
        axes[i].set_ylabel(f"CH{i}")
        axes[i].set_ylim(-0.2, 1.2)
    plt.show()

inst.close()