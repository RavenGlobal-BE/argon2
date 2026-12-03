# argon2

A drop-in replacement for `Key` and `IDKey` from `golang.org/x/crypto/argon2` that is
**1.3x-1.7x faster on ARM64** (measured on an Apple M2). It calls the Argon2 reference C
implementation through cgo, with the block function written in ARMv8 NEON. On every other
platform it forwards to `golang.org/x/crypto/argon2`, so the same import works everywhere and
produces byte-for-byte identical hashes.

## Install

```sh
go get github.com/RavenGlobal-BE/argon2@v0.59.0
```

Requires Go 1.26 or newer. If the repository is private, set `GOPRIVATE=github.com/RavenGlobal-BE/*`
on every machine and CI runner that fetches it.

## Use it in your Go project

Replace the import of `golang.org/x/crypto/argon2` with this package. The package is also named
`argon2`, so the rest of your code does not change:

```go
// before
import "golang.org/x/crypto/argon2"

// after
import "github.com/RavenGlobal-BE/argon2"
```

Complete example:

```go
package main

import (
	"crypto/rand"
	"crypto/subtle"
	"fmt"

	"github.com/RavenGlobal-BE/argon2"
)

func main() {
	salt := make([]byte, 16)
	if _, err := rand.Read(salt); err != nil {
		panic(err)
	}

	// Argon2id: time=3 passes, memory=64 MiB (the value is in KiB), threads=2, 32-byte key.
	hash := argon2.IDKey([]byte("correct horse battery staple"), salt, 3, 64*1024, 2, 32)

	// To verify, derive again with the same salt and parameters and compare in constant time.
	again := argon2.IDKey([]byte("correct horse battery staple"), salt, 3, 64*1024, 2, 32)
	fmt.Println(subtle.ConstantTimeCompare(hash, again) == 1) // true
}
```

- `IDKey` is Argon2id (recommended for passwords), `Key` is Argon2i. Both use Argon2 version 1.3
  and take the same arguments as in `x/crypto`: `(password, salt, time, memory, threads, keyLen)`.
- Like `x/crypto`, they panic on invalid parameters (`time < 1`, `threads < 1`, `keyLen < 1`).
- **Existing hashes keep working.** Output is identical to `x/crypto` for the same inputs, so hashes
  you already stored still verify and you do not need to rehash anything.
- If you also use `golang.org/x/crypto/argon2` in the same file, give one of the imports an alias,
  for example `xargon2 "golang.org/x/crypto/argon2"`.

## Which implementation do I get?

| Build | Implementation |
|---|---|
| `GOARCH=arm64` with cgo (the default for native builds with a C compiler) | C reference code with NEON |
| anything else (amd64, `CGO_ENABLED=0`, or `-tags purego`) | `golang.org/x/crypto/argon2` |

`argon2.Accelerated` is `true` only in the first case, so you can log it at startup.

On ARM64 with cgo the build needs a C compiler (clang or gcc):

- Official `golang:` Docker images (Debian) include gcc. On Alpine, run `apk add build-base`.
- Cross-compiling for ARM64 from another machine needs a cross compiler, for example
  `CGO_ENABLED=1 GOOS=linux GOARCH=arm64 CC=aarch64-linux-gnu-gcc go build`.
- To avoid cgo entirely, build with `CGO_ENABLED=0` or `-tags purego`.

## Versioning

Release tags mirror the `golang.org/x/crypto` release this module was tested against: `v0.59.0`
was tested against `x/crypto` v0.59.0. A fix to this package's own code between `x/crypto`
releases gets a patch bump (for example `v0.59.1`).

## Benchmarks

Apple M2 (MacBook Air, 8 threads), Go 1.27.4, cgo with the Apple clang toolchain.
Run with `go test -bench IDKey -benchtime 2s -count 3 ./...`; the table shows the median of
3 runs, in milliseconds per hash (lower is better). Each speedup is computed against the
`x/crypto` time measured in the same run, since the pure-Go numbers drift by a few percent
between runs.

