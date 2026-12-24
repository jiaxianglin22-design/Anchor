#pragma once
// Ephemeral block summaries rebuilt at open, exact query output.
// Construct minima by pairs over the block level; upper levels always pad on the right.
struct Tier {
    vector<vd> a;
    vd mx;
    const vd *raw = nullptr;
    int n = 0, m = 0;
    LL bytes = 0, probes = 0, check = 0;
    double t = 0;
    void build(const vd &v) {
        raw = &v;
        n = v.size();
        m = (n + 63) / 64;
        a.clear();
        a.emplace_back(m);
        mx.resize(m);
        bytes = 16LL * m;
        int i = 0;
#ifdef __AVX512F__
        for (; i + 64 <= n; i += 64) {
            auto lo = _mm512_loadu_pd(&v[i]), hi = lo;
#pragma GCC unroll 7
            for (int h = 8; h < 64; h += 8) {
                auto d = _mm512_loadu_pd(&v[i + h]);
                lo = _mm512_min_pd(lo, d);
                hi = _mm512_max_pd(hi, d);
            }
            a[0][i / 64] = _mm512_reduce_min_pd(lo);
            mx[i / 64] = _mm512_reduce_max_pd(hi);
        }
#endif
        for (; i < n; i += 64) {
            const auto x = minmax_element(v.begin() + i, v.begin() + min(i + 64, n));
            a[0][i / 64] = *x.first;
            mx[i / 64] = *x.second;
        }
        for (int l = m; l > 1; l = (l + 1) / 2) {
            vd u((l + 1) / 2);
            const vd &p = a.back();
            for (int j = 0; j < l / 2; j++)
                u[j] = min(p[2 * j], p[2 * j + 1]);
            if (l & 1)
                u[l / 2] = p.back();
            bytes += 8LL * u.size();
            a.push_back(move(u));
        }
    }
    inline U mask(const vd &v, int i) const {
        U b = 0;
#ifdef __AVX512F__
        if (i + 64 <= int(v.size())) {
            auto x = _mm512_set1_pd(t);
#pragma GCC unroll 8
            for (int j = 0; j < 64; j += 8)
                b |= U(_mm512_cmp_pd_mask(_mm512_loadu_pd(v.data() + i + j), x, _CMP_LE_OQ)) << j;
            return b;
        }
#endif
        for (int j = i; j < min(i + 64, int(v.size())); j++)
            b |= U(v[j] <= t) << (j - i);
        return b;
    }
    inline int edge(int j, int g, int right) {
        while (g) {
            const vd &z = a[--g];
            j *= 2;
            if (right)
                j += j + 1 < int(z.size()) && z[j + 1] <= t;
            else
                j += z[j] > t;
        }
        int i = 64 * j;
        if (mx[j] <= t)
            return right ? min(n, i + 64) - 1 : i;
        U w =
#ifdef ANCHOR_FRAMES
            blocks.mask(i, t)
#else
            mask(*raw, i)
#endif
            ;
        probes++;
        assert(w);
        return i + (right ? 63 - __builtin_clzll(w) : __builtin_ctzll(w));
    }
    void brief(int k, Out &o) {
        airshort::Sink s{k, o};
        for (int base = 0; base < m; base += 64) {
            U active = mask(a[0], base);
            if (!active)
                continue;
            U full = mask(mx, base);
            if (full == ~U(0) && (base + 64) * 64 <= n) {
                int first = base * 64;
                if (s.start < 0)
                    s.start = first;
                else if (first - s.last > k) {
                    o.emplace_back(s.start, s.last);
                    s.start = first;
                }
                s.last = (base + 64) * 64 - 1;
                continue;
            }
            while (active) {
                int bit = __builtin_ctzll(active);
                int offset = (base + bit) * 64;
                U w = ~U(0);
                if (!(full >> bit & 1)) {
                    w =
#ifdef ANCHOR_FRAMES
                        blocks.mask(offset, t)
#else
                        mask(*raw, offset)
#endif
                        ;
                    probes++;
                } else if (offset + 64 > n)
                    w = (U(1) << (n - offset)) - 1;
                s.add(w, offset);
                active &= active - 1;
            }
        }
        if (s.start >= 0)
            o.emplace_back(s.start, s.last);
    }
    void ask(double v, int k, Out &o, int mode) {
        t = v;
        probes = check = 0;
        if (a.back()[0] > t)
            return;
        if (k < 127) {
            if (mode == 2) {
#ifdef ANCHOR_FRAMES
                blocks.all(t, k, o);
#else
                shortscan(*raw, t, k, o);
#endif
                probes = m;
            } else
                brief(k, o);
            return;
        }
        int g = 0;
        if (mode != 1)
            while (g + 1 < int(a.size()) && 3LL * (128LL << g) <= 1LL + k)
                ++g;
        const auto &z = a[g];
        int p = (k + 1) / (64 << g) - 1;
        assert(p >= 1);
        int last = -1, st = -1;
        auto join = [&](int l, int r) {
            ++check;
            int end = edge(l, g, 1), start = edge(r, g, 0);
            if (start - end > k) {
                o.emplace_back(st, end);
                st = start;
            }
        };
        for (int base = 0; base < int(z.size()); base += 64) {
            U b = mask(z, base);
            if (!b)
                continue;
            int first = base + __builtin_ctzll(b);
            if (last < 0)
                st = edge(first, g, 0);
            else if (first - last > p)
                join(last, first);
            if (b != ~U(0) && p < 63) {
                U w = b;
                int len = 1;
                while (2 * len <= p) {
                    w |= w << len;
                    len *= 2;
                }
                if (len < p)
                    w |= w << (p - len);
                U hits = (b & (b - 1)) & ~(w << 1);
                while (hits) {
                    int x = __builtin_ctzll(hits);
                    U before = b & ((U(1) << x) - 1);
                    join(base + 63 - __builtin_clzll(before), base + x);
                    hits &= hits - 1;
                }
            }
            last = base + 63 - __builtin_clzll(b);
        }
        assert(last >= 0);
        o.emplace_back(st, edge(last, g, 1));
        assert(probes <= 2 * check + 2 && check <= ((int)z.size() - 1) / (p + 1));
    }
};
