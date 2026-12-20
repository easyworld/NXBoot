export CC=aarch64-none-elf-gcc
export FLAGS="-march=armv8-a -mgeneral-regs-only -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -Os -mstrict-align -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections"

printf '%s\n' lw/core/*.c lw/core/ipv4/*.c lw/netif/ethernet.c | xargs -P6 -n1 bash -c '$CC $FLAGS -I. -Ilw/include -c "$0" -o "lw_$(basename "$0").o"'
printf '%s\n' library/*.c | xargs -P6 -n1 bash -c '$CC $FLAGS -Iinclude -Ilibrary -c "$0" -o "tls_$(basename "$0").o"'
aarch64-none-elf-ar rcs libnxwifi.a lw_*.o tls_*.o
