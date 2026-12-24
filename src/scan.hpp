#pragma once
#include <cstdint>
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define AIR_SIMD_DISPATCH 1
#else
#define AIR_SIMD_DISPATCH 0
#endif
// Requires vd = vector<double>, Out = vector<pair<int,int>>, empty output.
// Word t has bit j set iff x[base+j] <= v. State records the last open interval.
namespace airshort {
using Word = std::uint64_t;
struct Sink {
    int k;
    Out &o;
    int start = -1, last = -1;
    inline void add(Word t, int base) {
        if (!t)
            return;
        const int first = base + __builtin_ctzll(t);
        if (start < 0)
            start = first;
        else if (first - last > k) {
            o.emplace_back(start, last);
            start = first;
        }
        const int end = base + 63 - __builtin_clzll(t);
        if (end - first > k) {
            // In this branch k <= 62, so all shifts are below the word size.
            // Extend each hit to cover k positions including itself.
            Word covered = t;
            int len = 1;
            while (2 * len <= k) {
                covered |= covered << len;
                len *= 2;
            }
            if (len < k)
                covered |= covered << (k - len);
            // Exclude the first hit, handled across words above.
            Word heads = (t & (t - 1)) & ~(covered << 1);
            while (heads) {
                const Word low = heads & (Word(0) - heads);
                const Word prior = t & (low - 1);
                o.emplace_back(start, base + 63 - __builtin_clzll(prior));
                start = base + __builtin_ctzll(low);
                heads &= heads - 1;
            }
        }
        last = end;
    }
    inline void tail(const double *x, int base, int n, double v) {
        for (; base < n; base += 64) {
            Word t = 0;
            for (int j = 0; j < 64 && base + j < n; ++j)
                t |= Word(x[base + j] <= v) << j;
            add(t, base);
        }
        if (start >= 0)
            o.emplace_back(start, last);
    }
};
inline void scalar(const vd &a, double v, int k, Out &o) {
    Sink s{k, o};
    s.tail(a.data(), 0, (int)a.size(), v);
}
#if AIR_SIMD_DISPATCH
__attribute__((target("avx2"))) inline void avx2(const vd &a, double v, int k, Out &o) {
    const int n = int(a.size());
    const auto cut = _mm256_set1_pd(v);
    Sink s{k, o};
    int i = 0;
    for (; i + 64 <= n; i += 64) {
        Word t = 0;
#pragma GCC unroll 16
        for (int j = 0; j < 64; j += 4) {
            auto test = _mm256_cmp_pd(_mm256_loadu_pd(a.data() + i + j), cut, _CMP_LE_OQ);
            t |= Word(_mm256_movemask_pd(test)) << j;
        }
        s.add(t, i);
    }
    s.tail(a.data(), i, n, v);
}
__attribute__((target("avx512f"))) inline void avx512(const vd &a, double v, int k, Out &o) {
    const int n = int(a.size());
    const auto cut = _mm512_set1_pd(v);
    Sink s{k, o};
    int i = 0;
    for (; i + 64 <= n; i += 64) {
        Word t = 0;
#pragma GCC unroll 8
        for (int j = 0; j < 64; j += 8)
            t |= Word(_mm512_cmp_pd_mask(_mm512_loadu_pd(a.data() + i + j), cut, _CMP_LE_OQ)) << j;
        s.add(t, i);
    }
    s.tail(a.data(), i, n, v);
}
#endif
} // namespace airshort
inline void shortscan(const vd &a, double v, int k, Out &o) {
#if AIR_SIMD_DISPATCH
    if (__builtin_cpu_supports("avx512f"))
        return airshort::avx512(a, v, k, o);
    if (__builtin_cpu_supports("avx2"))
        return airshort::avx2(a, v, k, o);
#endif
    airshort::scalar(a, v, k, o);
}
