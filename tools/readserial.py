#!/usr/bin/env python3
"""Read the board's serial output for N seconds, pulsing reset first so the
boot banner is captured.  usage: readserial.py <port> <seconds>"""
import serial, sys, time
port, secs = sys.argv[1], float(sys.argv[2])
s = serial.Serial(port, 115200, timeout=0.3)
s.setDTR(False); s.setRTS(True); time.sleep(0.12)
s.setRTS(False); time.sleep(0.05)
s.reset_input_buffer()
end = time.time() + secs
while time.time() < end:
    d = s.read(4096)
    if d:
        sys.stdout.write(d.decode("utf-8", "replace")); sys.stdout.flush()
s.close()
