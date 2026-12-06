if [[ ${MACH:-} != riscv64 ]]; then
	printf 'Select the RISC-V build target with -T riscv64.\n' >&2
	return 1
fi
if [[ -z ${LUMARIS_CROSS:-} ]]; then
	printf 'Set LUMARIS_CROSS to the RV64 Solaris toolchain prefix.\n' >&2
	return 1
fi

triple=riscv64-unknown-solaris2.11
tool_prefix="$LUMARIS_CROSS/bin/$triple"
if [[ ! -x $tool_prefix-gcc || $("$tool_prefix-gcc" -dumpmachine) != "$triple" ]]; then
	printf 'Required GCC target: %s (%s-gcc)\n' "$triple" "$tool_prefix" >&2
	return 1
fi
compiler_defines=$("$tool_prefix-gcc" -dM -E -x c /dev/null) || return 1
if [[ $compiler_defines != *'#define __sun '* ||
    $compiler_defines != *'#define __riscv_xlen 64'* ||
    $compiler_defines != *'#define __riscv_float_abi_double '* ||
    $compiler_defines == *'#define __linux__ '* ]]; then
	printf 'Required Solaris/RV64 LP64D compiler macros: %s-gcc\n' "$tool_prefix" >&2
	return 1
fi
unset compiler_defines

export CODEMGR_WS="${CODEMGR_WS:-$(pwd -P)}"
export SRC="$CODEMGR_WS/usr/src"
export ROOT="$CODEMGR_WS/proto/root_riscv64"
export MULTI_PROTO=no
export NIGHTLY_OPTIONS=-nrt
export VERSION="${LUMARIS_VERSION:-lumaris-riscv64}"

export DMAKE_MODE=parallel
export DMAKE_MAX_JOBS="${DMAKE_MAX_JOBS:-4}"

native_gcc=${LUMARIS_NATIVE_GCC:-/usr/gcc/10}
export i386_PRIMARY_CC="gcc10,$native_gcc/bin/gcc,gnu"
export i386_PRIMARY_CCC="gcc10,$native_gcc/bin/g++,gnu"
export i386_SHADOW_CCS=
export i386_SHADOW_CCCS=

export riscv64_GNUC_ROOT="$LUMARIS_CROSS"
gcc_version=$("$tool_prefix-gcc" -dumpversion) || return 1
export riscv64_PRIMARY_CC="gcc${gcc_version%%.*},$tool_prefix-gcc,gnu"
export riscv64_PRIMARY_CCC="gcc${gcc_version%%.*},$tool_prefix-g++,gnu"
export riscv64_SHADOW_CCS=
export riscv64_SHADOW_CCCS=
export GLD="$tool_prefix-ld"
export OBJCOPY="$tool_prefix-objcopy"
export OBJDUMP="$tool_prefix-objdump"
export ANSI_CPP="$tool_prefix-cpp"
if [[ -n ${LUMARIS_SYSROOT:-} ]]; then
	export ADJUNCT_PROTO="$LUMARIS_SYSROOT"
fi
