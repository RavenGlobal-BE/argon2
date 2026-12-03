//go:build cgo && arm64 && !purego

// Package argon2 is a drop-in replacement for the Key and IDKey functions
// of golang.org/x/crypto/argon2 that calls the Argon2 reference C library
// through cgo, with the block compression function implemented in ARMv8 NEON.
//
// On every other build (no cgo, not arm64, or -tags purego) the package
// transparently forwards to golang.org/x/crypto/argon2, so it is safe to
// import unconditionally.
package argon2

/*
#cgo CFLAGS: -O3 -I${SRCDIR}/csrc -I${SRCDIR}/csrc/include
#cgo linux LDFLAGS: -lpthread
#include "argon2.h"
*/
import "C"

import (
	"fmt"
	"unsafe"
)

// Accelerated reports whether this build calls into the C/NEON implementation.
const Accelerated = true

// Key derives a key using Argon2i (version 1.3). Parameters and result are
// identical to argon2.Key in golang.org/x/crypto.
func Key(password, salt []byte, time, memory uint32, threads uint8, keyLen uint32) []byte {
	return derive(C.Argon2_i, password, salt, time, memory, threads, keyLen)
}

// IDKey derives a key using Argon2id (version 1.3). Parameters and result are
// identical to argon2.IDKey in golang.org/x/crypto.
func IDKey(password, salt []byte, time, memory uint32, threads uint8, keyLen uint32) []byte {
	return derive(C.Argon2_id, password, salt, time, memory, threads, keyLen)
}

func derive(typ C.argon2_type, password, salt []byte, time, memory uint32, threads uint8, keyLen uint32) []byte {
	// Same argument handling as x/crypto/argon2.deriveKey.
	if time < 1 {
		panic("argon2: number of rounds too small")
	}
	if threads < 1 {
		panic("argon2: parallelism degree too low")
	}
	if keyLen < 1 {
		panic("argon2: output length too small")
	}
	// Memory below 8*threads KiB is not clamped here: like x/crypto, the C code hashes the
	// value as given and only then raises the real allocation to 8*threads blocks.

	var pwdPtr, saltPtr unsafe.Pointer
	if len(password) > 0 {
		pwdPtr = unsafe.Pointer(&password[0])
	}
	if len(salt) > 0 {
		saltPtr = unsafe.Pointer(&salt[0])
	}
	out := make([]byte, keyLen)

	rc := C.argon2_hash(
		C.uint32_t(time), C.uint32_t(memory), C.uint32_t(threads),
		pwdPtr, C.size_t(len(password)),
		saltPtr, C.size_t(len(salt)),
		unsafe.Pointer(&out[0]), C.size_t(keyLen),
		nil, 0,
		typ, C.ARGON2_VERSION_13,
	)
	if rc != C.ARGON2_OK {
		panic(fmt.Sprintf("argon2: %s (code %d)", C.GoString(C.argon2_error_message(rc)), int(rc)))
	}
	return out
}
