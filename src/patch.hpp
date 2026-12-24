// Bit-parallel traversal. Template modes enable cumulative ablations.
namespace cutmask {
struct Cell {
    signed char delta, low;
    unsigned char first[8];
};
constexpr auto jumpTable() {
    array<Cell, 256> a{};
    for (int v = 0; v < 256; v++) {
        int h = 0;
        for (int j = 0; j < 8; j++) {
            h += ((v >> j) & 1) * 2 - 1;
            if (h < a[v].low) {
                a[v].low = h;
                a[v].first[-h - 1] = j + 1;
            }
        }
        a[v].delta = h;
    }
    return a;
}
inline constexpr auto skip = jumpTable();
// A valid subtree balances to -1 for the first time at its last null.
// Extra lookahead bits are ignored when a byte contains this first passage.
inline int length(joined::U x) {
    int j = 0, d = 0;
    for (;;) {
        const auto &m = skip[(unsigned char)x];
        if (d + m.low < 0)
            return j + m.first[d];
        x >>= 8;
        d += m.delta;
        j += 8;
        assert(j < 128);
    }
}
} // namespace cutmask
template <int Mode> struct ShortPath {
    const Anchor &a;
    double t;
    int k;
    LL reads = 0, win = 0, reviews = 0, persistent = 0;
    bool dense = false;
    Out breaks;
    static constexpr int B = 64;
    inline int scan(int begin, int end, int &prev) {
        ++reads;
        int base = begin & -64;
        U bits = 0;
        assert(begin <= end && end < min(base + 64, a.n));

#ifdef ANCHOR_FRAMES
        bits = blocks.mask(base, t);
#else
        const auto *p = a.x->data() + base;
#ifdef __AVX512F__
        if (base + 64 <= a.n) {
            auto lim = _mm512_set1_pd(t);
#pragma GCC unroll 8
            for (int j = 0; j < 64; j += 8)
                bits |= U(_mm512_cmp_pd_mask(_mm512_loadu_pd(p + j), lim, _CMP_LE_OQ)) << j;
        } else
#endif
        {
            for (int j = 0; j < min(64, a.n - base); j++)
                bits |= U(p[j] <= t) << j;
        }

#endif
        bits &= (~U(0) << (begin - base)) & (~U(0) >> (63 - end + base));
        assert(bits);
        int first = base + __builtin_ctzll(bits), last = base + 63 - __builtin_clzll(bits);
        if (prev >= 0 && first - prev > k)
            breaks.emplace_back(prev, first);
        if (last - first > k) {
            U spread = bits;
            int len = 1;
            while (2 * len <= k) {
                spread |= spread << len;
                len *= 2;
            }
            if (len < k)
                spread |= spread << (k - len);
            U h = (bits & (bits - 1)) & ~(spread << 1);
            while (h) {
                U before = bits & ((h & -h) - 1);
                breaks.emplace_back(base + 63 - __builtin_clzll(before), base + __builtin_ctzll(h));
                h &= h - 1;
            }
        }
        prev = last;
        return first;
    }
    inline bool check(int id) {
        auto &e = a.ev[id];
        if (e.stop <= t)
            return false;
        int prev = -1;
        auto old = breaks.size();
        scan(a.center[e.a], (e.a + 1) * B - 1, prev);
        scan(e.b * B, a.center[e.b], prev);
        return breaks.size() != old;
    }
    inline void budget() {
        if constexpr (Mode >= 3)
            dense = (reads + a.m <= 4LL * (1 + breaks.size()));
    }
    inline bool attempt(int id) {
        ++reviews;
        if (!check(id))
            return false;
        ++win;
        budget();
        return true;
    }
    void visit(joined::U code, int start, int pos, int best) {
        if (!(code & 1) || dense)
            return;
        int len = cutmask::length(code >> 1);
        int u = pos + (len >> 1);
        if (!attempt(a.adj[start + u + (u >= best)]))
            return;
        visit(code >> 1, start, pos, best);
        visit(code >> (len + 1), start, u + 1, best);
    }
    void small(int pos, int l, int r, int tail) {
        const auto &row = a.shortrow[k];
        if (dense || l * B >= tail || row.tree[pos] <= t)
            return;
        if (l + 1 < r) {
            int mid = (l + r) / 2;
            small(2 * pos, l, mid, tail);
            small(2 * pos + 1, mid, r, tail);
            return;
        }
        auto &u = row.micro[l];
        int s = l * B, b = u.best, len = min(B, int(a.adj.size()) - s), h = min(tail - s, len);
        if (b < h) {
            bool success = attempt(a.adj[s + b]);
            assert(success);
        }
        if (dense || len < 2)
            return;
        if constexpr (Mode >= 2) {
            if (u.rest.top <= t)
                return;
            if (h == len) {
                visit(u.rest.code, s, 0, b);
                return;
            }
        }
        u.rest.visit(
            len - 1, h - (b < h),
            [&](int i) -> double {
                if (dense)
                    return -INFINITY;
                int p = i + (i >= b);
                return attempt(a.adj[s + p]) ? INFINITY : -INFINITY;
            },
            [](int) {}, t);
    }
    void run(Out &o) {
        if (k >= 127) {
            Anchor::Eval e{a, t, k};
            e.run(o);
            reads = e.reads;
            reviews = e.reviews;
            return;
        }
        assert(o.empty() && k >= 1 && k <= a.n && isfinite(t));
        auto at = [&](auto &z) {
            auto i =
                upper_bound(z.begin(), z.end(), t, [](double s, const auto &e) { return s < e.v; });
            return i == z.begin() ? -1 : (i - 1)->pos;
        };
        int lo = at(a.first);
        if (lo < 0)
            return;
        int hi = at(a.last);
        int prev = -1;
        int st = scan(lo * B, a.center[lo], prev);
        prev = -1;
        scan(a.center[hi], min(a.n, (hi + 1) * B) - 1, prev);
        int last = prev;
        int g = k / B, r = k % B;
        budget();
        int rank = upper_bound(a.versions.begin(), a.versions.end(), t) - a.versions.begin() - 1,
            node = rank < 0 ? -1 : a.heads[rank];
        while (!dense && node >= 0) {
            auto &v = a.nodes[node];
            if (a.ev[v.id].d() < g + 2)
                break;
            bool good = check(v.id);
            assert(good);
            ++persistent;
            budget();
            node = v.stamp >= 0 && v.stamp <= rank ? v.alt : v.next;
        }
        auto active = [&](double s, int id) { return s < a.ev[id].born; };
        if (!dense && !g) {
            int tail = upper_bound(a.adj.begin(), a.adj.end(), t, active) - a.adj.begin();
            small(1, 0, a.H, tail);
        } else if (!dense) {
            int l = a.offset[g],
                h = upper_bound(a.chain.begin() + l, a.chain.begin() + a.offset[g + 1], t, active) -
                    a.chain.begin();
            vector<pair<int, int>> todo;
            if (l < h)
                todo.emplace_back(l, h);
            while (!dense && !todo.empty()) {
                auto [b, e] = todo.back();
                todo.pop_back();
                int u = a.longrow[r].arg(b, e);
                if (attempt(a.chain[u])) {
                    if (b < u)
                        todo.emplace_back(b, u);
                    if (u + 1 < e)
                        todo.emplace_back(u + 1, e);
                }
            }
        }
        if (dense) {
            reads += a.m;
#ifdef ANCHOR_FRAMES
            blocks.all(t, k, o);
#else
            shortscan(*a.x, t, k, o);
#endif

            assert(reads <= 4 * LL(o.size()) && breaks.size() < o.size());
        } else {
            sort(breaks.begin(), breaks.end());
            for (auto [l, b] : breaks) {
                assert(st <= l && b - l > k);
                o.emplace_back(st, l);
                st = b;
            }
            assert(st <= last);
            o.emplace_back(st, last);
            assert(reviews <= 2 * win + 1 && persistent + win <= LL(o.size()) - 1 &&
                   reads <= 4 * LL(o.size()));
        }
    }
};
using PatchEval = ShortPath<3>;
