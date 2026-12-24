namespace packed {
using word = uint64_t;
struct Micro {
    word bits[2] = {0, 0};
    int get(int p) const { return int(bits[p >> 6] >> (p & 63) & 1); }
    void mark(int p) { bits[p >> 6] |= word(1) << (p & 63); }
    int prefix(int p) const { // #openings in the first p bits, 0..128
        if (p < 64)
            return __builtin_popcountll(bits[0] & ((word(1) << p) - 1));
        const word mask = p == 128 ? ~word(0) : (word(1) << (p - 64)) - 1;
        return __builtin_popcountll(bits[0]) + __builtin_popcountll(bits[1] & mask);
    }
    int select(int k) const { // 0-based
        int first = __builtin_popcountll(bits[0]), which = k >= first;
        if (which)
            k -= first;
        word x = bits[which];
        while (k-- > 0)
            x &= x - 1;
        assert(x);
        return which * 64 + __builtin_ctzll(x);
    }
};
struct Min {
    int excess = INT_MAX, bit = -1;
};
inline Min better(Min a, Min b) {
    if (a.excess == b.excess)
        return a.bit > b.bit ? a : b;
    return a.excess < b.excess ? a : b;
}
struct Range {
    int n = 0, M = 0, P = 1;
    vector<Micro> shape;
    vi before;
    vector<Min> tree;
    Min part(int j, int l, int r) const {
        assert(j < M && l < r && 0 <= l && r <= 128);
        const Micro &x = shape[j];
        int z = 2 * (before[j] + x.prefix(l)) - (128 * j + l);
        Min best;
        for (int h = l; h < r; h++) {
            if (z <= best.excess)
                best = {z, j * 128 + h};
            z += 2 * x.get(h) - 1;
        }
        return best;
    }
    void init(const vd &a) {
        n = a.size();
        if (!n)
            return;
        M = (n + 63) / 64;
        while (P < M)
            P *= 2;
        shape.resize(M);
        before.resize(M);
        tree.resize(2 * P);
        vi st;
        st.reserve(n);
        int k = 0;
        for (int i = 0; i < n; i++) {
            while (!st.empty() && a[st.back()] < a[i]) {
                ++k;
                st.pop_back();
            }
            shape[k >> 7].mark(k & 127);
            ++k;
            st.push_back(i);
        }
        assert(k + (int)st.size() == 2 * n);
        int sum = 0;
        for (int i = 0; i < M; i++) {
            before[i] = sum;
            sum += shape[i].prefix(128);
            tree[P + i] = part(i, 0, min(128, 2 * n - i * 128));
        }
        assert(sum == n);
        for (int i = P - 1; i > 0; --i)
            tree[i] = better(tree[i * 2], tree[i * 2 + 1]);
    }
    int openAt(int i) const {
        int j = int(upper_bound(before.begin(), before.end(), i) - before.begin()) - 1;
        assert(j >= 0 && i < n);
        return 128 * j + shape[j].select(i - before[j]);
    }
    int arg(int l, int r) const {
        assert(l >= 0 && l < r && r <= n);
        if (l + 1 == r)
            return l;
        int x = openAt(l), y = openAt(r - 1), a = x / 128, b = y / 128;
        Min best;
        if (a == b)
            best = part(a, x % 128, y % 128 + 1);
        else {
            best = better(part(a, x % 128, 128), part(b, 0, y % 128 + 1));
            for (int i = P + a + 1, j = P + b; i < j; i >>= 1, j >>= 1) {
                if (i & 1)
                    best = better(best, tree[i++]);
                if (j & 1)
                    best = better(best, tree[--j]);
            }
        }
        assert(best.bit >= x && best.bit <= y && shape[best.bit >> 7].get(best.bit & 127));
        int p = (best.excess + best.bit) / 2;
        assert(l <= p && p < r);
        return p;
    }
};
struct Cursor {
    int i, j;
    double a, b;
};
struct Packed : Cert {
    array<Range, K> col;
    void wire(IO &f, bool lite) {
        int tag = lite ? 9402 : 9401;
        f.scalar(tag);
        assert(tag == (lite ? 9402 : 9401));
        io(f);
        for (auto &x : col) {
            f.scalar(x.n);
            f.vec(x.shape);
            if (!f.wr) {
                x.M = (x.n + 63) / 64;
                while (x.P < x.M)
                    x.P *= 2;
                assert(x.M == int(x.shape.size()));
            }
            if (!lite) {
                f.vec(x.before);
                f.vec(x.tree);
            } else if (!f.wr && x.M) {
                x.before.resize(x.M);
                x.tree.resize(2 * x.P);
                int sum = 0;
                for (int i = 0; i < x.M; i++) {
                    x.before[i] = sum;
                    sum += x.shape[i].prefix(128);
                    x.tree[x.P + i] = x.part(i, 0, min(128, 2 * x.n - i * 128));
                }
                assert(sum == x.n);
                for (int i = x.P - 1; i > 0; --i)
                    x.tree[i] = better(x.tree[i * 2], x.tree[i * 2 + 1]);
            }
        }
    }

    LL argCalls = 0;
    void construct(const vd &v, bool full = false) {
        collect(v, full);
        sweep();
        vector<Cursor> c(ev.size());
        for (int i = 0; i < int(ev.size()); ++i) {
            const auto &e = ev[i];
            int x = (e.a + 1) * B - 1, y = e.b * B;
            c[i] = {x, y, v[x], v[y]};
            auto &q = by[e.d()];
            if (q.begin == q.end)
                q.begin = i;
            q.end = i + 1;
        }
        vd key(ev.size());
        for (int h = 0; h < K; h++) {
            for (int i = 0; i < int(ev.size()); ++i) {
                auto &u = c[i];
                const auto &e = ev[i];
                key[i] = min(e.stop, max(u.a, u.b));
                if (u.a >= u.b) {
                    if (u.i > e.a * B) {
                        --u.i;
                        u.a = min(u.a, v[u.i]);
                    }
                } else if (u.j + 1 < min(n, (e.b + 1) * B)) {
                    ++u.j;
                    u.b = min(u.b, v[u.j]);
                }
            }
            col[h].init(key);
        }
    }
    void query(const vd &v, double threshold, int distance, Out &o) {
        raw = &v;
        t = threshold;
        k = distance;
        o.clear();
        cuts.clear();
        probes = definite = argCalls = 0;
        assert(n == int(v.size()) && k >= B && k <= n && isfinite(t));
        auto edge = [&](const vector<Edge> &e) {
            auto i =
                upper_bound(e.begin(), e.end(), t, [](double q, const Edge &w) { return q < w.v; });
            return i == e.begin() ? -1 : (i - 1)->pos;
        };
        int f = edge(first);
        if (f < 0)
            return;
        int rank = int(upper_bound(versions.begin(), versions.end(), t) - versions.begin()) - 1;
        int node = rank < 0 ? -1 : heads[rank];
        while (node != -1) {
            auto &a = nodes[node];
            const Event &e = ev[a.id];
            if ((e.d() - 1) * B + 1 <= k)
                break;
            ++definite;
            check(a.id);
            node = a.stamp >= 0 && a.stamp <= rank ? a.alt : a.next;
        }
        assert(definite == LL(cuts.size()));
        vector<Pair> todo;
        for (int d = k / B; d <= k / B + 1 && d < int(by.size()); d++) {
            int h = k - ((d - 1) * B + 1);
            if (h < 0 || h >= K)
                continue;
            const auto &q = by[d];
            if (q.begin == q.end)
                continue;
            int stop = int(upper_bound(ev.begin() + q.begin, ev.begin() + q.end, t,
                                       [](double w, const Event &e) { return w < e.born; }) -
                           ev.begin());
            if (q.begin < stop)
                todo.emplace_back(q.begin, stop);
            while (!todo.empty()) {
                auto [l, r] = todo.back();
                todo.pop_back();
                int u = col[h].arg(l, r);
                ++argCalls;
                assert(ev[u].d() == d && ev[u].born <= t);
                auto old = cuts.size();
                check(u);
                if (cuts.size() == old)
                    continue;
                if (l < u)
                    todo.emplace_back(l, u);
                if (u + 1 < r)
                    todo.emplace_back(u + 1, r);
            }
        }
        assert(argCalls <= 2 * (LL(cuts.size()) - definite) + 2);
        assert(probes <= definite + argCalls);
        sort(cuts.begin(), cuts.end());
        int st = left(f);
        for (auto [a, b] : cuts) {
            assert(st <= a);
            o.emplace_back(st, a);
            st = b;
        }
        o.emplace_back(st, right(edge(last)));
        assert(probes <= 2 * LL(o.size()));
    }
};
} // namespace packed
namespace joined {
using U = __uint128_t;
struct Shape {
    U code = 0;
    double top = -INFINITY;
    void build(const vd &f, int lo, int hi) {
        int l[64], r[64], st[64], sz = 0, bit = 0;
        for (int i = 0; i < hi - lo; i++) {
            int last = -1;
            while (sz && f[lo + st[sz - 1]] < f[lo + i])
                last = st[--sz];
            l[i] = last;
            r[i] = -1;
            if (sz)
                r[st[sz - 1]] = i;
            st[sz++] = i;
        }
        top = f[lo + st[0]];
        auto rec = [&](auto &&self, int u) -> void {
            if (u < 0) {
                ++bit;
                return;
            }
            assert(bit < 128);
            code |= U(1) << bit++;
            self(self, l[u]);
            self(self, r[u]);
        };
        rec(rec, st[0]);
        assert(bit == 2 * (hi - lo) + 1);
    }
    // Decode once. Restrict inorder to a prefix; only evaluate fully eligible roots.
    template <class Value, class Emit>
    int visit(int len, int prefix, Value value, Emit emit, double T) const {
        int left[64], right[64], bit = 0, num = 0;
        auto decode = [&](auto &&self) -> int {
            int h = bit++;
            if (h == 2 * len || !((code >> h) & 1))
                return -1; // final null implicit
            int a = self(self), u = num++;
            assert(u < len);
            left[u] = a;
            right[u] = self(self);
            return u;
        };
        int root = decode(decode);
        assert(num == len && bit == 2 * len + 1);
        int probes = 0;
        auto rec = [&](auto &&self, int u) -> void {
            if (u < 0)
                return;
            if (u >= prefix) {
                self(self, left[u]);
                return;
            }
            ++probes;
            if (value(u) <= T)
                return;
            emit(u);
            self(self, left[u]);
            self(self, right[u]);
        };
        rec(rec, root);
        return probes;
    }
};

struct Both : packed::Packed {
    int m, M = 1, H = 1;
    vd mu;
    vi ord;
    struct Row {
        vector<Shape> micro;
        vd peak;
    };
    array<Row, B> rows;
    double at(int i) const { return i < n ? (*raw)[i] : INFINITY; }
    using Line = array<double, B>;
    Line profile(int j) const {
        Line W;
        W.fill(-INFINITY);
        if (j >= m)
            return W;
        double y[2 * B - 1];
        int st[2 * B], L[2 * B], top = 0;
        for (int i = 0; i < 2 * B - 1; ++i) {
            y[i] = at(j * B + 1 + i);
            while (top && y[st[top - 1]] >= y[i])
                --top;
            L[i] = top ? st[top - 1] + 1 : 0;
            st[top++] = i;
        }
        top = 0;
        for (int i = 2 * B - 2; i >= 0; --i) {
            while (top && y[st[top - 1]] >= y[i])
                --top;
            int r = top ? st[top - 1] - 1 : 2 * B - 2;
            st[top++] = i;
            int h = min(B - 1, r - L[i]);
            if (L[i] < B)
                W[h] = max(W[h], y[i]);
        }
        for (int i = B - 2; i >= 0; --i)
            W[i] = max(W[i], W[i + 1]);
        return W;
    }
    void initialize(const vd &v, bool same) {
        construct(v, true);
        raw = &v;
        m = (n + B - 1) / B;
        while (M < m)
            M <<= 1;
        mu.assign(2 * M, INFINITY);
        for (int i = 0; i < n; i++)
            mu[M + i / B] = min(mu[M + i / B], v[i]);
        for (int i = M - 1; i; --i)
            mu[i] = min(mu[2 * i], mu[2 * i + 1]);
        ord.resize(m);
        iota(ord.begin(), ord.end(), 0);
        sort(ord.begin(), ord.end(),
             [&](int i, int j) { return tie(mu[M + i], i) < tie(mu[M + j], j); });
        while (H * B < m)
            H *= 2;
        for (auto &u : rows)
            u.peak.assign(2 * H, -INFINITY);
        for (int l = 0; l < m; l += B) {
            int len = min(B, m - l);
            vector<Line> tmp(len);
            vd f(len);
            for (int i = 0; i < len; i++)
                tmp[i] = profile(ord[l + i] + !same);
            for (int h = 0; h < B; h++) {
                for (int i = 0; i < len; i++) {
                    int j = ord[l + i];
                    f[i] = same ? tmp[i][h] : max(j ? mu[M + j - 1] : INFINITY, tmp[i][h]);
                }
                auto &u = rows[h];
                u.micro.emplace_back();
                u.micro.back().build(f, 0, len);
                u.peak[H + l / B] = u.micro.back().top;
            }
        }
        for (auto &u : rows)
            for (int i = H - 1; i; --i)
                u.peak[i] = max(u.peak[2 * i], u.peak[2 * i + 1]);
    }
    int seek(int i, int u, int l, int r) const {
        if (r <= i || mu[u] > t)
            return -1;
        if (r - l == 1)
            return l;
        int h = (l + r) / 2, res = seek(i, 2 * u, l, h);
        return res < 0 ? seek(i, 2 * u + 1, h, r) : res;
    }
    using Word = uint64_t;
    Word mask(int j) const {
        if (j >= m)
            return 0;
        const int u = j * B;
        Word r = 0;
        if (u + B <= n) {
#ifdef __AVX512F__
            auto lim = _mm512_set1_pd(t);
            for (int x = 0; x < B; x += 8)
                r |= Word(_mm512_cmp_pd_mask(_mm512_loadu_pd(raw->data() + u + x), lim, _CMP_LE_OQ))
                     << x;
            return r;
#endif
        }
        for (int i = u; i < min(n, u + B); i++)
            r |= Word((*raw)[i] <= t) << (i - u);
        return r;
    }
    void localAsk(double threshold, int gap, Out &o) {
        t = threshold;
        k = gap;
        look = good = probecap = 0;
        o.clear();
        cuts.clear();
        assert(gap >= 1 && gap <= B);
        if (mu[1] > t)
            return;
        int l = seek(0, 1, 0, M), u = 1;
        while (u < M)
            u = 2 * u + (mu[2 * u + 1] <= t);
        int start = left(l), lastpt = right(u - M);
        probecap = 2;
        int born =
            upper_bound(ord.begin(), ord.end(), t, [&](double x, int j) { return x < mu[M + j]; }) -
            ord.begin();
        auto &row = rows[gap - 1];
        Word hits = 0, after = 0, zero = 0;
        auto walk = [&](auto &&self, int h, int a, int b) -> void {
            if (a * B >= born || row.peak[h] <= t)
                return;
            if (b - a > 1) {
                self(self, 2 * h, a, (a + b) / 2);
                self(self, 2 * h + 1, (a + b) / 2, b);
                return;
            }
            int len = min(B, m - a * B);
            look += row.micro[a].visit(
                len, min(len, born - a * B),
                [&](int q) {
                    int j = ord[a * B + q];
                    probecap += 2;
                    hits = mask(j);
                    after = mask(j + 1);
                    U cover = ((U(after) << 64) | hits) >> 1;
                    int a0 = 1;
                    while (2 * a0 <= gap) {
                        cover |= cover >> a0;
                        a0 *= 2;
                    }
                    if (a0 < gap)
                        cover |= cover >> (gap - a0);
                    zero = ~Word(cover);
                    return zero ? double(INFINITY) : -double(INFINITY);
                },
                [&](int q) {
                    int j = ord[a * B + q];
                    ++good;
                    Word cand = zero & hits;
                    while (cand) {
                        int bit = __builtin_ctzll(cand), p = j * B + bit;
                        cand &= cand - 1;
                        if (p >= lastpt)
                            continue;
                        Word later = hits & ~((Word(1) << bit) - 1) & ~(Word(1) << bit);
                        int to;
                        if (later)
                            to = j * B + __builtin_ctzll(later);
                        else if (after)
                            to = (j + 1) * B + __builtin_ctzll(after);
                        else {
                            int v = seek(j + 2, 1, 0, M);
                            assert(v >= 0);
                            to = left(v);
                            probecap++;
                        }
                        assert(to > p + gap);
                        cuts.emplace_back(p, to);
                    }
                },
                t);
        };
        walk(walk, 1, 0, H);
        sort(cuts.begin(), cuts.end());
        for (auto [i, j] : cuts) {
            assert(start <= i);
            o.emplace_back(start, i);
            start = j;
        }
        o.emplace_back(start, lastpt);
        assert(good <= 2 * LL(o.size()) && look <= 3 * good + 1 &&
               probecap <= 13 * LL(o.size()) + 3);
    }
    void wireall(IO &f) {
        wire(f, false);
        f.scalar(m);
        f.scalar(M);
        f.scalar(H);
        f.vec(mu);
        f.vec(ord);
        for (auto &x : rows) {
            f.vec(x.micro);
            f.vec(x.peak);
        }
    }
    LL look = 0, good = 0, probecap = 0;
    void small(double threshold, int gap, Out &o) {
        t = threshold;
        k = gap;
        look = good = probecap = 0;
        o.clear();
        cuts.clear();
        assert(gap >= 1 && gap <= B);
        if (mu[1] > t)
            return;
        int l = seek(0, 1, 0, M), u = 1;
        while (u < M)
            u = 2 * u + (mu[2 * u + 1] <= t);
        int start = left(l), lastpt = right(u - M);
        probecap = 2;
        int born =
            upper_bound(ord.begin(), ord.end(), t, [&](double x, int j) { return x < mu[M + j]; }) -
            ord.begin();
        auto &row = rows[gap - 1];
        auto scan = [&](int j) {
            if (j >= m)
                return;
            probecap += 2;
            int end = (j + 1) * B, af = n + 2 * B;
            for (int p = end + gap - 1; p >= j * B; p--)
                if (at(p) <= t) {
                    if (p < end && p < lastpt && af > p + gap) {
                        int q;
                        if (af < end)
                            q = af;
                        else {
                            int v = seek(j + 1, 1, 0, M);
                            assert(v >= 0);
                            q = left(v);
                            probecap++;
                        }
                        assert(q > p + gap);
                        cuts.emplace_back(p, q);
                    }
                    af = p;
                }
        };
        auto walk = [&](auto &&self, int h, int a, int b) -> void {
            if (a * B >= born || row.peak[h] <= t)
                return;
            if (b - a > 1) {
                self(self, 2 * h, a, (a + b) / 2);
                self(self, 2 * h + 1, (a + b) / 2, b);
                return;
            }
            int len = min(B, m - a * B);
            look += row.micro[a].visit(
                len, min(len, born - a * B),
                [&](int q) {
                    int j = ord[a * B + q];
                    probecap += 2;
                    return max(j ? mu[M + j - 1] : double(INFINITY), profile(j + 1)[gap - 1]);
                },
                [&](int q) {
                    int j = ord[a * B + q];
                    ++good;
                    scan(j + 1);
                    if (!j || mu[M + j - 1] > t)
                        scan(j);
                },
                t);
        };
        walk(walk, 1, 0, H);
        sort(cuts.begin(), cuts.end());
        for (auto [i, j] : cuts) {
            assert(start <= i);
            o.emplace_back(start, i);
            start = j;
        }
        o.emplace_back(start, lastpt);
        assert(good <= 3 * LL(o.size()) && look <= 3 * good + 1 &&
               probecap <= 32 * LL(o.size()) + 2);
    }
};
} // namespace joined
