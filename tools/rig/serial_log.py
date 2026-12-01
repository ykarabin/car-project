#!/usr/bin/env python3
"""Print a serial port for a fixed time; runs on the Pi, sent there by `rig log`.

Usage: serial_log.py PORT SECONDS [--reset]
DTR and RTS stay released so opening the port does not reset the board.
A port that disappears (native USB re-enumerating after reset) is reopened.
"""
import sys
import time

import serial


def open_port(name: str) -> serial.Serial:
    port = serial.Serial()
    port.port = name
    port.baudrate = 115200
    port.timeout = 0.2
    port.dtr = False
    port.rts = False
    port.open()
    return port


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    name = sys.argv[1]
    end = time.monotonic() + float(sys.argv[2])
    port = open_port(name)
    if len(sys.argv) > 3 and sys.argv[3] == "--reset":
        port.rts = True
        time.sleep(0.1)
        port.rts = False
    out = sys.stdout.buffer
    while time.monotonic() < end:
        try:
            out.write(port.read(4096))
            out.flush()
        except (serial.SerialException, OSError):
            port.close()
            time.sleep(0.3)
            try:
                port = open_port(name)
            except (serial.SerialException, OSError):
                pass
    port.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
