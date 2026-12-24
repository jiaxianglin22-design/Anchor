#pragma once
// A threshold sweep using a partially persistent list of raw adjacent pairs,
// in descending distance. Ray stores all nontrivial pairs. Ray256 stores d>255
// (in fact only d>256 is needed) and scans small k exactly.
struct RawList : Cert {
    void buildRaw(const vd &v, int cutoff) {
        n = v.size();
        vi st;
        for (int j = 0; j < n; j++) {
            if (!j || v[j] < first.back().v)
                first.push_back({v[j], j, 0});
            double stop = INFINITY;
            auto emit = [&](int i) {
                if (j - i <= cutoff)
                    return;
                double lo = max(v[i], v[j]);
                assert(lo < stop);
                ev.push_back({lo, stop, i, j});
            };
            while (!st.empty() && v[st.back()] > v[j]) {
                int i = st.back();
                st.pop_back();
                emit(i);
                stop = v[i];
            }
            if (!st.empty()) {
                int i = st.back();
                emit(i);
                if (v[i] == v[j])
                    st.pop_back();
            }
            st.push_back(j);
        }
        for (int i = n - 1; i >= 0; i--)
            if (last.empty() || v[i] < last.back().v)
                last.push_back({v[i], i, 0});
        reverse(first.begin(), first.end());
        reverse(last.begin(), last.end());
        sweep();
    }
    // store endpoints only, interval keys no longer needed in the query loop
    Out ends;
    void wire(IO &f) {
        int tag = 9301;
        f.scalar(tag);
        assert(tag == 9301);
        f.scalar(n);
        if (f.wr)
            for (const auto &e : ev)
                ends.emplace_back(e.a, e.b);
        f.vec(first);
        f.vec(last);
        f.vec(ends);
        f.vec(nodes);
        f.vec(versions);
        f.vec(heads);
    }
    void solveRaw(double u, int dist, Out &out) {
        visits = 0;
        cuts.clear();
        auto bound = [&](const vector<Edge> &a) {
            auto it =
                upper_bound(a.begin(), a.end(), u, [](double t, const Edge &e) { return t < e.v; });
            return it == a.begin() ? -1 : prev(it)->pos;
        };
        int start = bound(first);
        if (start < 0)
            return;
        int r = int(upper_bound(versions.begin(), versions.end(), u) - versions.begin()) - 1;
        int p = r < 0 ? -1 : heads[r];
        while (p != -1) {
            visits++;
            const auto &f = nodes[p];
            auto [i, j] = ends[f.id];
            if (j - i <= dist)
                break;
            cuts.emplace_back(i, j);
            p = f.stamp >= 0 && f.stamp <= r ? f.alt : f.next;
        }
        sort(cuts.begin(), cuts.end());
        for (auto [i, j] : cuts) {
            assert(start <= i);
            out.emplace_back(start, i);
            start = j;
        }
        out.emplace_back(start, bound(last));
    }
};
// Single-result challenge, not a replacement for the general RMQ theorem.
// Bits of strict prefix records for each offset and each d run, packed without padding.
struct HeadIndex : Cert {
    vector<uint64_t> bits;
    vi before;
    void buildHead(const vd &v) {
        build(v);
        bits.assign((K * ev.size() + 63) / 64, 0);
        for (int i = 0; i < (int)ev.size();) {
            auto &q = by[ev[i].d()];
            int len = q.end - i;
            double best[K];
            fill(best, best + K, -INFINITY);
            for (int j = i; j < q.end; j++) {
                double a[K];
                fill(a, a + K, -INFINITY);
                accumulate(ev[j], v, a);
                for (int h = 0; h < K; h++)
                    if (a[h] > best[h]) {
                        best[h] = a[h];
                        size_t id = size_t(i) * K + h * size_t(len) + j - i;
                        bits[id / 64] |= 1ULL << (id % 64);
                    }
            }
            i = q.end;
        }
        int prev = -1;
        for (int i = 0; i < int(bits.size()); i++) {
            before.push_back(prev);
            if (bits[i])
                prev = i;
        }
    }
    void wire(IO &f) {
        int tag = 9302;
        f.scalar(tag);
        assert(tag == 9302);
        io(f);
        f.vec(bits);
        f.vec(before);
    }
    void solveHead(const vd &v, double u, int dist, Out &out) {
        raw = &v;
        k = dist;
        t = u;
        probes = 0;
        visits = 0;
        cuts.clear();
        auto fallback = [&]() {
            LL old = probes;
            solve(v, u, dist, out);
            probes += old;
        };
        int r = int(upper_bound(versions.begin(), versions.end(), u) - versions.begin()) - 1;
        int p = r < 0 ? -1 : heads[r];
        if (p != -1 && (ev[nodes[p].id].d() - 1) * B + 1 > dist) {
            fallback();
            return;
        }
        for (int d = k / B; d <= k / B + 1 && d < int(by.size()); d++) {
            int h = k - ((d - 1) * B + 1);
            if (h < 0 || h >= K)
                continue;
            auto &q = by[d];
            int n0 = upper_bound(ev.begin() + q.begin, ev.begin() + q.end, t,
                                 [](double x, const Event &e) { return x < e.born; }) -
                     ev.begin() - q.begin;
            if (!n0)
                continue;
            size_t off = size_t(K) * q.begin + size_t(h) * (q.end - q.begin), end = off + n0 - 1;
            int j = end / 64;
            auto mask = bits[j] & (~0ULL >> (63 - end % 64));
            if (!mask) {
                j = before[j];
                assert(j >= 0);
                mask = bits[j];
            }
            int arg = int(64LL * j + 63 - __builtin_clzll(mask) - off);
            assert(0 <= arg && arg < n0);
            check(q.begin + arg);
            if (!cuts.empty()) {
                fallback();
                return;
            }
        }
        auto bound = [&](const vector<Edge> &a) {
            auto it =
                upper_bound(a.begin(), a.end(), u, [](double t, const Edge &e) { return t < e.v; });
            return it == a.begin() ? -1 : prev(it)->pos;
        };
        int i = bound(first);
        if (i < 0)
            return;
        out.emplace_back(left(i), right(bound(last)));
        assert(probes <= 2);
    }
};
