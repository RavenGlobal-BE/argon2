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
static void next_addresses(block *address_block, block *input_block,
                           const block *zero_block) {
    input_block->v[6]++;
    fill_block(zero_block, input_block, address_block, 0);
    fill_block(zero_block, address_block, address_block, 0);
}

void fill_segment(const argon2_instance_t *instance,
                  argon2_position_t position) {
    block *ref_block = NULL, *curr_block = NULL;
    block address_block, input_block, zero_block;
    uint64_t pseudo_rand, ref_index, ref_lane;
    uint32_t prev_offset, curr_offset;
    uint32_t starting_index;
    uint32_t i;
    int data_independent_addressing;

    if (instance == NULL) {
        return;
    }

    data_independent_addressing =
        (instance->type == Argon2_i) ||
        (instance->type == Argon2_id && (position.pass == 0) &&
         (position.slice < ARGON2_SYNC_POINTS / 2));

    if (data_independent_addressing) {
        init_block_value(&zero_block, 0);
        init_block_value(&input_block, 0);

        input_block.v[0] = position.pass;
        input_block.v[1] = position.lane;
        input_block.v[2] = position.slice;
        input_block.v[3] = instance->memory_blocks;
        input_block.v[4] = instance->passes;
        input_block.v[5] = instance->type;
    }

    starting_index = 0;

    if ((0 == position.pass) && (0 == position.slice)) {
        starting_index = 2; /* we have already generated the first two blocks */

        /* Don't forget to generate the first block of addresses: */
        if (data_independent_addressing) {
            next_addresses(&address_block, &input_block, &zero_block);
        }
    }

    /* Offset of the current block */
    curr_offset = position.lane * instance->lane_length +
                  position.slice * instance->segment_length + starting_index;

    if (0 == curr_offset % instance->lane_length) {
        /* Last block in this lane */
        prev_offset = curr_offset + instance->lane_length - 1;
    } else {
        /* Previous block */
        prev_offset = curr_offset - 1;
    }

    for (i = starting_index; i < instance->segment_length;
         ++i, ++curr_offset, ++prev_offset) {
        /*1.1 Rotating prev_offset if needed */
        if (curr_offset % instance->lane_length == 1) {
            prev_offset = curr_offset - 1;
        }

        /* 1.2 Computing the index of the reference block */
        /* 1.2.1 Taking pseudo-random value from the previous block */
        if (data_independent_addressing) {
            if (i % ARGON2_ADDRESSES_IN_BLOCK == 0) {
                next_addresses(&address_block, &input_block, &zero_block);
            }
            pseudo_rand = address_block.v[i % ARGON2_ADDRESSES_IN_BLOCK];
        } else {
            pseudo_rand = instance->memory[prev_offset].v[0];
        }

        /* 1.2.2 Computing the lane of the reference block */
        ref_lane = ((pseudo_rand >> 32)) % instance->lanes;

        if ((position.pass == 0) && (position.slice == 0)) {
            /* Can not reference other lanes yet */
            ref_lane = position.lane;
        }

        /* 1.2.3 Computing the number of possible reference block within the
         * lane.
         */
        position.index = i;
        ref_index = index_alpha(instance, &position, pseudo_rand & 0xFFFFFFFF,
                                ref_lane == position.lane);

        /* 2 Creating a new block */
        ref_block =
            instance->memory + instance->lane_length * ref_lane + ref_index;
        curr_block = instance->memory + curr_offset;
        if (ARGON2_VERSION_10 == instance->version) {
            /* version 1.2.1 and earlier: overwrite, not XOR */
            fill_block(instance->memory + prev_offset, ref_block, curr_block, 0);
        } else {
            if(0 == position.pass) {
                fill_block(instance->memory + prev_offset, ref_block,
                           curr_block, 0);
            } else {
                fill_block(instance->memory + prev_offset, ref_block,
                           curr_block, 1);
            }
        }
    }
}
