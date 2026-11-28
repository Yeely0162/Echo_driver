# Linux — reproducible Orange Pi Zero 3W image build

This directory turns the **official** Orange Pi build system into a
reproducible Echo_driver image. It does not fork orangepi-build: the official
tree stays pristine and all Echo changes are applied from
[`userpatches/`](userpatches/).

Target: **Orange Pi Zero 3W** (Allwinner A733 / sun60iw2 / T736),
kernel **6.6.98**, Debian 13 (trixie).

## What is pinned

| Item | Pin | Where |
| --- | --- | --- |
| orangepi-build | `bdba421984211da19191dc6ac6818a247817335f` | git submodule `orangepi-build/` + `build.sh` |
| Linux kernel | `2ac08e8c7cdc28abbdc5c9a9dd812f887ae9c79f` | `userpatches/lib.config` (`KERNELBRANCH=commit:...`) |
| Kernel config | `userpatches/linux-sun60iw2-current-a733.config` | see `BUILD-LOCK.md` for the sha256 |
| Patch series | 7 patches | `userpatches/kernel/sun60iw2-current/` |
| Build profile | Debian trixie + GNOME | `userpatches/config-echo.conf` |

`BUILD-LOCK.md` records the exact hashes and the verification status.

## 1. Get the project

```bash
git clone https://github.com/Yeely0162/Echo_driver.git
cd Echo_driver
git submodule update --init --recursive
```

`git submodule update --init` checks out the pinned orangepi-build commit into
`Linux/orangepi-build/`. If you skip it, `Linux/build.sh` falls back to
cloning orangepi-build into `~/.cache/echo-driver/Linux/` instead.

## 2. Check the inputs (no build)

```bash
cd Linux
./build.sh --check
```

This validates the workspace, the submodule pointer, the kernel commit pin,
the kernel config options and every patch file. It clones and builds nothing.

## 3. Build

```bash
cd Linux
sudo ./build.sh
```

With no arguments the wrapper selects the `echo` profile
(`userpatches/config-echo.conf`: `BOARD=orangepizero3w`, `BRANCH=current`,
`RELEASE=trixie`, GNOME desktop) and forwards everything to the official
`build.sh`.

Any official argument can be overridden:

```bash
sudo ./build.sh echo RELEASE=bookworm BUILD_DESKTOP=no
sudo ./build.sh BOARD=orangepizero3w BRANCH=current RELEASE=trixie KERNEL_CONFIGURE=no
```

Host requirements are the ones orangepi-build itself enforces (Debian/Ubuntu
host, root/sudo, a few GB of toolchains and roughly 25–30 GB of disk).

## 4. Where the result is

| Workspace | Images |
| --- | --- |
| submodule | `Linux/orangepi-build/output/images/` |
| cache fallback | `~/.cache/echo-driver/Linux/orangepi-build/output/images/` |

After the build the wrapper verifies that all six overlays were produced:
`ups-bq25895`, `ups-bq27220`, `lg-wing`, `lg-touch`, `es8311`, `mpu6500`.

## 5. Patches

`userpatches/kernel/sun60iw2-current/` is read by orangepi-build's
`advanced_patch` stage. Files are applied in C-locale filename order across
the base directory and `board_orangepizero3w/`:

```text
0001-echo-ups-bq27220-bq25895-ship-mode.patch   BQ27220 driver, BQ25895 ship mode, UPS DT
0001-es8311-integration.patch                   ES8311 codec (Kconfig/Makefile/source)
0002-sw42000-integration.patch                  SW42000 touch driver (Kconfig/Makefile/source)
0003-zero3w-rm692c9-panel.patch                 RM692C9 profile, DCS 0x51 brightness, HBM/AOD
0004-zero3w-device-tree.patch                   board overlays + overlay Makefile
0005-zero3w-lg-wing-overlay.patch               verified LG Wing overlay
0006-zero3w-sw42000-polling.patch               16 ms status-frame polling touch
```

The UPS patch is applied **before** the device-tree patch because both edit
`arch/arm64/boot/dts/allwinner/overlay/Makefile`.

To confirm a patch took effect after a build, inspect
`output/debug/patching.log` in the workspace, or check the generated DTBOs and
the kernel config:

```bash
grep -E 'ES8311|SW42000|INV_MPU6050|BQ27220' output/config/linux-sun60iw2-current-a733.config
```

## 6. Updating or replacing the patch set

- Add or reorder patches only as a deliberate, tested change; renaming changes
  the apply order.
- Regenerate a patch against the pinned kernel commit, not the moving branch.
- Update `BUILD-LOCK.md` (hashes + verification) with any change.
- If a change cannot be expressed as a patch, say so in
  `docs/EXTRACTION_REPORT.md`; do not silently drop it.

## 7. Restoring the official state

The official tree is never modified by Echo_driver; only its gitignored
`userpatches/`, `kernel/`, `output/` and `toolchains/` directories are written.

```bash
# Return the submodule to the pinned upstream commit
git -C Linux/orangepi-build checkout --detach bdba421984211da19191dc6ac6818a247817335f

# Remove Echo userpatches from the workspace (official defaults are recreated
# by orangepi-build on the next run)
rm -rf Linux/orangepi-build/userpatches
```

## 8. Limitations

- This repository does not ship a compiled image or kernel.
- Patch application and config contents are verified (see `BUILD-LOCK.md`);
  a full image build and hardware flash were **not** repeated while assembling
  this repository.
- Kernel/DTS changes can prevent the board from booting. Keep a working SD
  card and a serial console before flashing.
