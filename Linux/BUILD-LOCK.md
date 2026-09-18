# Orange Pi Zero 3W UPS — Build Lock

- Generated: 2026-09-18T12:07:35+08:00
- orangepi-build commit: `bdba421984211da19191dc6ac6818a247817335f`
- Local source HEAD before migration: `bdba421984211da19191dc6ac6818a247817335f`
- Board: `orangepizero3w`
- Branch: `current`
- Kernel config: `linux-sun60iw2-current-a733.config`
- Boot overlays: `i2c0 ups-bq25895 ups-bq27220`

## Current kernel patches

- `0001-bq27220-native-fuel-gauge.patch`: `fe5417ed347d781e609ba00505fc6fedc3044c1c2b2235f17f546f361fb23a2f`
- `0002-bq27220-native-control-config-dm.patch`: `e9edc465c61613402ab3002a0630f4aa706668089dc54ec81637a74c6677d0ef`
- `0003-bq25895-overlay.patch`: `91dd5203cce2082b75d831121c6788e4d187d3389aefe7eb5494054318b25b19`

## Data Memory hardware validation

- Target: 0x929F
- Design Capacity: 3000 mAh
- Direct-address checksum: PASS
- Test result: PASS=11 WARN=0 FAIL=0
