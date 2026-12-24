// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SHA-256 block compression, portable and with CPU instructions (see
// sha256_blocks.hpp). The instruction forms keep the message schedule in
// four 128-bit registers of four words each and run four rounds per step,
// as the Intel SHA extensions and the Armv8 SHA2 instructions are designed
// to be used. The portable rounds rename the working variables instead of
// moving them; on x86 without the SHA extensions the vector form computes
// the schedule four words at a time.
//
// Owner: PDK (openspec/changes/m1-core-viewer/design.md, D2).

#include "sha256_blocks.hpp"

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#define HEFESTO_SHA256_X86 1
#include <cpuid.h>
#include <immintrin.h>
#elif defined(__aarch64__) && defined(__ARM_FEATURE_SHA2)
#define HEFESTO_SHA256_ARM 1
#include <arm_neon.h>
#endif

namespace hefesto::pdk::detail {

namespace {

constexpr std::array<std::uint32_t, 64> kRound = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

constexpr std::uint32_t rotr(std::uint32_t x, int n) noexcept {
  return (x >> n) | (x << (32 - n));
}

constexpr std::uint32_t small_sigma0(std::uint32_t x) noexcept {
  return rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3);
}

constexpr std::uint32_t small_sigma1(std::uint32_t x) noexcept {
  return rotr(x, 17) ^ rotr(x, 19) ^ (x >> 10);
}

constexpr std::uint32_t big_sigma0(std::uint32_t x) noexcept {
  return rotr(x, 2) ^ rotr(x, 13) ^ rotr(x, 22);
}

constexpr std::uint32_t big_sigma1(std::uint32_t x) noexcept {
  return rotr(x, 6) ^ rotr(x, 11) ^ rotr(x, 25);
}

/// The working variables a..h of FIPS 180-4 section 6.2.2.
struct Working {
  std::uint32_t a, b, c, d, e, f, g, h;
};

/// One round, with the variables passed in their roles for this round: it
/// writes the new e into `d` and the new a into `h`, so that the next round
/// only renames (h, a, b, ..., g) instead of moving eight words. `bc` is
/// b ^ c on entry and a ^ b (the next round's b ^ c) on return, which makes
/// Maj(a, b, c) = b ^ ((a ^ b) & (b ^ c)) two operations.
[[gnu::always_inline]] inline void round(std::uint32_t a, std::uint32_t b, [[maybe_unused]] std::uint32_t c,
                                         std::uint32_t& d, std::uint32_t e, std::uint32_t f, std::uint32_t g,
                                         std::uint32_t& h, std::uint32_t kw, std::uint32_t& bc) noexcept {
  const std::uint32_t t1 = h + big_sigma1(e) + (g ^ (e & (f ^ g))) + kw;
  const std::uint32_t ab = a ^ b;
  d += t1;
  h = t1 + big_sigma0(a) + (b ^ (ab & bc));
  bc = ab;
}

/// The 64 rounds over `kw` (each schedule word plus its round constant),
/// eight per step: after eight renamings the roles are back where they began.
[[gnu::always_inline]] inline void rounds(Sha256State& state, const std::uint32_t* kw) noexcept {
  // NOLINTBEGIN(*-pointer-arithmetic)
  Working v{state[0], state[1], state[2], state[3], state[4], state[5], state[6], state[7]};
  std::uint32_t bc = v.b ^ v.c;
  // Fully unrolled: constant offsets into kw and no loop counter competing
  // for registers.
#pragma GCC unroll 8
  for (std::size_t i = 0; i < 64; i += 8, kw += 8) {
    round(v.a, v.b, v.c, v.d, v.e, v.f, v.g, v.h, kw[0], bc);
    round(v.h, v.a, v.b, v.c, v.d, v.e, v.f, v.g, kw[1], bc);
    round(v.g, v.h, v.a, v.b, v.c, v.d, v.e, v.f, kw[2], bc);
    round(v.f, v.g, v.h, v.a, v.b, v.c, v.d, v.e, kw[3], bc);
    round(v.e, v.f, v.g, v.h, v.a, v.b, v.c, v.d, kw[4], bc);
    round(v.d, v.e, v.f, v.g, v.h, v.a, v.b, v.c, kw[5], bc);
    round(v.c, v.d, v.e, v.f, v.g, v.h, v.a, v.b, kw[6], bc);
    round(v.b, v.c, v.d, v.e, v.f, v.g, v.h, v.a, kw[7], bc);
  }
  // NOLINTEND(*-pointer-arithmetic)
  state[0] += v.a;
  state[1] += v.b;
  state[2] += v.c;
  state[3] += v.d;
  state[4] += v.e;
  state[5] += v.f;
  state[6] += v.g;
  state[7] += v.h;
}

void compress_portable(Sha256State& state, const std::uint8_t* block) noexcept {
  std::array<std::uint32_t, 64> w{};
  for (std::size_t i = 0; i < 16; ++i) {
    w[i] = (std::uint32_t{block[4 * i]} << 24) | (std::uint32_t{block[4 * i + 1]} << 16) |
           (std::uint32_t{block[4 * i + 2]} << 8) | std::uint32_t{block[4 * i + 3]};
  }
  for (std::size_t i = 16; i < 64; ++i) {
    w[i] = w[i - 16] + small_sigma0(w[i - 15]) + w[i - 7] + small_sigma1(w[i - 2]);
  }
  for (std::size_t i = 0; i < 64; ++i) {
    w[i] += kRound[i];
  }
  rounds(state, w.data());
}

#if defined(HEFESTO_SHA256_X86)

// NOLINTBEGIN(*-reinterpret-cast, *-pointer-arithmetic): SIMD loads and stores

bool x86_has_sha() noexcept {
  unsigned a = 0;
  unsigned b = 0;
  unsigned c = 0;
  unsigned d = 0;
  if (__get_cpuid(1, &a, &b, &c, &d) == 0) {
    return false;
  }
  const bool ssse3 = (c & (1U << 9U)) != 0;
  const bool sse41 = (c & (1U << 19U)) != 0;
  if (__get_cpuid_count(7, 0, &a, &b, &c, &d) == 0) {
    return false;
  }
  const bool sha = (b & (1U << 29U)) != 0;
  return ssse3 && sse41 && sha;
}

__attribute__((target("sha,sse4.1,ssse3"))) void blocks_x86(Sha256State& state, const std::uint8_t* data,
                                                             std::size_t blocks) noexcept {
  const __m128i byte_swap = _mm_set_epi64x(0x0c0d0e0f08090a0bLL, 0x0405060700010203LL);
  // The state as the instructions want it: ABEF and CDGH.
  __m128i tmp = _mm_shuffle_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(&state[0])), 0xB1);  // CDAB
  __m128i state1 = _mm_shuffle_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(&state[4])), 0x1B);  // EFGH
  __m128i state0 = _mm_alignr_epi8(tmp, state1, 8);  // ABEF
  state1 = _mm_blend_epi16(state1, tmp, 0xF0);       // CDGH
  for (; blocks > 0; --blocks, data += 64) {
    const __m128i abef = state0;
    const __m128i cdgh = state1;
    // The last four groups of four schedule words (a C array: std::array
    // would drop __m128i's alignment attribute, -Wignored-attributes).
    __m128i w[4] = {};  // NOLINT(*-avoid-c-arrays)
    for (std::size_t g = 0; g < 16; ++g) {
      __m128i& x = w[g % 4];
      if (g < 4) {
        x = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data + 16 * g)), byte_swap);
      } else {
        const __m128i next = _mm_add_epi32(_mm_sha256msg1_epu32(x, w[(g + 1) % 4]),
                                           _mm_alignr_epi8(w[(g + 3) % 4], w[(g + 2) % 4], 4));
        x = _mm_sha256msg2_epu32(next, w[(g + 3) % 4]);
      }
      __m128i msg = _mm_add_epi32(x, _mm_loadu_si128(reinterpret_cast<const __m128i*>(&kRound[4 * g])));
      state1 = _mm_sha256rnds2_epu32(state1, state0, msg);
      msg = _mm_shuffle_epi32(msg, 0x0E);
      state0 = _mm_sha256rnds2_epu32(state0, state1, msg);
    }
    state0 = _mm_add_epi32(state0, abef);
    state1 = _mm_add_epi32(state1, cdgh);
  }
  tmp = _mm_shuffle_epi32(state0, 0x1B);           // FEBA
  state1 = _mm_shuffle_epi32(state1, 0xB1);        // DCHG
  state0 = _mm_blend_epi16(tmp, state1, 0xF0);     // DCBA
  state1 = _mm_alignr_epi8(state1, tmp, 8);        // HGFE
  _mm_storeu_si128(reinterpret_cast<__m128i*>(&state[0]), state0);
  _mm_storeu_si128(reinterpret_cast<__m128i*>(&state[4]), state1);
}

