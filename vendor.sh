#!/bin/sh
# Re-creates csrc/ from upstream phc-winner-argon2 (pinned commit) and applies the two
# header patches. Does NOT touch our own files: csrc/opt_neon_head.c, csrc/blake2/blamka-round-neon.h.
set -eu
COMMIT=f57e61e19229e23c4445b85494dbf7c07de721cb
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
git clone -q https://github.com/P-H-C/phc-winner-argon2.git "$tmp/a"
git -C "$tmp/a" checkout -q $COMMIT
mkdir -p "$here/csrc/blake2" "$here/csrc/include"
for f in core.c core.h argon2.c thread.c thread.h encoding.c encoding.h ref.c; do cp "$tmp/a/src/$f" "$here/csrc/$f"; done
for f in blake2.h blake2-impl.h blake2b.c blamka-round-ref.h; do cp "$tmp/a/src/blake2/$f" "$here/csrc/blake2/$f"; done
cp "$tmp/a/include/argon2.h" "$here/csrc/include/argon2.h"
cp "$tmp/a/LICENSE" "$here/csrc/LICENSE"
# Patch: behave like x/crypto for edge-case parameters. x/crypto accepts any salt length,
# 1-byte outputs and memory < 8*threads (it hashes the memory value as given, then clamps the
# real allocation up to 8*threads blocks -- which is also what argon2.c does after validation).
sed -i.bak 's/#define ARGON2_MIN_OUTLEN UINT32_C(4)/#define ARGON2_MIN_OUTLEN UINT32_C(1)/; s/#define ARGON2_MIN_SALT_LENGTH UINT32_C(8)/#define ARGON2_MIN_SALT_LENGTH UINT32_C(0)/' "$here/csrc/include/argon2.h"
sed -i.bak 's/#define ARGON2_MIN_MEMORY (2 \* ARGON2_SYNC_POINTS)/#define ARGON2_MIN_MEMORY UINT32_C(1)/' "$here/csrc/include/argon2.h"
rm -f "$here/csrc/include/argon2.h.bak"
sed -i.bak 's/if (context->m_cost < 8 \* context->lanes) {/if (0) { \/* patched: x\/crypto compatibility, see vendor.sh *\//' "$here/csrc/core.c"
rm -f "$here/csrc/core.c.bak"
# opt_neon.c = our NEON fill_block (opt_neon_head.c) + upstream ref.c from next_addresses() onward
{ cat "$here/csrc/opt_neon_head.c"; sed -n '/^static void next_addresses/,$p' "$here/csrc/ref.c"; } > "$here/csrc/opt_neon.c"
echo "vendored upstream $COMMIT"
