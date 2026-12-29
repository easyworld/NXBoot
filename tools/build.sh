#!/usr/bin/env bash
# Run from any directory. Keep build products separate from the source tree.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
revision=unknown
if [[ -e "$root/.git" ]] && head=$(git -C "$root" rev-parse --verify HEAD); then
  revision=${head:0:12}
  if [[ -n "$(git -C "$root" status --porcelain --untracked-files=normal)" ]]; then
    revision+=-dirty
  fi
fi
printf 'NX Boot commit=%s\n' "$revision"
output="$root/dist"
image=easyworld/hekate-build-env@sha256:8aedbea5d422b59f8e6cc6d7aa349e2c03402e93b0ec2316de81cc4daee7cdaa
mkdir -p "$output"
if [[ ${OSTYPE:-} == msys* || ${OSTYPE:-} == cygwin* ]]; then
  # Git Bash otherwise rewrites container paths inside the Docker command.
  root=$(cygpath -m "$root")
  output=$(cygpath -m "$output")
  export MSYS_NO_PATHCONV=1
fi
docker run --rm --network none --platform linux/amd64 \
  -e "NXBOOT_REVISION=$revision" \
  --user "$(id -u):$(id -g)" \
  -v "$root:/bundle:ro" -v "$output:/out" \
  "$image" bash -euc '
    bash /bundle/rebuild.sh
    mkdir -p /out/bootloader/payloads /out/nxboot
    cp /tmp/hw/build/NXBoot.bin /out/bootloader/payloads/
    cp /tmp/hw/build-gui/gui.bin /out/nxboot/
    cp /bundle/database/compat.db /bundle/config.example.ini /out/nxboot/
  '
