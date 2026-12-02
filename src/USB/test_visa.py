"""Host-side demo using PyVISA. Works with NI-VISA or the pure-Python backend (pyvisa-py).

  pip install pyvisa numpy            # + "pyvisa-py pyusb" if you do not have NI-VISA
Windows + pyvisa-py: bind the device to WinUSB/libusb once with Zadig.
Windows + NI-VISA: if the device is not listed, add its VID:PID with the NI-VISA Driver Wizard.
"""
import numpy as np
import pyvisa

rm = pyvisa.ResourceManager()              # use pyvisa.ResourceManager('@py') for the pyvisa-py backend
resources = [r for r in rm.list_resources() if r.startswith("USB")]
print("Found:", resources)
inst = rm.open_resource(resources[0])
inst.timeout = 5000                        # ms
inst.read_termination = "\n"
inst.write_termination = "\n"

print(inst.query("*IDN?"))
inst.write("*CLS")

# ---- digital capture
inst.write("CONF:MODE DIG")
inst.write("CONF:RATE 100000")
inst.write("TRIG:SOUR IMM")
inst.write("ACQ:SING")
while inst.query("ACQ:STAT?") not in ("DONE", "TIMEOUT"):
    pass
print("freq  :", float(inst.query("MEAS:FREQ?")), "Hz")
print("duty  :", float(inst.query("MEAS:DUTY?")))
print("info  :", inst.query("DATA:INFO?"))
words = inst.query_binary_values("DATA:DIG?", datatype="I", is_big_endian=False, container=np.array)
bits = np.unpackbits(words.view(np.uint8), bitorder="little")      # sample 0 is the first sample captured
print("samples:", bits.size, " ones:", int(bits.sum()))

# ---- analog capture
inst.write("CONF:MODE ANAL")
inst.write("CONF:RATE 200000")
inst.write("TRIG:SOUR ANAL")
inst.write("TRIG:TYPE EDGE")
inst.write("TRIG:SLOP RIS")
inst.write("TRIG:LEV 1.65")
inst.write("ACQ:TIME 2")
inst.write("ACQ:SING")
while inst.query("ACQ:STAT?") not in ("DONE", "TIMEOUT"):
    pass
raw = inst.query_binary_values("DATA:ANAL?", datatype="H", is_big_endian=False, container=np.array)
volts = raw * 3.3 / 4096
print("vpp   :", float(inst.query("MEAS:VPP?")), "V  (from raw: %.3f V)" % (volts.max() - volts.min()))

# ---- always drain the error queue
while True:
    err = inst.query("SYST:ERR?")
    print("error :", err)
    if err.startswith("0,"):
        break
inst.close()