bool x86_has_avx_bmi2() noexcept {
  __builtin_cpu_init();
  return __builtin_cpu_supports("avx") != 0 && __builtin_cpu_supports("bmi2") != 0;
}

template <int N>
__attribute__((target("avx,bmi2"))) inline __m128i rotr_x4(__m128i x) noexcept {
  return _mm_or_si128(_mm_srli_epi32(x, N), _mm_slli_epi32(x, 32 - N));
}

__attribute__((target("avx,bmi2"))) inline __m128i small_sigma0_x4(__m128i x) noexcept {
  return _mm_xor_si128(_mm_xor_si128(rotr_x4<7>(x), rotr_x4<18>(x)), _mm_srli_epi32(x, 3));
}

__attribute__((target("avx,bmi2"))) inline __m128i small_sigma1_x4(__m128i x) noexcept {
  return _mm_xor_si128(_mm_xor_si128(rotr_x4<17>(x), rotr_x4<19>(x)), _mm_srli_epi32(x, 10));
}

/// Schedule words t..t+3 from the sixteen before them (w16 = words t-16..t-13,
/// ..., w4 = t-4..t-1). Words t and t+1 need sigma1 of t-2 and t-1; words t+2
/// and t+3 need it of the new t and t+1, so sigma1 is added in two halves
/// (the other half shifted in as zeros, and sigma1(0) = 0).
__attribute__((target("avx,bmi2"))) inline __m128i next_words(__m128i w16, __m128i w12, __m128i w8,
                                                              __m128i w4) noexcept {
  __m128i next =
      _mm_add_epi32(_mm_add_epi32(w16, small_sigma0_x4(_mm_alignr_epi8(w12, w16, 4))), _mm_alignr_epi8(w4, w8, 4));
  next = _mm_add_epi32(next, small_sigma1_x4(_mm_srli_si128(w4, 8)));
  return _mm_add_epi32(next, small_sigma1_x4(_mm_slli_si128(next, 8)));
}

