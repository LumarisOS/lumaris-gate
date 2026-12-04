#!/bin/sh

set -eu

if [ "$#" -ne 2 ]; then
	printf 'usage: %s paired.o incomplete.o\n' "$0" >&2
	exit 2
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
linker=${GATE_LD:-/usr/bin/ld}
elfdump=${ELFDUMP:-/usr/bin/elfdump}

printf '\016\000\000\000\000\000\000\000\016\000\000\000' > "$work/expected"
"$linker" -64 -ztarget=loongarch64 -r -o "$work/combined.o" "$1"
for object in "$1" "$work/combined.o"; do
	"$linker" -64 -ztarget=loongarch64 -G -ztext -zdefs \
	    -o "$work/result.so" "$object"
	"$elfdump" -N .rodata -w "$work/actual" "$work/result.so"
	cmp "$work/expected" "$work/actual"
done

if "$linker" -64 -ztarget=loongarch64 -G -ztext -zdefs \
    -o "$work/incomplete.so" "$2" > "$work/diagnostic" 2>&1; then
	printf 'link-editor accepted an unpaired ADD64 relocation\n' >&2
	exit 1
fi
grep -q 'LoongArch relocation 51' "$work/diagnostic"
