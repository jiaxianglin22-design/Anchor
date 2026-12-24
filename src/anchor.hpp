// Reference construction and output-sensitive traversal. B is 64 here.
// The borrowed input vector must outlive the index and remain stationary.
struct Anchor : Cert {
    static_assert(B == 64);
    struct Micro {
        joined::Shape rest;
        int best;
    };
    struct Row {
        vector<Micro> micro;
        vd tree;
    };
    array<Row, B> shortrow;
    array<packed::Range, B> longrow;
    int H = 1, ng = 0, m = 0;
    vi center, adj, chain, offset;
    const vd *x = nullptr;
    struct Walk {
        int l, r, steps;
        double a, b;
    };
    using Line = array<double, B>;
    // Window minima for adjacent blocks (short-gap keys).
    Line heights(int id) {
        auto &e = ev[id];
        int s = center[e.a] + 1, end = center[e.b], a[2 * B], z = 0;
        Line f;
        f.fill(-INFINITY);
        for (int j = s; j <= end; j++) {
            while (z && (j == end || (*x)[a[z - 1]] >= (*x)[j])) {
                int p = a[--z];
                int span = j - (z ? a[z - 1] + 1 : s);
                int h = min(B - 1, span);
                f[h] = max(f[h], (*x)[p]);
            }
            if (j < end)
                a[z++] = j;
        }
        for (int k = B - 2; k > 0; --k)
            f[k] = max(f[k], f[k + 1]);
        return f;
    }
    void smallbuild() {
        ng = (adj.size() + B - 1) / B;
        while (H < ng)
            H *= 2;
        for (int k = 1; k < B; k++) {
            shortrow[k].micro.resize(ng);
            shortrow[k].tree.assign(2 * H, -INFINITY);
        }
        for (int h = 0; h < ng; h++) {
            int s = h * B, count = min(B, int(adj.size()) - s);
            Line f[B];
            for (int i = 0; i < count; i++)
                f[i] = heights(adj[s + i]);
            for (int k = 1; k < B; k++) {
                auto &row = shortrow[k];
                auto &u = row.micro[h];
                u.best = 0;
                for (int i = 1; i < count; i++)
                    if (f[i][k] > f[u.best][k])
                        u.best = i;
                row.tree[H + h] = f[u.best][k];
                vd v;
                v.reserve(count - 1);
                for (int i = 0; i < count; i++)
                    if (i != u.best)
                        v.push_back(f[i][k]);
                if (!v.empty())
                    u.rest.build(v, 0, v.size());
            }
        }
        for (int k = 1; k < B; k++)
            for (int j = H - 1; j; j--)
                shortrow[k].tree[j] = max(shortrow[k].tree[2 * j], shortrow[k].tree[2 * j + 1]);
    }
    void build(const vd &v) {
        assert(x == nullptr && !v.empty() && v.size() <= 100000000);
        x = &v;
        collect(v, true);
        sweep();
        m = (n + B - 1) / B;
        center.resize(m);
        for (int i = 0; i < m; i++)
            center[i] = min_element(v.begin() + i * B, v.begin() + min(n, i * B + B)) - v.begin();
        vi order(ev.size());
        iota(order.begin(), order.end(), 0);
        sort(order.begin(), order.end(),
             [&](int a, int b) { return tie(ev[a].born, a) < tie(ev[b].born, b); });
        offset.assign(m + 2, 0);
        for (int i : order) {
            int d = ev[i].d();
            if (d == 1)
                adj.push_back(i);
            ++offset[d + 1];
            if (d > 1)
                ++offset[d];
        }
        partial_sum(offset.begin(), offset.end(), offset.begin());
        chain.resize(offset.back());
        vi put = offset;
        for (int i : order) {
            int d = ev[i].d();
            chain[put[d]++] = i;
            if (d > 1)
                chain[put[d - 1]++] = i;
        }
        smallbuild();
        vector<Walk> w;
        w.reserve(chain.size());
        for (int id : chain) {
            auto &e = ev[id];
            int l = (e.a + 1) * B - 1, r = e.b * B;
            w.push_back({l, r, 0, v[l], v[r]});
        }
        vd f(chain.size());
        for (int r = 0; r < B; r++) {
            for (int g = 1; g < m; g++)
                for (int i = offset[g]; i < offset[g + 1]; i++) {
                    auto &u = w[i];
                    auto &e = ev[chain[i]];
                    int h = g * B + r - (e.d() - 1) * B - 1;
                    if (h < 0) {
                        f[i] = e.stop;
                        continue;
                    }
                    if (h >= 2 * B - 2) {
                        f[i] = -INFINITY;
                        continue;
                    }
                    while (u.steps < h) {
                        if (u.a >= u.b) {
                            if (u.l > e.a * B) {
                                --u.l;
                                u.a = min(u.a, v[u.l]);
                            } else
                                u.a = -INFINITY;
                        } else {
                            if (u.r + 1 < (e.b + 1) * B) {
                                ++u.r;
                                u.b = min(u.b, u.r < n ? v[u.r] : double(INFINITY));
                            } else
                                u.b = -INFINITY;
                        }
                        ++u.steps;
                    }
                    f[i] = min(e.stop, max(u.a, u.b));
                }
            longrow[r].init(f);
        }
    }
    LL aux() const {
        LL u = sizeof(*this);
        auto add = [&](auto &v) { u += v.capacity() * sizeof(v[0]); };
        add(ev);
        add(first);
        add(last);
        add(nodes);
        add(by);
        add(tops);
        add(versions);
        add(heads);
        add(center);
        add(adj);
        add(chain);
        add(offset);
        for (auto &a : longrow) {
            add(a.shape);
            add(a.before);
            add(a.tree);
        }
        for (auto &a : shortrow) {
            add(a.micro);
            add(a.tree);
        }
        return u;
    }
    struct Eval {
        const Anchor &a;
        double t;
        int k;
        LL reads = 0, win = 0, reviews = 0, persistent = 0;
        Out breaks;
        int scan(int begin, int end, int &prev) {
            assert(begin <= end && begin / B == end / B);
            ++reads;
            int first = -1;

#ifdef ANCHOR_FRAMES
            const double *data = blocks.get(begin & -64);
            for (int i = begin; i <= end; i++)
                if (data[i & 63] <= t) {
#else
            for (int i = begin; i <= end; i++)
                if ((*a.x)[i] <= t) {
#endif

                    if (first < 0)
                        first = i;
                    if (prev >= 0 && i - prev > k)
                        breaks.emplace_back(prev, i);
                    prev = i;
                }
            assert(first >= 0);
            return first;
        }
        // A failed leftmost maximum prunes this entire candidate range.
        bool check(int id) {
            auto &e = a.ev[id];
            assert(e.born <= t);
            if (e.stop <= t)
                return false;
            int prev = -1;
            auto old = breaks.size();
            scan(a.center[e.a], (e.a + 1) * B - 1, prev);
            scan(e.b * B, a.center[e.b], prev);
            return breaks.size() != old;
        }
        bool attempt(int id) {
            ++reviews;
            if (!check(id))
                return false;
            ++win;
            return true;
        }
        void small(int pos, int l, int r, int tail) {
            const Row &row = a.shortrow[k];
            if (l * B >= tail || row.tree[pos] <= t)
                return;
            if (l + 1 < r) {
                int m = (l + r) / 2;
                small(2 * pos, l, m, tail);
                small(2 * pos + 1, m, r, tail);
                return;
            }
            auto &u = row.micro[l];
            int s = l * B, b = u.best, len = min(B, int(a.adj.size()) - s), h = min(tail - s, len);
            if (b < h) {
                bool success = attempt(a.adj[s + b]);
                assert(success);
            }
            if (len > 1)
                u.rest.visit(
                    len - 1, h - (b < h),
                    [&](int i) -> double {
                        int p = i + (i >= b);
                        assert(p < h && p != b);
                        return attempt(a.adj[s + p]) ? INFINITY : -INFINITY;
                    },
                    [](int) {}, t);
        }
        void run(Out &o) {
            assert(o.empty() && k >= 1 && k <= a.n && isfinite(t));
            auto at = [&](auto &z) {
                auto i = upper_bound(z.begin(), z.end(), t,
                                     [](double s, const Edge &e) { return s < e.v; });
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
            int rank =
                    upper_bound(a.versions.begin(), a.versions.end(), t) - a.versions.begin() - 1,
                node = rank < 0 ? -1 : a.heads[rank];
            while (node >= 0) {
                auto &v = a.nodes[node];
                if (a.ev[v.id].d() < g + 2)
                    break;
                bool good = check(v.id);
                assert(good);
                ++persistent;
                node = v.stamp >= 0 && v.stamp <= rank ? v.alt : v.next;
            }
            auto active = [&](double s, int id) { return s < a.ev[id].born; };
            if (!g) {
                int tail = upper_bound(a.adj.begin(), a.adj.end(), t, active) - a.adj.begin();
                small(1, 0, a.H, tail);
            } else {
                int l = a.offset[g], h = upper_bound(a.chain.begin() + l,
                                                     a.chain.begin() + a.offset[g + 1], t, active) -
                                         a.chain.begin();
                vector<Pair> todo;
                if (l < h)
                    todo.emplace_back(l, h);
                while (!todo.empty()) {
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
    };
};
