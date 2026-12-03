"""Connect to the scope over USBTMC, run SCPI checks, then plot a waveform.

pip install pyvisa pyvisa-py pyusb libusb-package numpy matplotlib
"""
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

    plt.plot(t_ms, volts)
    plt.xlabel("Time (ms)")
    plt.ylabel("Voltage (V)")
    plt.title("Captured waveform")
    plt.grid(True)
    plt.show()                         # blocks until you close the window

inst.close()

# import pyvisa

# # 1. Initialize the Resource Manager
# # entry pt to discover new instrument (ie sillyscope) over USB
# # automatically locates system's default VISA backend library (ie NI_VISA) or pure python-VISA 
# # '@py' selects pyVISA-py backend so it should not try to use NI_VISA
# rm = pyvisa.ResourceManager('@py')

# # 2. List all connected instrument addresses
# resources = rm.list_resources()
# print(resources)

# # 3. Open a connection to a specific instrument and query its ID (Set USB VID and PID)
# usb = None # if none exit 
# for r in resources:
#     if (r.startswith("USB") and "51966" in r or "0XCAFE" in r.upper()): #hex and decimal  
#         usb = r
# if usb is None:
#     raise SystemExit("No 0XCAFE device found")

# # 4. open instrument 
# # returns an instrument object representing that connected device
# # allows us to talk to the board over USB using SCPI commands 
# inst = rm.open_resource(usb) 

# print(inst.query("*IDN?"))  # Ask the instrument to identify itself

# #-------------------------------------------------------------------------------
# # CALL NEW COMMNANDS MADE W SCPI HERE 
# #-------------------------------------------------------------------------------
# import time
# print(inst.query("*IDN?"))
# inst.write("RUN");  time.sleep(0.3)
# print(inst.query("ACQ:STAT?"))
# print(inst.query("MEAS:FREQ?"), inst.query("MEAS:VOLT:AVER?"))
# inst.write("STOP"); time.sleep(0.1)
# print(inst.query("ACQ:STAT?"))
# print(inst.query("SYST:ERR?"))

# # LAST STEP
# inst.close() #last step, Closes the VISA session and marks the handle as invalid.