# aup-zu3-gpu-driver

The AUP-ZU3 board's Zynq UltraScale+ XCZU3EG contains an Arm Mali-400 MP2 GPU, but the official PYNQ images for the board ship no GPU kernel driver, so the GPU sits idle. This repository adds the upstream open-source driver, **lima**, to the stock image as loadable kernel modules. You do not need to rebuild the kernel or the boot files, and nothing is downloaded on the board. After installation, Mesa's `lima` userspace (already present on the image) gives you hardware-accelerated **OpenGL ES 2.0** through EGL.

```sh
git clone https://github.com/jiaaom/aup-zu3-gpu-driver.git
cd aup-zu3-gpu-driver
sudo ./install.sh        # loads the driver now and at every boot
make -C test run         # headless render + pixel check + fill-rate
```

Expected output from the self-test:

```
GL_VENDOR   : lima
GL_RENDERER : Mali400
GL_VERSION  : OpenGL ES 2.0 Mesa 22.0.1
pixel check : PASS (0 mismatches)
fill rate   : 237.0 Mpixel/s (2000 draws of 128x256 in 0.277 s)
```

To remove everything, run `sudo ./uninstall.sh`.

## Supported images

Kernel modules only load into the exact kernel build they were compiled for, so `install.sh` checks `uname -r` and refuses unknown kernels.

| `uname -r` | Image | Status |
| :--- | :--- | :--- |
| `6.6.10-xilinx-v2024.1-g0e84683a8258` | PYNQ 3.1 for AUP-ZU3 8GB (Release 3.1, built 2025-08-28) | Tested on hardware |
| `6.6.10-xilinx-v2024.1-gd764a4a53410` | `AUP-ZU3-3.1.1-8GB-21Apr2026` | Built from the same source and configuration; not yet tested on hardware |

To add another image, see [Building](#building).

## What works and what does not

- **Works: headless OpenGL ES 2.0.** Off-screen rendering through EGL on a GBM device or a surfaceless context: image processing, compositing, and simple 3D. Example: `test/gles2_selftest.c`.
- **Works alongside PYNQ and XRT.** The driver was tested while loading PL overlays through PYNQ (XRT) and through the FPGA manager.
- **Not supported: the GPU driving the DisplayPort output.** This needs a Mesa "kmsro" entry for the display controller's DRM driver (`xlnx`), and the image's Mesa 22.0.1 has none. The desktop keeps using software rendering.
- **Not possible on this GPU:** OpenGL ES 3.x, Vulkan, OpenCL, or compute shaders. The Mali-400 is an older (Utgard-generation) design that only supports OpenGL ES 2.0.

## How it works

`install.sh` installs three modules into `/lib/modules/$(uname -r)/updates/aup-zu3-gpu/`, built from the same linux-xlnx source as the image's kernel:

- `gpu-sched.ko`: the DRM GPU scheduler;
- `drm_shmem_helper.ko`: the DRM shared-memory buffer helper;
- `lima.ko`: the Mali-400 driver.

The image's kernel was configured without them. Every kernel symbol they use is exported by the stock kernel, and the kernel enforces neither module signatures nor symbol versioning.

The image's device tree already describes the GPU in the form lima expects: `gpu@fd4b0000`, compatible `arm,mali-400`, with named interrupts, clocks, and the GPU power domain. Two problems remain, and the installer works around both.

**Render node order.** XRT, which PYNQ uses, opens the FPGA driver `zocl` at the fixed path `/dev/dri/renderD128`. Render node numbers are handed out in registration order. If lima registered first, it would take `renderD128` and break PYNQ. The installer therefore keeps udev from auto-loading lima (`/etc/modprobe.d/aup-zu3-gpu.conf`). A systemd service, `aup-zu3-gpu.service`, loads lima only after zocl has registered, so lima gets `renderD129`.

**Missing reset lines.** The stock device tree does not list the GPU's reset lines. The first load after boot works, because the boot loader has already taken the GPU out of reset. Unloading lima powers the GPU off, though, and afterwards the GPU ignores register writes until it receives a reset pulse. The next load then fails with `mmu gpmmu dte write test fail` and `probe ... failed with error -5`.

The overlay `overlay/zynqmp-gpu-resets.dtso` adds the three reset lines (`GPU`, `GPU_PP0`, `GPU_PP1`) to the live device tree. lima then resets the GPU when it unloads and releases the reset when it loads, so unloading and reloading works. The service applies the overlay through configfs before the first load. The kernel prints `OF: overlay: WARNING: memory leak will occur if overlay removed`, which is harmless, because the overlay is never removed.

Use `aup-zu3-gpu-ctl status|load|unload` to inspect or control the driver by hand.

Render nodes belong to the group `render`. `install.sh` adds the user who ran `sudo` to that group; log in again for the change to take effect.

## Building

The prebuilt modules in `prebuilt/` are produced by `build.sh` on an x86-64 Linux machine. `build.sh` needs:

- an aarch64 GCC cross toolchain; for example, Vitis ships `aarch64-linux-gnu-gcc` under `gnu/aarch64/lin/aarch64-linux/bin/`;
- `dtc`;
- `git`, `make`, `xz`, and the usual kernel build tools: `flex`, `bison`, `bc`, and the libelf and OpenSSL headers.

```sh
CROSS_COMPILE=aarch64-linux-gnu- ./build.sh
```

For each line of `kernel/targets.tsv`, the script:

1. fetches the listed linux-xlnx commit;
2. prepares it with the image's kernel configuration (`kernel/*/config`, copied from the image's `/proc/config.gz`) and the kernel's exported-symbol list (`kernel/*/Module.symvers.xz`);
3. builds the three modules as external modules;
4. checks that each module's version magic matches the target kernel exactly.

To support a new image:

1. Copy its `/proc/config.gz` (decompressed) and `/lib/modules/$(uname -r)/build/Module.symvers` into a new `kernel/<version>/` directory.
2. Find the linux-xlnx commit of that release; for AMD releases, it is the `SRCREV` in meta-xilinx's `linux-xlnx_<release>.bb`.
3. Add a line to `kernel/targets.tsv`, run `build.sh`, and test on the board.

The source is linux-xlnx commit `3af4295e00efdced3e8c6973606a7de55f6bf7dc` (the `SRCREV` for AMD's 2024.1 release, Linux 6.6.10). Its commit time matches the build timestamp of the image's kernel to the second, and modules built from it load and work on the image. This repository assumes PYNQ applies no patches that change the DRM core; this has not been checked against PYNQ's build recipes.

## Licence

The kernel modules are built, unmodified, from the Linux kernel sources named above, which are licensed under GPL-2.0. Everything in this repository is licensed under GPL-2.0 as well; see `LICENSE`.
