#!/bin/sh
# install.sh - install the Mali-400 (lima) GPU driver on a stock AUP-ZU3 PYNQ
# image. Run on the board: sudo ./install.sh
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REL=$(uname -r)
PREBUILT=$HERE/prebuilt/$REL
MODDIR=/lib/modules/$REL/updates/aup-zu3-gpu

die() { echo "install.sh: error: $*" >&2; exit 1; }

[ "$(id -u)" = 0 ] || die "run as root: sudo $0"
[ "$(uname -m)" = aarch64 ] || die "run this on the board, not on the build machine"
if [ ! -d "$PREBUILT" ]; then
  echo "install.sh: error: no prebuilt modules for kernel $REL." >&2
  echo "Supported kernels:" >&2
  ls "$HERE/prebuilt" | grep -v '\.dtbo$' | sed 's/^/  /' >&2
  exit 1
fi
grep -q -s 'arm,mali-400' /proc/device-tree/axi/gpu@fd4b0000/compatible ||
  die "this device tree has no Mali-400 node at /axi/gpu@fd4b0000"
if [ -e "/sys/module/lima" ] && [ ! -d "$MODDIR" ]; then
  die "a lima driver from another source is already loaded"
fi
(cd "$PREBUILT" && sha256sum -c --quiet SHA256SUMS) || die "prebuilt modules failed their checksum"

echo "Installing lima for kernel $REL"
install -d "$MODDIR"
install -m 644 "$PREBUILT/gpu-sched.ko" "$PREBUILT/drm_shmem_helper.ko" "$PREBUILT/lima.ko" "$MODDIR/"
depmod -a "$REL"
install -D -m 644 "$HERE/prebuilt/zynqmp-gpu-resets.dtbo" /lib/firmware/aup-zu3-gpu/zynqmp-gpu-resets.dtbo
install -D -m 644 "$HERE/system/aup-zu3-gpu.conf" /etc/modprobe.d/aup-zu3-gpu.conf
install -D -m 755 "$HERE/system/aup-zu3-gpu-ctl" /usr/local/sbin/aup-zu3-gpu-ctl
install -D -m 644 "$HERE/system/aup-zu3-gpu.service" /etc/systemd/system/aup-zu3-gpu.service
systemctl daemon-reload
systemctl enable aup-zu3-gpu.service
systemctl restart aup-zu3-gpu.service

# Render nodes are owned by group "render"; let the invoking user open them.
if [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != root ] && getent group render >/dev/null; then
  if ! id -nG "$SUDO_USER" | tr ' ' '\n' | grep -q -x render; then
    usermod -a -G render "$SUDO_USER"
    echo "Added $SUDO_USER to group 'render'; log out and back in for it to take effect."
  fi
fi

/usr/local/sbin/aup-zu3-gpu-ctl status
echo "Done. The driver now loads at every boot. Try: make -C test run"
