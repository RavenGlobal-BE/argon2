# argon2

Drop-in `Key` / `IDKey` (same signatures as golang.org/x/crypto/argon2) that call the
Argon2 reference C code through cgo, with the block function written in ARMv8 NEON.
On anything that is not `cgo && arm64` (or with `-tags purego`) it forwards to x/crypto.

## Build it yourself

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

## How it fits together

- `argon2_arm64_cgo.go`   cgo wrapper -> argon2_hash() from the C library (build: cgo && arm64 && !purego)
- `argon2_fallback.go`    forwards to x/crypto otherwise
- `argon2_forceref.go`    `-tags argon2ref`: defines ARGON2_FORCE_REF to disable NEON
- `unity_arm64.c`         one translation unit that #includes csrc/*.c (cgo only compiles .c files
                          in the package dir). Picks csrc/opt_neon.c if __ARM_NEON, else csrc/ref.c
- `csrc/opt_neon.c`       fill_block() in NEON; everything else is upstream ref.c unchanged
- `csrc/blake2/blamka-round-neon.h`  the BlaMka round on 8 x uint64x2_t registers
- `csrc/` rest            upstream phc-winner-argon2, refreshed with `./vendor.sh` (pinned commit)

## Known state

Against x/crypto, some tiny-memory parameter sets (memory 1 or 8 KiB with 4 threads) were
failing under qemu when this was packaged; cause not yet determined. Run the tests on real
hardware and investigate failures before relying on this.
# argon2
