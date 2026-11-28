# Orange Pi Zero 3W — Build Lock

- Updated: 2026-11-29
- Board: `orangepizero3w` (Allwinner A733 / sun60iw2 / T736)
- Branch: `current` · kernel family `sun60iw2` · Linux **6.6.98**
- Kernel config: `linux-sun60iw2-current-a733.config`

## Pinned sources

| Component | Source | Pin |
| --- | --- | --- |
| orangepi-build | `https://github.com/orangepi-xunlong/orangepi-build.git` | `bdba421984211da19191dc6ac6818a247817335f` |
| Linux kernel | `orange-pi-6.6-sun60iw2` (`linux-orangepi`) | `2ac08e8c7cdc28abbdc5c9a9dd812f887ae9c79f` |

- orangepi-build is pinned by the `Linux/orangepi-build` git submodule
  (`Linux/build.sh` verifies it) and by the wrapper's `ORANGEBUILD_COMMIT`.
- The kernel commit is pinned in `Linux/userpatches/lib.config` via
  `KERNELBRANCH="commit:..."`. Without it, orangepi-build follows the moving
  branch `orange-pi-6.6-sun60iw2`.

## Kernel config

- File: `userpatches/linux-sun60iw2-current-a733.config`
- sha256: `4cbd7779f0379ba733e65ee23527601c474d3a39c64a8044d9cd7965fdf02887`
- Echo-specific options added on top of the previous committed config:

```text
CONFIG_SND_SOC_ES8311=y
CONFIG_TOUCHSCREEN_SW42000=y
CONFIG_IIO=y
CONFIG_IIO_BUFFER=y
CONFIG_IIO_KFIFO_BUF=y
CONFIG_IIO_TRIGGERED_BUFFER=y
CONFIG_IIO_TRIGGER=y
CONFIG_INV_MPU6050_IIO=y
CONFIG_INV_MPU6050_I2C=y
# CONFIG_INV_MPU6050_SPI is not set
```

The live build environment's config also contains unrelated GPU/PowerVR
validation edits; those are intentionally **not** imported here.

## Patch series

Apply order is the C-locale filename sort across
`userpatches/kernel/sun60iw2-current/` and its `board_orangepizero3w/`
subdirectory (the order `orangepi-build`'s `advanced_patch` uses).

| # | Patch | sha256 |
| --- | --- | --- |
| 1 | `0001-echo-ups-bq27220-bq25895-ship-mode.patch` | `ec8f75f86add4a9a1d53bae02547e47ee72ca0d8d8bf95a09dbda7fd48f3a608` |
| 2 | `0001-es8311-integration.patch` | `05380b0d33f0af914772faf08a7555bd0415772aa65e45eac3f5d7694870a5cf` |
| 3 | `0002-sw42000-integration.patch` | `c3a611b13e223ea91f70132941fa97202ec152f4885317f5b679f1d979bea75f` |
| 4 | `0003-zero3w-rm692c9-panel.patch` | `6a5d00612d86c51dd1d2f49ec2b3a7664db799ad3f665ad5b07acddf4575c51e` |
| 5 | `0004-zero3w-device-tree.patch` | `32fe1a7e49d71dfe07a0c131a498f4ba477e38f97a1d3dbe20a90a074173ec12` |
| 6 | `0005-zero3w-lg-wing-overlay.patch` | `53f8ca33d9eed49b1968718a387ea54fe50a8d4e96a682bc4ecb60a675beaf0a` |
| 7 | `0006-zero3w-sw42000-polling.patch` | `e9ad8ee3866fde642ef5ef4ffe01a834b5dc30ce40b4d27699bf1369f1ba2f32` |

`0001` (UPS) is applied before `0004` (device tree); both edit the overlay
Makefile and the series relies on that order.

## Boot environment

```text
verbosity=1
bootlogo=false
overlays=i2c0 ups-bq25895 ups-bq27220
```

## Verification status

- **2026-11-29, patch level (verified here):** all seven patches apply with
  `patch -p1` to a pristine `git archive` of kernel `2ac08e8c7`; exit 0;
  all 23 touched files match the validated kernel worktree byte-for-byte.
- The repository's previously committed UPS patch was stale (missing the
  `bq25890_irq-gpios` line, carrying three superseded `bq27xxx` hunks and an
  unused board-level DTS). It was regenerated from the validated tree on
  2026-11-29. The build environment's own copy already had the correct file
  set; the two differ only in git metadata. Details in
  `docs/EXTRACTION_REPORT.md`.
- **Kernel/image level (inherited):** the same tree was compiled and
  hardware-validated in the original build environment. This repository has
  **not** rebuilt the kernel in this session.

## Hardware validation (inherited)

- BQ27220 Data Memory: target `0x929F`, design capacity 3000 mAh, direct
  address checksum PASS, result PASS=11 WARN=0 FAIL=0.
- Display (RM692C9), touch (SW42000), audio (ES8311), IMU (MPU6500):
  validated on the Orange Pi Zero 3W.
