#!/usr/bin/env bash
# Runs on the Raspberry Pi as the login user; `rig setup` copies this folder and starts it.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"

sudo apt-get update
sudo apt-get install -y openocd pipx python3-serial rsync
pipx install --force esptool

sudo install -D -m 644 "$here/rtt-console.cfg" /etc/car-rig/rtt-console.cfg
sudo install -m 644 "$here/openocd-ecu@.service" /etc/systemd/system/
sudo install -m 644 "$here/99-car-rig.rules" /etc/udev/rules.d/
sudo usermod -aG dialout,plugdev "$USER"

sudo udevadm control --reload
sudo udevadm trigger
sudo systemctl daemon-reload
sudo systemctl enable "openocd-ecu@$USER"
sudo systemctl restart "openocd-ecu@$USER"

"$HOME/.local/bin/esptool" version
systemctl --no-pager --lines=5 status "openocd-ecu@$USER" || true
