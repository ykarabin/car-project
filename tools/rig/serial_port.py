#!/usr/bin/env python3
"""Serial console of an ESP32-S3 board; runs on the Pi, copied there by `rig`.

Usage: serial_port.py log PORT SECONDS [--reset]
       serial_port.py console PORT          (exit: Ctrl+])

Linux raises DTR and RTS when a port opens, which resets ESP32 boards. The port is
closed with baud B0, which the kernel keeps for the next open and then leaves the
lines alone. So only the first open after boot or after esptool resets the board.
"""
import os
import select
import sys
import termios
import time
import tty

import serial

EXIT_KEY = b"\x1d"


def open_port(name: str) -> serial.Serial:
    port = serial.Serial()
    port.port = name
    port.baudrate = 115200
    port.timeout = 0
    port.dtr = False
    port.rts = False
    port.open()
    return port


def close_port(port: serial.Serial) -> None:
    try:
        attrs = termios.tcgetattr(port.fd)
        attrs[4] = termios.B0
        attrs[5] = termios.B0
        termios.tcsetattr(port.fd, termios.TCSANOW, attrs)
    except (termios.error, OSError):
        pass
    port.close()


def log(port: serial.Serial, seconds: float, reset: bool) -> None:
    if reset:
        port.rts = True
        time.sleep(0.1)
        port.rts = False
    out = sys.stdout.buffer
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        ready, _, _ = select.select([port.fd], [], [], 0.2)
        if ready:
            out.write(port.read(4096))
            out.flush()


def console(port: serial.Serial) -> None:
    stdin = sys.stdin.fileno()
    stdout = sys.stdout.fileno()
    saved = termios.tcgetattr(stdin)
    tty.setraw(stdin)
    try:
        os.write(stdout, b"--- console, exit: Ctrl+] ---\r\n")
        while True:
            ready, _, _ = select.select([stdin, port.fd], [], [])
            if stdin in ready:
                data = os.read(stdin, 1024)
                if EXIT_KEY in data:
                    break
                port.write(data)
            if port.fd in ready:
                data = port.read(4096)
                os.write(stdout, data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
    finally:
        termios.tcsetattr(stdin, termios.TCSADRAIN, saved)


def main() -> int:
    args = sys.argv[1:]
    if len(args) < 2 or args[0] not in ("log", "console") or (args[0] == "log" and len(args) < 3):
        print(__doc__)
        return 2
    port = open_port(args[1])
    try:
        if args[0] == "log":
            log(port, float(args[2]), len(args) > 3 and args[3] == "--reset")
        else:
            console(port)
    except (serial.SerialException, OSError) as error:
        print(f"\nserial_port: {error}", file=sys.stderr)
        return 1
    finally:
        close_port(port)
    return 0


if __name__ == "__main__":
    sys.exit(main())
