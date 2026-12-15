#!/usr/bin/env bash
#
# mayhem/build.sh — build ArmorPaint's file-import parsers as libFuzzer targets, plus the self-test.
#
# ArmorPaint's official build (amake) only produces the Vulkan/X11 GUI app, which cannot run in a
# fuzz container. Its parsers are self-contained C files in base/sources (iron engine) and
# paint/plugins, so this compiles those files unmodified, instrumented with $SANITIZER_FLAGS, into
# libiron_fuzz.a, and links each harness against it plus mayhem/harnesses/stubs.c (the GPU/console
# hooks). The Vulkan headers (libvulkan-dev, headers only) are needed because iron_gpu.h includes them.
#
# Outputs: /mayhem/mayhem/out/fuzz_<name> (libFuzzer), fuzz_<name>-standalone (run-once reproducer),
# and selftest + minic_tests (normal flags) for mayhem/test.sh. Build dirs mayhem/build-*/ are gitignored upstream
# (**/build*/).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${AR:=llvm-ar}"
command -v "$AR" >/dev/null 2>&1 || AR=ar
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
B="$SRC/base/sources"
P="$SRC/paint/plugins"
H="$SRC/mayhem/harnesses"
OUT="$SRC/mayhem/out"
mkdir -p "$OUT"

DEFS="-DIRON_VULKAN -DIRON_AUDIO -I$B"
LIB_SRCS="$B/iron_array.c $B/iron_string.c $B/iron_map.c $B/iron_math.c $B/iron_obj.c $B/iron_json.c
  $B/iron_armpack.c $B/iron_zip.c $B/iron_lz4.c $B/iron_image.c $B/iron_ttf.c $B/iron_ogg.c
  $B/backends/posix_thread.c
  $P/io_gltf/io_gltf.c $P/io_fbx/io_fbx.c $P/io_psd/io_psd.c $P/io_exr/io_exr.c $P/io_tiff/io_tiff.c $P/io_svg/io_svg.c"
TARGETS="gltf fbx obj armpack image psd exr tiff svg ttf ogg json lz4 inflate"

# build_lib <dir> <cflags...>: compile the parsers into <dir>/libiron_fuzz.a (rebuilt every run).
build_lib() {
  local dir="$1"; shift
  rm -rf "$dir"; mkdir -p "$dir"
  local objs=() cmds=() s o
  for s in $LIB_SRCS; do
    o="$dir/$(echo "${s#"$SRC"/}" | tr '/' '_').o"
    objs+=("$o")
    cmds+=("$CC $* -c $s -o $o")
  done
  printf '%s\n' "${cmds[@]}" | xargs -P "$MAYHEM_JOBS" -I{} sh -c '{}'
  "$AR" rcs "$dir/libiron_fuzz.a" "${objs[@]}"
}

# 1) Fuzz build: the parsers instrumented (sanitizers + libFuzzer coverage), DWARF 3.
#    Two UBSan checks are relaxed because the iron code relies on them by design and they fire on
#    nearly every input, hiding everything else: `alignment` (armpack/exr/psd read and write
#    multi-byte fields with unaligned *(int32_t *) casts) and `shift-base` (big-endian readers such
#    as io_psd.c psd_r32 shift a promoted byte into the sign bit). ASan and the rest of UBSan halt.
RELAX=""
case "$SANITIZER_FLAGS" in *undefined*) RELAX="-fno-sanitize=alignment,shift-base" ;; esac
FUZZ_CFLAGS="-O1 $SANITIZER_FLAGS $RELAX $DEBUG_FLAGS -fsanitize=fuzzer-no-link $DEFS -w"
# shellcheck disable=SC2086
build_lib "$SRC/mayhem/build-fuzz" $FUZZ_CFLAGS
L="$SRC/mayhem/build-fuzz/libiron_fuzz.a"
# shellcheck disable=SC2086
$CC $FUZZ_CFLAGS -c "$H/stubs.c" -o "$SRC/mayhem/build-fuzz/stubs.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$SRC/mayhem/build-fuzz/lsan_off.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$SRC/mayhem/build-fuzz/standalone_main.o"
EXTRA="$SRC/mayhem/build-fuzz/stubs.o $SRC/mayhem/build-fuzz/lsan_off.o"

# 2) Each harness twice: libFuzzer binary and run-once standalone reproducer.
for t in $TARGETS; do
  # shellcheck disable=SC2086
  $CC $FUZZ_CFLAGS $LIB_FUZZING_ENGINE "$H/fuzz_$t.c" $EXTRA "$L" -lm -lpthread -o "$OUT/fuzz_$t"
  # shellcheck disable=SC2086
  $CC $FUZZ_CFLAGS "$H/fuzz_$t.c" "$SRC/mayhem/build-fuzz/standalone_main.o" $EXTRA "$L" -lm -lpthread -o "$OUT/fuzz_$t-standalone"
done

# 3) Self-test with normal flags (no sanitizers): known inputs -> known decoded values.
# shellcheck disable=SC2086
build_lib "$SRC/mayhem/build-test" -O1 $DEFS -w $COVERAGE_FLAGS
# shellcheck disable=SC2086
$CC -O1 $DEFS -w $COVERAGE_FLAGS -I"$H" "$SRC/mayhem/selftest.c" "$H/stubs.c" "$SRC/mayhem/build-test/libiron_fuzz.a" -lm -lpthread -o "$OUT/selftest"

# 4) Upstream's own test suite: the minic script interpreter's cases (base/tools/minic/minic_tests.c,
#    only compiled without NDEBUG), run by mayhem/minic_test_main.c. Normal flags, no NDEBUG.
M="$SRC/base/tools/minic"
# shellcheck disable=SC2086
$CC -O1 -w $COVERAGE_FLAGS -I"$M" "$M/minic.c" "$M/minic_tests.c" "$SRC/mayhem/minic_test_main.c" -lm -o "$OUT/minic_tests"

echo "built: $(cd "$OUT" && ls | tr '\n' ' ')"
