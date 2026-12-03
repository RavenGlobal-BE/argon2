//go:build cgo && arm64 && argon2ref

package argon2

// Build with -tags argon2ref to compile the portable C block function instead
// of NEON, for A/B benchmarking.

/*
#cgo CFLAGS: -DARGON2_FORCE_REF
*/
import "C"