| Parameters (Argon2id) | x/crypto (pure Go) | this package, NEON | speedup | portable C (`-tags argon2ref`) | speedup |
|---|---|---|---|---|---|
| time=1, 64 MiB, 1 thread | 41.4 ms | 27.7 ms | 1.5x | 26.0 ms | 1.6x |
| time=3, 64 MiB, 4 threads | 37.2 ms | 28.4 ms | 1.3x | 26.1 ms | 1.4x |
| time=2, 19 MiB, 1 thread (OWASP-style) | 22.3 ms | 13.1 ms | 1.7x | 13.2 ms | 1.7x |

What to take from this:

- The speedup over `x/crypto` is about 1.3x-1.7x on an M2.
- On this machine the NEON code and the portable C are within about 5% of each other
  (Apple clang already compiles the plain C well), so most of the gain comes from running the
  reference C code instead of Go, not from the hand-written NEON.
- With gcc the NEON code helps more: in a Linux VM on the same M2, calling the C core directly
  (64 MiB, 1 thread, best of runs) it took about 30 ms against about 37 ms for the portable C.
- The 4-thread case varies more from run to run (26-30 ms for NEON).
- Not measured: other ARM64 CPUs (Graviton, Cortex, ...). Benchmark on your target hardware.
- On AMD64 the package forwards to `x/crypto` (which uses SSE4.1 assembly), so there is no
  speedup there.

## Correctness

`go test ./...` compares `Key` and `IDKey` against `golang.org/x/crypto/argon2` for many
combinations of time, memory (including values below 8 KiB per thread), threads, output
length, and empty/long passwords and salts. Outputs are byte-for-byte identical, so existing
hashes keep verifying. Tested against x/crypto v0.59.0 on an Apple M2 and under qemu arm64.

## Changes to the upstream C code

`./vendor.sh` copies the reference sources from phc-winner-argon2 at a pinned commit and then:

- allows any salt length and output lengths from 1 byte (`ARGON2_MIN_SALT_LENGTH` 0,
  `ARGON2_MIN_OUTLEN` 1), like x/crypto;
- removes the upstream rejection of `memory < 8 * threads` (and lowers `ARGON2_MIN_MEMORY`),
  because x/crypto hashes the memory value as given and only then rounds the real allocation
  up; the C code already does the same after validation;
- builds `csrc/opt_neon.c` from `csrc/opt_neon_head.c` (our NEON `fill_block`) plus the
  unchanged tail of upstream `ref.c`.
## Credits and license

The C implementation is the Argon2 reference implementation by Daniel Dinu, Dmitry Khovratovich,
Jean-Philippe Aumasson and Samuel Neves: https://github.com/P-H-C/phc-winner-argon2
(vendored at commit `f57e61e19229e23c4445b85494dbf7c07de721cb`, see `vendor.sh`).
It is dual-licensed CC0 1.0 / Apache 2.0; the license text is in `csrc/LICENSE`. Our changes to it
are listed under "Changes to the upstream C code" below.

## Building and testing from source

Needs: Go >= 1.23, a C compiler (clang or gcc), CGO_ENABLED=1.

    go mod tidy                 # fetches golang.org/x/crypto, creates go.sum
    go test -v ./...            # compares against x/crypto - MUST pass before use
    go test -bench IDKey ./...  # NEON vs pure Go
    go test -bench IDKey -tags argon2ref ./...   # portable C instead of NEON (A/B)

Native build on Apple Silicon / Linux arm64: nothing special, `go build` is enough
(Apple Silicon: `xcode-select --install` for clang).

Cross-compile from x86 Linux:

    sudo apt install gcc-aarch64-linux-gnu qemu-user libc6-dev-arm64-cross
    GOOS=linux GOARCH=arm64 CGO_ENABLED=1 CC=aarch64-linux-gnu-gcc go build ./...
    GOARCH=arm64 CGO_ENABLED=1 CC=aarch64-linux-gnu-gcc go test -c -o neon.test .
    QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64 ./neon.test -test.v

(qemu proves correctness only; its timings mean nothing.)

Check which path you got: `argon2.Accelerated` is true only for cgo+arm64 builds.
