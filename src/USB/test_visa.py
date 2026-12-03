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

#-------------------------------------------------------------------------------
# SCPI COMMAND TESTS
#-------------------------------------------------------------------------------
trigger = 3.3
while (trigger < -3.3 or trigger > 3.3):
    trigger = input("Trigger level: ")
    if (trigger>3.3):
        print("Input a value between the waveform range")

inst.write("RUN")                      # no response expected, so use write()
time.sleep(0.3)                        # give core 1 time to start capturing
print("ACQ:STAT? ->", inst.query("ACQ:STAT?"))
print("MEAS:FREQ? ->", inst.query("MEAS:FREQ?"))
print("MEAS:VOLT:AVER? ->", inst.query("MEAS:VOLT:AVER?"))

inst.write("STOP")
time.sleep(0.1)
print("ACQ:STAT? ->", inst.query("ACQ:STAT?"))

print("SYST:ERR? ->", inst.query("SYST:ERR?"))

#-------------------------------------------------------------------------------
# WAVEFORM PLOT
#-------------------------------------------------------------------------------
dt = float(inst.query("WAV:XINC?"))    # seconds per sample
dv = float(inst.query("WAV:YINC?"))    # volts per ADC count

inst.write("SING")                     # one single-shot capture
for _ in range(40):                    # wait up to ~2 s for DONE
    if inst.query("ACQ:STAT?").strip() == "DONE":
        break
    time.sleep(0.05)
else:
    print("Timed out waiting for DONE")

# Binary data can contain the byte 0x0A ('\n'), so the read termination
# character is turned off for this read. The USBTMC end-of-message bit ends it.
inst.read_termination = None
try:
    counts = inst.query_binary_values("WAV:DATA?", datatype="h",
                                      is_big_endian=False, container=np.array)
finally:
    inst.read_termination = "\n"

if counts.size == 0:
    print("No waveform available. SYST:ERR? ->", inst.query("SYST:ERR?"))
else:
    t_ms = np.arange(counts.size) * dt * 1e3
    volts = counts * dv
    print(f"{counts.size} samples, {t_ms[-1]:.2f} ms span, "
          f"min {volts.min():.3f} V, max {volts.max():.3f} V")

    #adjusts trigger position 
    volts_trigger = []
    trigger_t_ms = []
    trigger_found = False
    i=0
    for v in volts:
        if v > trigger and not trigger_found:
            trigger_found= True
        elif trigger_found:
            # save to list 
            volts_trigger.append(v)
            trigger_t_ms.append(t_ms[i])
        i+=1
        
    plt.plot(trigger_t_ms, volts_trigger) #triggered waveform
    plt.plot(trigger_t_ms, trigger, label="trigger level", linestyle="--") #flat trigger line
    plt.xlabel("Time (ms)")
    plt.ylabel("Voltage (V)")
    plt.title("Captured waveform")
    plt.grid(True)
    plt.show()                         

inst.close() #LAST step 
