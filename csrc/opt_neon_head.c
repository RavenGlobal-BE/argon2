/*
 * Argon2 - AArch64 NEON implementation of the block compression function.
 *
 * Derived from the reference ref.c: only fill_block() is replaced; the
 * segment filling / indexing logic below it is unchanged upstream code.
 *
 * You may use this work under the terms of a Creative Commons CC0 1.0
 * License/Waiver or the Apache Public License 2.0, at your option.
 */

#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "argon2.h"
#include "core.h"

#include "blake2/blamka-round-neon.h"
#include "blake2/blake2-impl.h"
#include "blake2/blake2.h"

/*
 * next_block = P(prev ^ ref) ^ prev ^ ref [^ next_block if with_xor].
 * The initial XOR is fused into the column pass loads and the final XOR into
 * the row pass stores, so the only intermediate buffer is one 1 KiB array.
 * Aliasing is safe (next_block may equal ref_block): every output pair is
 * read and written at the same position, and nothing is written before the
 * row pass.
 */
#define LD(p) vld1q_u64(p)
#define ST(p,v) vst1q_u64((p),(v))

AI void fill_impl(const block *prev_block, const block *ref_block, block *next_block, const int with_xor) {
    uint64x2_t state[ARGON2_OWORDS_IN_BLOCK];
    const uint64_t *pr = prev_block->v, *rf = ref_block->v;
    uint64_t *nx = next_block->v;
    unsigned i;
    /* columns, with ref^prev folded into the loads */
    for (i = 0; i < 8; ++i) {
        const uint64_t *r = rf + 16 * i, *p = pr + 16 * i;
        uint64x2_t a0 = veorq_u64(LD(r+0), LD(p+0)),  a1 = veorq_u64(LD(r+2), LD(p+2));
        uint64x2_t b0 = veorq_u64(LD(r+4), LD(p+4)),  b1 = veorq_u64(LD(r+6), LD(p+6));
        uint64x2_t c0 = veorq_u64(LD(r+8), LD(p+8)),  c1 = veorq_u64(LD(r+10), LD(p+10));
        uint64x2_t d0 = veorq_u64(LD(r+12), LD(p+12)), d1 = veorq_u64(LD(r+14), LD(p+14));
        ROUND(a0,a1,b0,b1,c0,c1,d0,d1);
        state[8*i+0]=a0; state[8*i+1]=a1; state[8*i+2]=b0; state[8*i+3]=b1;
        state[8*i+4]=c0; state[8*i+5]=c1; state[8*i+6]=d0; state[8*i+7]=d1;
    }
    /* rows, with the final  ^ (ref^prev[^next]) folded into the stores */
    for (i = 0; i < 8; ++i) {
        uint64x2_t a0=state[i], a1=state[i+8], b0=state[i+16], b1=state[i+24];
        uint64x2_t c0=state[i+32], c1=state[i+40], d0=state[i+48], d1=state[i+56];
        ROUND(a0,a1,b0,b1,c0,c1,d0,d1);
#define FIN(k, reg) do { unsigned o = 2*(i + 8*(k)); \
        uint64x2_t r_ = veorq_u64(LD(rf+o), LD(pr+o)); \
        if (with_xor) r_ = veorq_u64(r_, LD(nx+o)); \
        ST(nx+o, veorq_u64(r_, reg)); } while(0)
        FIN(0,a0); FIN(1,a1); FIN(2,b0); FIN(3,b1); FIN(4,c0); FIN(5,c1); FIN(6,d0); FIN(7,d1);
    }
}
static void fill_block(const block *prev_block, const block *ref_block, block *next_block, int with_xor) {
    if (with_xor) fill_impl(prev_block, ref_block, next_block, 1);
    else          fill_impl(prev_block, ref_block, next_block, 0);
}
