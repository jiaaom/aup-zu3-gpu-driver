#!/bin/sh
# uninstall.sh - remove everything install.sh added. Run on the board:
# sudo ./uninstall.sh
set -eu

[ "$(id -u)" = 0 ] || { echo "run as root: sudo $0" >&2; exit 1; }
REL=$(uname -r)

if [ -e /etc/systemd/system/aup-zu3-gpu.service ]; then
  systemctl disable --now aup-zu3-gpu.service || true
fi
if [ -e /sys/module/lima ]; then
  modprobe -r lima || echo "lima is in use; it will be gone after a reboot" >&2
fi
rm -f /etc/systemd/system/aup-zu3-gpu.service /usr/local/sbin/aup-zu3-gpu-ctl \
  /etc/modprobe.d/aup-zu3-gpu.conf
rm -rf /lib/firmware/aup-zu3-gpu "/lib/modules/$REL/updates/aup-zu3-gpu"
systemctl daemon-reload
depmod -a "$REL"
# The reset overlay only adds the GPU's reset lines to the live device tree;
# it is not removed here (removing it leaks memory) and is gone after a reboot.
echo "Uninstalled."
