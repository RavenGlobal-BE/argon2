/*
 * Argon2 BlaMka round on ARMv8 NEON (AArch64) intrinsics.
 *
 * The 16 uint64 words of one BLAKE2b round live in 8 128-bit registers:
 *   A0=(v0,v1) A1=(v2,v3) B0=(v4,v5) B1=(v6,v7)
 *   C0=(v8,v9) C1=(v10,v11) D0=(v12,v13) D1=(v14,v15)
 * so each G step handles two columns (or two diagonals) at once.
 *
 * Tuning notes (measured on Apple M2):
 *  - fBlaMka uses two UMLAL instead of UMULL + SHL + ADD.
 *  - 24- and 16-bit rotations use one table lookup (TBL) instead of SHL + SRI.
 *
 * Licensed like the rest of this directory: CC0 1.0 or Apache 2.0.
 */
#ifndef BLAKE_ROUND_MKA_NEON_H
#define BLAKE_ROUND_MKA_NEON_H
#include <arm_neon.h>

#define AI static inline __attribute__((always_inline))

/* fBlaMka(x,y) = x + y + 2*lo32(x)*lo32(y) */
AI uint64x2_t fbm(uint64x2_t x, uint64x2_t y) {
    uint32x2_t lx = vmovn_u64(x), ly = vmovn_u64(y);
    uint64x2_t z = vaddq_u64(x, y);
    z = vmlal_u32(z, lx, ly);
    return vmlal_u32(z, lx, ly);
}

#define ror_sri(x, n) vsriq_n_u64(vshlq_n_u64((x), 64 - (n)), (x), (n))
AI uint64x2_t ror32(uint64x2_t x) { return vreinterpretq_u64_u32(vrev64q_u32(vreinterpretq_u32_u64(x))); }
AI uint64x2_t ror24(uint64x2_t x) {
    static const uint8_t idx[16] = {3,4,5,6,7,0,1,2, 11,12,13,14,15,8,9,10};
    return vreinterpretq_u64_u8(vqtbl1q_u8(vreinterpretq_u8_u64(x), vld1q_u8(idx)));
}
AI uint64x2_t ror16(uint64x2_t x) {
    static const uint8_t idx[16] = {2,3,4,5,6,7,0,1, 10,11,12,13,14,15,8,9};
    return vreinterpretq_u64_u8(vqtbl1q_u8(vreinterpretq_u8_u64(x), vld1q_u8(idx)));
}
AI uint64x2_t ror63(uint64x2_t x) { return ror_sri(x, 63); }

#define G1(A0,B0,C0,D0,A1,B1,C1,D1) do { \
  A0=fbm(A0,B0); A1=fbm(A1,B1); D0=veorq_u64(D0,A0); D1=veorq_u64(D1,A1); D0=ror32(D0); D1=ror32(D1); \
  C0=fbm(C0,D0); C1=fbm(C1,D1); B0=veorq_u64(B0,C0); B1=veorq_u64(B1,C1); B0=ror24(B0); B1=ror24(B1); } while(0)
#define G2(A0,B0,C0,D0,A1,B1,C1,D1) do { \
  A0=fbm(A0,B0); A1=fbm(A1,B1); D0=veorq_u64(D0,A0); D1=veorq_u64(D1,A1); D0=ror16(D0); D1=ror16(D1); \
  C0=fbm(C0,D0); C1=fbm(C1,D1); B0=veorq_u64(B0,C0); B1=veorq_u64(B1,C1); B0=ror63(B0); B1=ror63(B1); } while(0)
#define DIAG(A0,B0,C0,D0,A1,B1,C1,D1) do { uint64x2_t t0,t1; \
  t0=vextq_u64(B0,B1,1); t1=vextq_u64(B1,B0,1); B0=t0; B1=t1; t0=C0; C0=C1; C1=t0; \
  t0=vextq_u64(D0,D1,1); t1=vextq_u64(D1,D0,1); D0=t1; D1=t0; } while(0)
#define UNDIAG(A0,B0,C0,D0,A1,B1,C1,D1) do { uint64x2_t t0,t1; \
  t0=vextq_u64(B1,B0,1); t1=vextq_u64(B0,B1,1); B0=t0; B1=t1; t0=C0; C0=C1; C1=t0; \
  t0=vextq_u64(D0,D1,1); t1=vextq_u64(D1,D0,1); D0=t0; D1=t1; } while(0)
#define ROUND(a0,a1,b0,b1,c0,c1,d0,d1) do { \
  G1(a0,b0,c0,d0,a1,b1,c1,d1); G2(a0,b0,c0,d0,a1,b1,c1,d1); DIAG(a0,b0,c0,d0,a1,b1,c1,d1); \
  G1(a0,b0,c0,d0,a1,b1,c1,d1); G2(a0,b0,c0,d0,a1,b1,c1,d1); UNDIAG(a0,b0,c0,d0,a1,b1,c1,d1); } while(0)


#endif
