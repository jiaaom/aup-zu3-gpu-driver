#!/usr/bin/env bash
# build.sh - cross-compile lima.ko, gpu-sched.ko, and drm_shmem_helper.ko for
# every kernel listed in kernel/targets.tsv, and compile the reset overlay.
#
# Output goes to prebuilt/<kernel release>/ and prebuilt/zynqmp-gpu-resets.dtbo.
#
# Environment:
#   CROSS_COMPILE  toolchain prefix (default aarch64-linux-gnu-)
#   WORK           scratch directory for kernel sources (default ./build)
#   JOBS           parallel jobs (default: number of CPUs)
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
WORK=${WORK:-$ROOT/build}
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
JOBS=${JOBS:-$(nproc)}
LINUX_URL=${LINUX_URL:-https://github.com/Xilinx/linux-xlnx.git}

die() { echo "build.sh: $*" >&2; exit 1; }

command -v "${CROSS_COMPILE}gcc" >/dev/null ||
  die "${CROSS_COMPILE}gcc not found; set CROSS_COMPILE (Vitis ships one under gnu/aarch64/lin/aarch64-linux/bin/)"
command -v dtc >/dev/null || die "dtc (device-tree compiler) not found"
mkdir -p "$WORK"
WORK=$(cd "$WORK" && pwd)

# Fetches one linux-xlnx commit (shallow) and prints its directory.
fetch_source() {
  local commit=$1 dir=$WORK/linux-$1
  if [ ! -f "$dir/Makefile" ]; then
    rm -rf "$dir"
    mkdir -p "$dir"
    git -C "$dir" init -q
    git -C "$dir" fetch -q --depth 1 "$LINUX_URL" "$commit"
    git -C "$dir" checkout -q FETCH_HEAD
  fi
  echo "$dir"
}

# Copies one module's sources into its own external-module directory.
#   stage <dest> <kbuild text> <source files...>
stage() {
  local dest=$1 kbuild=$2
  shift 2
  rm -rf "$dest"
  mkdir -p "$dest"
  cp "$@" "$dest/"
  printf '%s\n' "$kbuild" >"$dest/Kbuild"
}

build_target() {
  local rel=$1 commit=$2 cfg=$3
  local src ext out m
  src=$(fetch_source "$commit")
  ext=$WORK/ext/$rel
  out=$ROOT/prebuilt/$rel
  echo "==> $rel (linux-xlnx $commit)"

  local make_args=(ARCH=arm64 "CROSS_COMPILE=$CROSS_COMPILE" "KERNELRELEASE=$rel")
  cp "$ROOT/kernel/$cfg/config" "$src/.config"
  xz -dc "$ROOT/kernel/$cfg/Module.symvers.xz" >"$src/Module.symvers"
  make -C "$src" "${make_args[@]}" olddefconfig >/dev/null
  make -C "$src" "${make_args[@]}" -j"$JOBS" modules_prepare >/dev/null

  local d=$src/drivers/gpu/drm
  stage "$ext/gpu-sched" \
    $'obj-m := gpu-sched.o\ngpu-sched-y := sched_main.o sched_fence.o sched_entity.o' \
    "$d"/scheduler/*.[ch]
  stage "$ext/drm_shmem_helper" \
    $'obj-m := drm_shmem_helper.o\ndrm_shmem_helper-y := drm_gem_shmem_helper.o' \
    "$d"/drm_gem_shmem_helper.c
  stage "$ext/lima" \
    "obj-m := lima.o
lima-y := $(sed -n 's/^\t\(lima_[a-z0-9_]*\.o\).*/\1/p' "$d/lima/Makefile" | tr '\n' ' ')" \
    "$d"/lima/*.[ch]

  # -ffile-prefix-map keeps this machine's paths out of __FILE__ strings.
  local kcflags="-ffile-prefix-map=$ext/= -ffile-prefix-map=$src/="
  for m in gpu-sched drm_shmem_helper; do
    make -C "$src" "${make_args[@]}" -j"$JOBS" M="$ext/$m" KCFLAGS="$kcflags" modules >/dev/null
  done
  make -C "$src" "${make_args[@]}" -j"$JOBS" M="$ext/lima" KCFLAGS="$kcflags" \
    KBUILD_EXTRA_SYMBOLS="$ext/gpu-sched/Module.symvers $ext/drm_shmem_helper/Module.symvers" \
    modules >/dev/null

  rm -rf "$out"
  mkdir -p "$out"
  for m in gpu-sched drm_shmem_helper lima; do
    cp "$ext/$m/$m.ko" "$out/"
    local vermagic
    vermagic=$(strings "$out/$m.ko" | sed -n 's/^vermagic=//p')
    [ "$vermagic" = "$rel SMP mod_unload aarch64" ] || die "$m.ko: unexpected vermagic '$vermagic'"
    ! strings "$out/$m.ko" | grep -q -F -e "$WORK" -e "$ROOT" || die "$m.ko embeds a build path"
  done
  (cd "$out" && sha256sum gpu-sched.ko drm_shmem_helper.ko lima.ko >SHA256SUMS)
  echo "    $(cd "$out" && ls *.ko | tr '\n' ' ')"
}

while IFS=$'\t' read -r rel commit cfg _image; do
  case $rel in '' | '#'*) continue ;; esac
  build_target "$rel" "$commit" "$cfg"
done <"$ROOT/kernel/targets.tsv"

dtc -q -@ -I dts -O dtb -o "$ROOT/prebuilt/zynqmp-gpu-resets.dtbo" "$ROOT/overlay/zynqmp-gpu-resets.dtso"
echo "==> prebuilt/zynqmp-gpu-resets.dtbo"
