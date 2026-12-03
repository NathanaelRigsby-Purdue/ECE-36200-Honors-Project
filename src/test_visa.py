import pyvisa

rm = pyvisa.ResourceManager('@py')
resources = rm.list_resources()
print("Found:", resources)

usb = [r for r in resources
       if r.startswith("USB") and ("51966" in r or "0XCAFE" in r.upper())]
if not usb:
    raise SystemExit("No 0xCAFE USB instrument found.")

inst = rm.open_resource(usb[0])
inst.timeout = 5000
inst.read_termination = "\n"
inst.write_termination = "\n"

print("*IDN? ->", inst.query("*IDN?"))
print("*OPC? ->", inst.query("*OPC?"))

print("BOGUS? ->", inst.query("BOGUS:CMD?"))
print("SYST:ERR? ->", inst.query("SYST:ERR?"))
print("SYST:ERR? ->", inst.query("SYST:ERR?"))

inst.close()