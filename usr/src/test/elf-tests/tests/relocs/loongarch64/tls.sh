#!/bin/sh

set -eu

if [ "$#" -ne 2 ]; then
	printf 'usage: %s tls.o invalid-ld.o\n' "$0" >&2
	exit 2
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
linker=${GATE_LD:-/usr/bin/ld}
elfdump=${ELFDUMP:-/usr/bin/elfdump}
export LC_ALL=C

"$linker" -64 -ztarget=loongarch64 -r -o "$work/combined.o" "$1"
for object in "$1" "$work/combined.o"; do
	"$linker" -64 -ztarget=loongarch64 -G -ztext -zdefs \
	    -o "$work/result.so" "$object"
	"$elfdump" -r "$work/result.so" > "$work/relocs"
	awk '
	    $1 ~ /^(0x7|R_LARCH_TLS_DTPMOD64)$/ && $3 == "0" {
		if (NF == 4) module_local++
		if ($5 == "tls_export") module_export++
	    }
	    $1 ~ /^(0x9|R_LARCH_TLS_DTPREL64)$/ && $3 == "0" &&
		$5 == "tls_export" { offset_export++ }
	    $1 ~ /^(0xb|R_LARCH_TLS_TPREL64)$/ && $3 == "0x8" &&
		NF == 4 { static_local++ }
	    END {
		if (module_local != 1 || module_export != 1 ||
		    offset_export != 1 || static_local != 1) exit 1
	    }
	' "$work/relocs"
	"$elfdump" -N .got -w "$work/got" "$work/result.so"
	od -An -j 8 -v -t u8 "$work/got" | awk '
	    { for (word = 1; word <= NF; word++) slots[++count] = $word }
	    END {
		if (count != 5 || slots[1] != 0 || slots[2] != 8 ||
		    slots[3] != 0 || slots[4] != 0 || slots[5] != 0) exit 1
	    }
	'
done

if "$linker" -64 -ztarget=loongarch64 -G -ztext -zdefs \
    -o "$work/invalid.so" "$2" > "$work/diagnostic" 2>&1; then
	printf 'link-editor accepted a nonlocal LD TLS reference\n' >&2
	exit 1
fi
grep -q 'tls_export' "$work/diagnostic"
