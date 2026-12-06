export CODEMGR_WS="${CODEMGR_WS:-$(pwd -P)}"
export SRC="$CODEMGR_WS/usr/src"
export ROOT="$CODEMGR_WS/proto/root_aarch64"
export MULTI_PROTO=no
export NIGHTLY_OPTIONS=-nrt
export VERSION="${LUMARIS_VERSION:-lumaris-aarch64}"

export DMAKE_MODE=parallel
export DMAKE_MAX_JOBS="${DMAKE_MAX_JOBS:-4}"

native_gcc=${LUMARIS_NATIVE_GCC:-/usr/gcc/10}
export i386_PRIMARY_CC="gcc10,$native_gcc/bin/gcc,gnu"
export i386_PRIMARY_CCC="gcc10,$native_gcc/bin/g++,gnu"
export i386_SHADOW_CCS=
export i386_SHADOW_CCCS=

if [[ $MACH = aarch64 ]]; then
	: "${LUMARIS_CROSS:?Set LUMARIS_CROSS to the AArch64 illumos toolchain prefix}"
	triple=aarch64-unknown-solaris2.11
	tool_prefix="$LUMARIS_CROSS/bin/$triple"
	if [[ ! -x $tool_prefix-gcc || $("$tool_prefix-gcc" -dumpmachine) != "$triple" ]]; then
		printf 'Required GCC target: %s (%s-gcc)\n' "$triple" "$tool_prefix" >&2
		return 1
	fi
	gcc_major=${LUMARIS_GCC_MAJOR:-14}
	export aarch64_GNUC_ROOT="$LUMARIS_CROSS"
	export aarch64_PRIMARY_CC="gcc$gcc_major,$tool_prefix-gcc,gnu"
	export aarch64_PRIMARY_CCC="gcc$gcc_major,$tool_prefix-g++,gnu"
	export aarch64_SHADOW_CCS=
	export aarch64_SHADOW_CCCS=
	export GLD="$tool_prefix-ld"
	export OBJCOPY="$tool_prefix-objcopy"
	export OBJDUMP="$tool_prefix-objdump"
	export ANSI_CPP="$tool_prefix-cpp"
	export DTC="${LUMARIS_DTC:-$LUMARIS_CROSS/bin/dtc}"
	if [[ -n ${LUMARIS_SYSROOT:-} ]]; then
		export ADJUNCT_PROTO="$LUMARIS_SYSROOT"
	fi
fi
