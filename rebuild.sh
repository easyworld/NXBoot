#!/bin/bash
# Run in a disposable devkitPro container, with the unpacked source mounted read-only at /bundle.
set -euo pipefail
export PATH=/opt/devkitpro/devkitA64/bin:$PATH
cd /tmp
cp -r /bundle/{hw,lw,include,library,arch,lwipopts.h,download.c,roots.h} .
rev=${NXBOOT_REVISION:-unknown}
if [[ $rev != unknown && ! $rev =~ ^[0-9a-f]{12}(-dirty)?$ ]]; then exit 2; fi
printf '#define NXBOOT_REVISION "%s"\n' "$rev" > hw/gui/build_revision.h
sed -n '/^export CC=/,/^aarch64-none-elf-ar/p' /bundle/libs.sh > compile-libs.sh
bash compile-libs.sh
cd hw
make -j8 GUI_VERSION=v0.20 REQUIRE_A64=1 build/NXBoot.bin build-gui/gui.bin
sha256sum build/NXBoot.bin build-gui/gui.bin