__attribute__((target("avx,bmi2"))) inline __m128i load_words(const std::uint8_t* data, std::size_t group) noexcept {
  const __m128i byte_swap = _mm_set_epi64x(0x0c0d0e0f08090a0bLL, 0x0405060700010203LL);
  return _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data + 16 * group)), byte_swap);
}

/// Stores schedule words 4 * group.. with their round constants added.
__attribute__((target("avx,bmi2"))) inline void store_kw(std::uint32_t* kw, std::size_t group, __m128i words) noexcept {
  const __m128i k = _mm_loadu_si128(reinterpret_cast<const __m128i*>(&kRound[4 * group]));
  _mm_store_si128(reinterpret_cast<__m128i*>(kw + 4 * group), _mm_add_epi32(words, k));
}

/// The portable rounds with the message schedule four words at a time in
/// 128-bit registers and BMI2 rotations: for x86 CPUs without the SHA
/// extensions (and for instruction-counting tools that do not model them,
/// such as the callgrind gate of m13-tapeout-shuttle D15), about half the
/// instructions per byte of the portable form before it renamed instead of
/// moving the working variables.
__attribute__((target("avx,bmi2"))) void blocks_x86_vector(Sha256State& state, const std::uint8_t* data,
                                                           std::size_t blocks) noexcept {
  alignas(16) std::array<std::uint32_t, 64> kw{};
  for (; blocks > 0; --blocks, data += 64) {
    __m128i w0 = load_words(data, 0);
    __m128i w1 = load_words(data, 1);
    __m128i w2 = load_words(data, 2);
    __m128i w3 = load_words(data, 3);
    store_kw(kw.data(), 0, w0);
    store_kw(kw.data(), 1, w1);
    store_kw(kw.data(), 2, w2);
    store_kw(kw.data(), 3, w3);
    for (std::size_t g = 4; g < 16; g += 4) {
      w0 = next_words(w0, w1, w2, w3);
      store_kw(kw.data(), g, w0);
      w1 = next_words(w1, w2, w3, w0);
      store_kw(kw.data(), g + 1, w1);
      w2 = next_words(w2, w3, w0, w1);
      store_kw(kw.data(), g + 2, w2);
      w3 = next_words(w3, w0, w1, w2);
      store_kw(kw.data(), g + 3, w3);
    }
    rounds(state, kw.data());
  }
}

