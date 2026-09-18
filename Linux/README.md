# Orange Pi Zero 3W — Linux UPS

This directory is the Linux build project for the Orange Pi Zero 3W UPS hardware.

Validated hardware:

- BQ25895 charger
- BQ27220 fuel gauge

Validated BQ27220 functionality:

- power_supply
- Current / Capacity / Voltage / Temperature
- TimeToEmpty
- Security state
- Unseal
- Full Access
- CFGUPDATE
- Data Memory direct-address access

The BQ27220 Data Memory protocol was verified against real hardware with:

- PASS=11
- WARN=0
- FAIL=0

## Build

```bash
cd Linux
./build.sh
```

The wrapper defaults to:

```text
BOARD=orangepizero3w
BRANCH=current
KERNEL_CONFIGURE=no
```

Build arguments are forwarded to the official orangepi-build system.

## Build isolation

The full orangepi-build tree, downloaded Linux source, U-Boot source,
toolchains, cache and generated images are stored outside this repository:

```text
~/.cache/echo-driver/Linux/
```

They are never committed to Echo_driver.

## UPS overlays

The image boot environment contains:

```text
overlays=i2c0 ups-bq25895 ups-bq27220
```

The build checks for both generated DTBO files after compilation:

```text
sun60i-a733-ups-bq25895.dtbo
sun60i-a733-ups-bq27220.dtbo
```

## Kernel patches

```text
0001-bq27220-native-fuel-gauge.patch
0002-bq27220-native-control-config-dm.patch
0003-bq25895-overlay.patch
```

The 0001 + 0002 pair is the current validated BQ27220 implementation.
The 0003 patch adds the current BQ25895 overlay to the kernel DT build.
