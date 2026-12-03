//go:build cgo && !purego

/*
 * Single translation unit for the vendored Argon2 C sources, so that cgo
 * compiles them from this one file (cgo only builds .c files that sit in the
 * Go package directory, not in subdirectories).
 *
 * The block compression function is chosen at build time:
 *   - AArch64 NEON (opt_neon.c) when __ARM_NEON is available,
 *   - the portable reference implementation (ref.c) otherwise, or when built
 *     with -DARGON2_FORCE_REF (go build -tags argon2ref).
 */
#include "csrc/core.c"
#include "csrc/argon2.c"
#include "csrc/encoding.c"
#include "csrc/thread.c"
#include "csrc/blake2/blake2b.c"

#if defined(__ARM_NEON) && defined(__aarch64__) && !defined(ARGON2_FORCE_REF)
#include "csrc/opt_neon.c"
#else
#include "csrc/ref.c"
#endif
