#pragma once
// Whole-column threshold sessions. One decreasing staircase per group.
// 64 raw values in a physical probe, L consecutive values in a group.
struct Fold {
    int L = 1024, n = 0, m = 0, M = 1;
    double t;
    int k;
    const vd *raw = nullptr;
    vd mu, vers;
    vi heads;
    struct Node {
        int id, h, next, stamp, alt;
    };
    vector<Node> nodes;
    struct Step {
        double until;
        int h;
    };
    struct Change {
        double at;
        int group, h;
    };
    using Lists = vector<vector<Step>>;
    Out cuts;
    vi ids;
    LL work = 0, probes = 0, entries = 0, records = 0, hiStack = 0;
    int aborted = 0;
    Tm s0 = {}, s1 = {}, s2 = {}, s3 = {};
    bool make(const vd &v, int width, int mult = 16) {
        s0 = nowt();
        L = width;
        n = v.size();
        m = (n + L - 1) / L;
        int cap = mult * ((n + 63) / 64) + 64;
        while (M < m)
            M *= 2;
        mu.assign(2 * M, INFINITY);
        for (int j = 0; j < m; j++)
            mu[j + M] = *min_element(v.begin() + j * L, v.begin() + min(n, (j + 1) * L));
        for (int j = M - 1; j; j--)
            mu[j] = min(mu[2 * j], mu[2 * j + 1]);
        Lists rec(m);
        vd peak(L, -INFINITY);
        vi st;
        st.reserve(min(n, min(65536, cap)));
        for (int g = 0; g < m; g++) {
            int a = g * L, b = min(n, a + L);
            fill(peak.begin(), peak.end(), -INFINITY);
            for (int i = a; i <= b; i++) {
                if (i == b && b < n)
                    break;
                while (!st.empty() && (i == n || v[st.back()] >= v[i])) {
                    int q = st.back();
                    st.pop_back();
                    int l = st.empty() ? -1 : st.back();
                    if (i != n && q >= a) {
                        int h = i - 1 - max(l, a);
                        peak[h] = max(peak[h], v[q]);
                    }
                    if (l >= 0 && (l < a || i == n) && i > l + 1) {
                        int j = l / L;
                        if (v[q] > mu[M + j]) {
                            if (++records > cap) {
                                aborted = 2;
                                return false;
                            }
                            rec[j].push_back({v[q], i - l - 1});
                        }
                    }
                }
                if (i < n) {
                    if ((int)st.size() >= cap) {
                        aborted = 1;
                        return false;
                    }
                    st.push_back(i);
                    hiStack = max(hiStack, LL(st.size()));
                }
            }
            double best = mu[M + g];
            for (int h = b - a - 1; h > 0; h--)
                if (peak[h] > best) {
                    if (++records > cap) {
                        aborted = 2;
                        return false;
                    }
                    best = peak[h];
                    rec[g].push_back({best, h});
                }
        }
        s1 = nowt();
        vector<Change> changes;
        changes.reserve(records + m);
        for (int j = 0; j < m; j++) {
            auto &x = rec[j];
            sort(x.begin(), x.end(), [](const Step &a, const Step &b) {
                return a.h > b.h || (a.h == b.h && a.until > b.until);
            });
            double prev = mu[M + j];
            for (auto &z : x)
                if (z.until > prev) {
                    changes.push_back({prev, j, z.h});
                    prev = z.until;
                    ++entries;
                }
            if (prev > mu[M + j] && isfinite(prev))
                changes.push_back({prev, j, 0});
        }
        sort(changes.begin(), changes.end(),
             [](const Change &u, const Change &v) { return u.at < v.at; });
        s2 = nowt();
        order(changes);
        s3 = nowt();
        return true;
    }
    void order(const vector<Change> &cs) {
        // Link a priority-ordered list by height. Equal heights may be in any order.
        vi pos(m, -1), pr(m, -1), nx(m, -1);
        nodes.reserve(2 * entries + 1);
        heads.reserve(cs.size());
        vers.reserve(cs.size());
        // Height buckets for h <= L. Higher keys use a small comparison dictionary.
        // Insert before all equal heights. Heap-index bit summaries give the next bucket.
        int sz = 1;
        while (sz <= L)
            sz *= 2;
        vi first(sz, -1);
        map<int, int> far;
        vector<unsigned char> nz(2 * sz, 0);
        auto setmark = [&](int h, int yes) {
            int a = sz + h;
            nz[a] = yes;
            while ((a >>= 1) > 0) {
                int v = nz[a * 2] | nz[a * 2 + 1];
                if (nz[a] == v)
                    break;
                nz[a] = v;
            }
        };
        auto higher = [&](int h) {
            int u = sz + h;
            while (u > 1) {
                if (!(u & 1) && nz[u + 1]) {
                    u++;
                    while (u < sz)
                        u = u * 2 + !nz[2 * u];
                    return first[u - sz];
                }
                u >>= 1;
            }
            return far.empty() ? -1 : far.begin()->second;
        };
        // Buckets store their last group in descending order. Insert at the tail of a tie.
        int head = -1;

        for (auto &x : cs) {
            if (vers.empty() || vers.back() != x.at) {
                vers.push_back(x.at);
                heads.push_back(-1);
            }
            int ver = vers.size() - 1;
            auto relink = [&](int p, int nxt) {
                while (p >= 0) {
                    auto &z = nodes[pos[p]];
                    if (z.stamp == -1 || z.stamp == ver) {
                        z.stamp = ver;
                        z.alt = nxt;
                        return;
                    }
                    Node copy = {p, z.h, nxt, -1, -1};
                    pos[p] = nxt = nodes.size();
                    nodes.push_back(copy);
                    p = pr[p];
                }
                head = nxt;
            };
            int j = x.group;
            if (pos[j] >= 0) {
                int a = pr[j], b = nx[j], h = nodes[pos[j]].h;
                if (b < 0 || nodes[pos[b]].h != h) {
                    int rep = (a >= 0 && nodes[pos[a]].h == h) ? a : -1;
                    if (h <= L) {
                        first[h] = rep;
                        if (rep < 0)
                            setmark(h, 0);
                    } else if (rep >= 0)
                        far[h] = rep;
                    else
                        far.erase(h);
                }

                if (b >= 0)
                    pr[b] = a;
                if (a >= 0)
                    nx[a] = b;
                relink(a, b < 0 ? -1 : pos[b]);
                pos[j] = -1;
            }
            if (x.h) {
                int a;
                if (x.h <= L) {
                    if (first[x.h] < 0) {
                        a = higher(x.h);
                        setmark(x.h, 1);
                    } else
                        a = first[x.h];
                    first[x.h] = j;
                } else {
                    auto it = far.lower_bound(x.h);
                    a = it == far.end() ? -1 : it->second;
                    if (it != far.end() && it->first == x.h)
                        it->second = j;
                    else
                        far.emplace_hint(it, x.h, j);
                }
                int b = a < 0 ? (head < 0 ? -1 : nodes[head].id) : nx[a];
                pr[j] = a;
                nx[j] = b;
                if (a >= 0)
                    nx[a] = j;
                if (b >= 0)
                    pr[b] = j;
                pos[j] = nodes.size();
                nodes.push_back({j, x.h, b < 0 ? -1 : pos[b], -1, -1});
                relink(a, pos[j]);
            }
            heads.back() = head;
        }
        assert((LL)nodes.size() <= 3 * entries);
    }
    template <class T> void wire(T &f) {
        f.scalar(L);
        f.scalar(n);
        f.scalar(m);
        f.scalar(M);
        f.vec(mu);
        f.vec(vers);
        f.vec(heads);
        f.vec(nodes);
    }
    int seek(int j) const {
        if (j >= m)
            return -1;
        int u = M + j;
        while (mu[u] > t) {
            while (u > 1 && (u & 1))
                u >>= 1;
            if (u == 1)
                return -1;
            ++u;
        }
        while (u < M) {
            u *= 2;
            u += mu[u] > t;
        }
        return u - M;
    }

#ifdef ANCHOR_FRAMES
    inline U hit(int base) const { return blocks.mask(base, t); }
#else
    inline U hit(int base) const {
        const auto &v = *raw;
        U ans = 0;
#ifdef __AVX512F__
        if (base + 64 <= n) {
            auto lim = _mm512_set1_pd(t);

#pragma GCC unroll 8
            for (int h = 0; h < 64; h += 8)
                ans |= U(_mm512_cmp_pd_mask(_mm512_loadu_pd(v.data() + base + h), lim, _CMP_LE_OQ))
                       << h;
            return ans;
        }
#endif
        for (int i = base; i < min(base + 64, n); i++)
            ans |= U(v[i] <= t) << (i - base);
        return ans;
    }

#endif
    int edge(int g, bool right) {
        assert(g >= 0 && g < m && mu[M + g] <= t);
        int a = g * L, b = min(n, a + L);
        for (int i = right ? (b - 1) / 64 * 64 : a; i >= a && i < b; i += right ? -64 : 64) {
            U w = hit(i);
            ++probes;
            if (w)
                return i + (right ? 63 - __builtin_clzll(w) : __builtin_ctzll(w));
        }
        abort();
    }
    void scan(int j, int last) {
        ++work;
        int a = j * L, b = min(a + L, n), end = -1;
        if (k >= L - 1) {
            if (j == last)
                return;
            end = edge(j, true);
        } else {
            for (int i = a; i < b; i += 64) {
                U w = hit(i);
                ++probes;
                if (!w)
                    continue;
                int first = i + __builtin_ctzll(w);
                if (end >= 0 && first - end > k)
                    cuts.emplace_back(end, first);
                end = i + 63 - __builtin_clzll(w);
                if (end - first > k) {
                    U mask = w;
                    int len = 1;
                    while (len * 2 <= k) {
                        mask |= mask << len;
                        len *= 2;
                    }
                    if (len < k)
                        mask |= mask << (k - len);
                    U starts = (w & (w - 1)) & ~(mask << 1);
                    while (starts) {
                        int x = __builtin_ctzll(starts);
                        U lefts = w & ((U(1) << x) - 1);
                        cuts.emplace_back(i + 63 - __builtin_clzll(lefts), i + x);
                        starts &= starts - 1;
                    }
                }
            }
        }
        if (j != last) {
            int u = seek(j + 1);
            assert(u > j);
            if (u * L + L - 1 - end > k) {
                int y = edge(u, false);
                if (y - end > k)
                    cuts.emplace_back(end, y);
            }
        }
    }
    void ask(const vd &v, double T, int gap, Out &o) {
        raw = &v;
        t = T;
        k = gap;
        cuts.clear();
        o.clear();
        work = probes = 0;
        if (mu[1] > t)
            return;
        int i = 1;
        while (i < M)
            i = i * 2 + (mu[2 * i + 1] <= t);
        int last = i - M;
        int h = int(upper_bound(vers.begin(), vers.end(), t) - vers.begin()) - 1;
        int p = h < 0 ? -1 : heads[h];
        ids.clear();
        while (p != -1) {
            const auto &u = nodes[p];
            if (u.h < gap)
                break;
            ids.push_back(u.id);
            if (gap < 256 && 3 * int(ids.size()) >= m) {

#ifdef ANCHOR_FRAMES
                blocks.all(T, gap, o);
#else
                shortscan(v, T, gap, o);
#endif

                probes = (n + 63) / 64;
                work = -LL(ids.size());
                assert(-work <= 2 * LL(o.size()) && probes <= 6 * (L / 64) * LL(o.size()));
                return;
            }
            p = u.stamp >= 0 && u.stamp <= h ? u.alt : u.next;
        }
        sort(ids.begin(), ids.end());
        for (int j : ids)
            scan(j, last);
        int start = edge(seek(0), false);
        for (auto [x, y] : cuts) {
            assert(x >= start && y - x > gap);
            o.emplace_back(start, x);
            start = y;
        }
        o.emplace_back(start, edge(last, true));
        assert(work <= 2 * LL(o.size()) && probes <= (L / 64) * (2 * work + 2));
    }
};
