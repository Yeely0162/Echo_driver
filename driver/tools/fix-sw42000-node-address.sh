#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DTS_FILE="${SCRIPT_DIR}/../touchscreen/sun60i-a733-lg-touch.dts"

if [[ ! -f "${DTS_FILE}" ]]; then
    echo "ERROR: DTS file not found: ${DTS_FILE}" >&2
    exit 1
fi

if ! grep -Eq 'reg[[:space:]]*=[[:space:]]*<0x28>;?' "${DTS_FILE}"; then
    echo "ERROR: expected I2C reg = <0x28> not found; refusing to edit." >&2
    exit 1
fi

if grep -Eq '^[[:space:]]*(touchscreen:[[:space:]]*)?touchscreen@28[[:space:]]*\{' "${DTS_FILE}"; then
    echo "OK: touchscreen node is already touchscreen@28. No change needed."
    exit 0
fi

count="$(grep -Ec '^[[:space:]]*(touchscreen:[[:space:]]*)?touchscreen@14[[:space:]]*\{' "${DTS_FILE}" || true)"
if [[ "${count}" != "1" ]]; then
    echo "ERROR: expected exactly one touchscreen@14 node, found ${count}; refusing to edit." >&2
    exit 1
fi

backup="${DTS_FILE}.bak.$(date +%Y%m%d-%H%M%S)"
cp -a -- "${DTS_FILE}" "${backup}"
sed -i -E 's/^([[:space:]]*(touchscreen:[[:space:]]*)?)touchscreen@14([[:space:]]*\{)/\1touchscreen@28\3/' "${DTS_FILE}"

if ! grep -Eq '^[[:space:]]*(touchscreen:[[:space:]]*)?touchscreen@28[[:space:]]*\{' "${DTS_FILE}"; then
    cp -a -- "${backup}" "${DTS_FILE}"
    echo "ERROR: replacement verification failed; original restored." >&2
    exit 1
fi

echo "Updated node address in: ${DTS_FILE}"
echo "Backup saved as: ${backup}"