// NOLINTEND(*-reinterpret-cast, *-pointer-arithmetic)

#elif defined(HEFESTO_SHA256_ARM)

// NOLINTBEGIN(*-pointer-arithmetic): SIMD loads

void blocks_arm(Sha256State& state, const std::uint8_t* data, std::size_t blocks) noexcept {
  uint32x4_t abcd = vld1q_u32(&state[0]);
  uint32x4_t efgh = vld1q_u32(&state[4]);
  for (; blocks > 0; --blocks, data += 64) {
    const uint32x4_t abcd_saved = abcd;
    const uint32x4_t efgh_saved = efgh;
    std::array<uint32x4_t, 4> w{};  // the last four groups of four schedule words
    for (std::size_t g = 0; g < 16; ++g) {
      uint32x4_t& x = w[g % 4];
      if (g < 4) {
        x = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 16 * g)));
      } else {
        x = vsha256su1q_u32(vsha256su0q_u32(x, w[(g + 1) % 4]), w[(g + 2) % 4], w[(g + 3) % 4]);
      }
      const uint32x4_t msg = vaddq_u32(x, vld1q_u32(&kRound[4 * g]));
      const uint32x4_t before = abcd;
      abcd = vsha256hq_u32(abcd, efgh, msg);
      efgh = vsha256h2q_u32(efgh, before, msg);
    }
    abcd = vaddq_u32(abcd, abcd_saved);
    efgh = vaddq_u32(efgh, efgh_saved);
  }
  vst1q_u32(&state[0], abcd);
  vst1q_u32(&state[4], efgh);
}

// NOLINTEND(*-pointer-arithmetic)

#endif

}  // namespace

void sha256_blocks_portable(Sha256State& state, const std::uint8_t* data, std::size_t blocks) noexcept {
  for (std::size_t i = 0; i < blocks; ++i) {
    compress_portable(state, data + 64 * i);  // NOLINT(*-pointer-arithmetic)
  }
}

Sha256BlockFunction sha256_blocks_hardware() noexcept {
#if defined(HEFESTO_SHA256_X86)
  static const bool available = x86_has_sha();
  return available ? &blocks_x86 : nullptr;
#elif defined(HEFESTO_SHA256_ARM)
  return &blocks_arm;
#else
  return nullptr;
#endif
}

Sha256BlockFunction sha256_blocks_vector() noexcept {
#if defined(HEFESTO_SHA256_X86)
  static const bool available = x86_has_avx_bmi2();
  return available ? &blocks_x86_vector : nullptr;
#else
  return nullptr;
#endif
}

void sha256_blocks(Sha256State& state, const std::uint8_t* data, std::size_t blocks) noexcept {
  static const Sha256BlockFunction chosen = [] {
    if (const Sha256BlockFunction hardware = sha256_blocks_hardware()) {
      return hardware;
    }
    const Sha256BlockFunction vector = sha256_blocks_vector();
    return vector != nullptr ? vector : &sha256_blocks_portable;
  }();
  chosen(state, data, blocks);
}

}  // namespace hefesto::pdk::detail
