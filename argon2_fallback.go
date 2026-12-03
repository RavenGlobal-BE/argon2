//go:build !(cgo && arm64) || purego

// Package argon2: portable fallback, see argon2_arm64_cgo.go.
package argon2

import xargon2 "golang.org/x/crypto/argon2"

// Accelerated reports whether this build calls into the C/NEON implementation.
const Accelerated = false

// Key derives a key using Argon2i (version 1.3).
func Key(password, salt []byte, time, memory uint32, threads uint8, keyLen uint32) []byte {
	return xargon2.Key(password, salt, time, memory, threads, keyLen)
}

// IDKey derives a key using Argon2id (version 1.3).
func IDKey(password, salt []byte, time, memory uint32, threads uint8, keyLen uint32) []byte {
	return xargon2.IDKey(password, salt, time, memory, threads, keyLen)
}
