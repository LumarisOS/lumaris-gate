#!/bin/sh

set -eu

cross=${CROSS_COMPILE:-loongarch64-unknown-solaris2.11-}
linker=${GATE_LD:-/usr/bin/ld}
export LC_ALL=C

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd "$work"

cat > filter.c <<'EOF'
extern int filtered_function(void);
int filter_caller(void) { return (filtered_function() + 1); }
EOF

cat > filter.map <<'EOF'
$mapfile_version 2
SYMBOL_SCOPE {
	global:
		filtered_function { TYPE = FUNCTION; FILTER = libprovider.so; };
};
EOF

"${cross}gcc" -fPIC -O2 -c filter.c
"$linker" -64 -ztarget=loongarch64 -G -B symbolic -ztext \
    -M filter.map -o libfilter.so filter.o
"${cross}readelf" -rW libfilter.so > relocs
grep -Eq 'R_LARCH_JUMP_SLOT[[:space:]].*filtered_function' relocs
"${cross}objdump" -d -j .plt -j .text libfilter.so > disassembly
awk '
	/^Disassembly of section / { plt = ($4 == ".plt:") }
	plt && /^[[:xdigit:]]+[[:space:]]+<.*>:/ {
		address = $1
		sub(/^0+/, "", address)
		entries[address] = 1
	}
	/<filter_caller>:/ { caller = 1; next }
	caller && NF == 0 { caller = 0 }
	caller && $3 == "bl" && $5 == "#" && ($6 in entries) { found = 1 }
	END {
		if (!found) {
			print "filter_caller does not branch to its PLT entry"
			exit 1
		}
	}
' disassembly
