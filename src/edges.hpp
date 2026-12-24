// Static exact session reporting for x<=t, k>=4B. B=64, group size B.
// Raw input uses retained positions and +infinity for missing samples.
#pragma once
struct Cert {
    static constexpr int B = 64, K = 2 * B - 2;
    struct Event {
        double born, stop;
        int a, b;
        int d() const { return b - a; }
    };
    struct Fat {
        int id, next, stamp, alt;
    };
    struct Top {
        double value;
        int g;
        int pad;
    };
    struct Bucket {
        int begin = 0, end = 0, offset = 0, base = 0;
    };
    struct Edge {
        double v;
        int pos;
        int pad;
    };
    vector<Event> ev;
    vector<Edge> first, last;
    vector<Fat> nodes;
    vector<Bucket> by;
    vector<Top> tops;
    vd versions;
    vi heads;
    int n = 0;
    LL groups = 0, visits = 0, definite = 0, probes = 0, tail = 0;
    template <class T> void io(T &f) {
        int code = 640126, got = code;
        f.scalar(got);
        assert(got == code);
        f.scalar(n);
        f.vec(first);
        f.vec(last);
        f.vec(ev);
        f.vec(by);
        f.vec(tops);
        f.vec(nodes);
        f.vec(versions);
        f.vec(heads);
    }
    // Each visible block gap is alive on [born,stop). No interior-less pairs here.
    void collect(const vd &raw, bool all = false) {
        n = raw.size();
        int m = (n + B - 1) / B;
        vd mv(m, INFINITY);
        by.resize(m);
        for (int i = 0; i < n; i++)
            mv[i / B] = min(mv[i / B], raw[i]);
        for (int i = 0; i < m; i++)
            if (first.empty() || mv[i] < first.back().v)
                first.push_back({mv[i], i, 0});
        for (int i = m - 1; i >= 0; i--)
            if (last.empty() || mv[i] < last.back().v)
                last.push_back({mv[i], i, 0});
        reverse(first.begin(), first.end());
        reverse(last.begin(), last.end());
        vi st;
        for (int j = 0; j < m; j++) {
            double stop = INFINITY;
            auto add = [&](int i) {
                if (!all && j - i < 4)
                    return;
                double born = max(mv[i], mv[j]);
                if (!(born < stop))
                    return;
                ev.push_back({born, stop, i, j});
            };
            while (!st.empty() && mv[st.back()] > mv[j]) {
                int i = st.back();
                st.pop_back();
                add(i);
                stop = mv[i];
            }
            if (!st.empty()) {
                int i = st.back();
                add(i);
                if (mv[i] == mv[j])
                    st.pop_back();
            }
            st.push_back(j);
        }
        sort(ev.begin(), ev.end(), [](auto &x, auto &y) {
            if (x.d() != y.d())
                return x.d() < y.d();
            if (x.born != y.born)
                return x.born < y.born;
            return x.a < y.a;
        });
    }
    // Partially persistent linked list ordered by descending d.
    void sweep() {
        struct Action {
            double t;
            int id;
            bool add;
        };
        vector<Action> q;
        q.reserve(2 * ev.size());
        for (int i = 0; i < (int)ev.size(); i++) {
            q.push_back({ev[i].born, i, true});
            if (isfinite(ev[i].stop))
                q.push_back({ev[i].stop, i, false});
        }
        sort(q.begin(), q.end(),
             [](auto &x, auto &y) { return tie(x.t, x.add, x.id) < tie(y.t, y.add, y.id); });
        int head = -1;
        vi pos(ev.size(), -1);
        set<Pair> live;
        nodes.reserve(2 * ev.size());
        for (auto &u : q) {
            if (versions.empty() || u.t != versions.back()) {
                versions.push_back(u.t);
                heads.push_back(-1);
            }
            int stamp = int(versions.size()) - 1;
            Pair key{-ev[u.id].d(), u.id};
            auto it = live.lower_bound(key);
            int dest = -1;
            if (u.add) {
                int after = it == live.end() ? -1 : pos[it->second];
                dest = pos[u.id] = nodes.size();
                nodes.push_back({u.id, after, -1, -1});
                it = live.emplace_hint(it, key);
            } else {
                assert(it != live.end() && *it == key);
                it = live.erase(it);
                dest = it == live.end() ? -1 : pos[it->second];
            }
            while (true) {
                if (it == live.begin()) {
                    head = dest;
                    break;
                }
                --it;
                int id = it->second;
                auto &p = nodes[pos[id]];
                if (p.stamp < 0 || p.stamp == stamp) {
                    p.stamp = stamp;
                    p.alt = dest;
                    break;
                }
                int child = dest;
                dest = pos[id] = nodes.size();
                nodes.push_back({id, child, -1, -1});
            }
            heads.back() = head;
        }
        assert(nodes.size() <= 3 * ev.size());
    }
    // Left suffix and right prefix minima in reverse birth order.
    // Accumulate maximum expiration for the 126 potentially ambiguous distances.
    static void accumulate(const Event &e, const vd &v, double *mx) {
        int r[B], l[B], nr = 0, nl = 0;
        for (int i = (e.a + 1) * B - 1; i >= e.a * B; --i)
            if (!nr || v[i] < v[r[nr - 1]])
                r[nr++] = i;
        for (int i = e.b * B; i < min(int(v.size()), (e.b + 1) * B); i++)
            if (!nl || v[i] < v[l[nl - 1]])
                l[nl++] = i;
        int i = nr - 1, j = nl - 1, low = (e.d() - 1) * B + 1;
        double time = e.born;
        for (int h = K - 1; h >= 0; --h) {
            while (l[j] - r[i] > low + h && time < e.stop) {
                double a = i ? v[r[i - 1]] : INFINITY, b = j ? v[l[j - 1]] : INFINITY;
                if (min(a, b) >= e.stop) {
                    time = e.stop;
                    break;
                }
                if (a <= b)
                    --i;
                if (b <= a)
                    --j;
                time = max(time, min(a, b));
            }
            mx[h] = max(mx[h], min(time, e.stop));
        }
    }
    void pack(int off, int id, int l, int r, vd &x) {
        if (l >= int(x.size()))
            return;
        int best = -1;
        for (int j = l; j < min(r, (int)x.size()); j++)
            if (x[j] > -INFINITY && (best < 0 || x[j] > x[best]))
                best = j;
        if (best < 0)
            return;
        tops[off + id] = {x[best], best, 0};
        x[best] = -INFINITY;
        if (r - l > 1) {
            int mid = (l + r) >> 1;
            pack(off, 2 * id, l, mid, x);
            pack(off, 2 * id + 1, mid, r, x);
        }
    }
    void build(const vd &v) {
        collect(v);
        sweep();
        for (int i = 0, j; i < int(ev.size()); i = j) {
            int d = ev[i].d();
            j = i + 1;
            while (j < int(ev.size()) && ev[j].d() == d)
                ++j;
            int G = (j - i) / B, P = 1;
            while (P < G)
                P *= 2;
            by[d] = {i, j, (int)tops.size(), P};
            if (!G)
                continue;
            vector<array<double, K>> data(G);
            for (int a = 0; a < G; a++) {
                data[a].fill(-INFINITY);
                for (int h = 0; h < B; h++)
                    accumulate(ev[i + B * a + h], v, data[a].data());
            }
            vd x(G);
            for (int k = 0; k < K; k++) {
                for (int g = 0; g < G; g++)
                    x[g] = data[g][k];
                int off = int(tops.size());
                tops.resize(tops.size() + 2 * P, {-INFINITY, -1, 0});
                pack(off, 1, 0, P, x);
            }
        }
    }
    const vd *raw = nullptr;
    double t;
    int k;
    Out cuts;
    int left(int a) {
        int l = a * B;
        while ((*raw)[l] > t)
            ++l;
        return l;
    }
    int right(int a) {
        int r = min(n, (a + 1) * B) - 1;
        while ((*raw)[r] > t)
            --r;
        return r;
    }
    void check(int id) {
        auto &e = ev[id];
        assert(e.born <= t);
        if (e.stop <= t)
            return;
        ++probes;
        int a = right(e.a), b = left(e.b);
        if (b - a > k)
            cuts.emplace_back(a, b);
    }
    void collectGroups(int start, int prefix, int off, int id, int l, int r) {
        if (l >= prefix)
            return;
        visits++;
        const Top &u = tops[off + id];
        if (u.value <= t)
            return;
        if (u.g < prefix) {
            ++groups;
            int at = start + u.g * B;
            auto old = cuts.size();
            for (int i = at; i < at + B; i++)
                check(i);
            assert(cuts.size() > old);
        }
        if (r - l > 1) {
            int mid = (l + r) >> 1;
            collectGroups(start, prefix, off, 2 * id, l, mid);
            collectGroups(start, prefix, off, 2 * id + 1, mid, r);
        }
    }
    void solve(const vd &v, double threshold, int distance, Out &o) {
        raw = &v;
        t = threshold;
        k = distance;
        cuts.clear();
        groups = visits = probes = definite = tail = 0;
        assert(n == (int)v.size() && k >= 256 && o.empty());
        auto edge = [&](const vector<Edge> &a) {
            int j = int(upper_bound(a.begin(), a.end(), t,
                                    [](double x, const Edge &e) { return x < e.v; }) -
                        a.begin());
            return j ? a[j - 1].pos : -1;
        };
        int firstb = edge(first);
        if (firstb < 0)
            return;
        int rank = int(upper_bound(versions.begin(), versions.end(), t) - versions.begin()) - 1;
        int node = rank < 0 ? -1 : heads[rank];
        while (node != -1) {
            const Fat &f = nodes[node];
            const Event &e = ev[f.id];
            if ((e.d() - 1) * B + 1 <= k)
                break;
            ++definite;
            check(f.id);
            node = f.stamp >= 0 && f.stamp <= rank ? f.alt : f.next;
        }
        assert((LL)cuts.size() == definite);
        for (int d = k / B; d <= k / B + 1 && d < int(by.size()); d++) {
            int r = k - ((d - 1) * B + 1);
            if (r < 0 || r >= K)
                continue;
            const Bucket &q = by[d];
            if (q.begin == q.end)
                continue;
            int stop = upper_bound(ev.begin() + q.begin, ev.begin() + q.end, t,
                                   [](double x, const Event &e) { return x < e.born; }) -
                       ev.begin();
            int prefix = (stop - q.begin) / B;
            if (prefix)
                collectGroups(q.begin, prefix, q.offset + r * 2 * q.base, 1, 0, q.base);
            for (int i = q.begin + B * prefix; i < stop; i++) {
                ++tail;
                check(i);
            }
        }
        assert(groups + definite <= (LL)cuts.size() && probes <= B * LL(cuts.size()) + 2 * (B - 1));
        sort(cuts.begin(), cuts.end());
        int start = left(firstb);
        for (auto [a, b] : cuts) {
            assert(start <= a);
            o.emplace_back(start, a);
            start = b;
        }
        o.emplace_back(start, right(edge(last)));
    }
};
