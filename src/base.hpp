#pragma once
#include <cassert>
#include <climits>
#include <cstring>
#include <bits/stdc++.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/resource.h>
#endif
using namespace std;
using vi = vector<int>;
using vd = vector<double>;
using Pair = pair<int, int>;
using Out = vector<Pair>;
using LL = long long;
enum { RAW, BLOCK, TREE, GATE, PLAIN, OLD, FULL, LEAN, FASTG, DIRECT, M };
const string names[M] = {"raw", "block", "tree", "gate",     "plain",
                         "old", "full",  "lean", "fastgate", "direct"};
// Published control (same 32-point leaves, separate persisted files).
struct Tree {
    int B = 1;
    vector<int> a;
    void init(int n) {
        while (B * 32 < n)
            B *= 2;
    }
    void build(const vector<int> &x) {
        init(x.size());
        a.assign(2 * B, INT_MAX);
        for (int i = 0; i < (int)x.size(); ++i)
            a[B + i / 32] = min(a[B + i / 32], x[i]);
        for (int j = B - 1; j > 0; --j)
            a[j] = min(a[2 * j], a[2 * j + 1]);
    }
    int next(int j, int v, bool back) const {
        int p = j / 32 + B;
        if (a[p] <= v)
            return j;
        while (p > 1) {
            if ((p & 1) == back && a[p ^ 1] <= v) {
                p ^= 1;
                while (p < B) {
                    p = 2 * p + back;
                    if (a[p] > v)
                        p ^= 1;
                }
                return (p - B) * 32 + (back ? 31 : 0);
            }
            p /= 2;
        }
        return back ? -1 : INT_MAX;
    }
    int seek(int l, int r, int v, bool back, const vector<int> &x) const {
        int z = back ? r : l;
        while (l <= z && z <= r) {
            if (x[z] <= v)
                return z;
            int t = next(z, v, back);
            if (t != z) {
                z = t;
                continue;
            }
            if (back)
                z--;
            else
                z++;
        }
        return back ? -1 : INT_MAX;
    }
};
struct G {
    int x, y, lo, hi, u;
};
struct S {
    int x, lo, hi, u;
};
template <class Emit> void gaps(const vector<int> &x, Emit emit) {
    int n = x.size();
    vector<int> b(n + 1), ord(n), l(n), r(n);
    int R = *max_element(x.begin(), x.end()) + 1;
    for (int i = 0; i < n; ++i) {
        b[x[i] + 1]++;
        l[i] = i - 1;
        r[i] = i + 1;
    }
    partial_sum(b.begin(), b.end(), b.begin());
    for (int i = 0; i < n; i++)
        ord[b[x[i]]++] = i;
    auto push = [&](int a, int d, int hi) {
        int lo = max(a < 0 ? -1 : x[a], d == n ? -1 : x[d]);
        assert(lo >= 0 && lo <= hi);
        emit(G{a, d, lo, hi, (a < 0 || d == n) ? n : d - a - 1});
    };
    push(-1, 0, R - 1);
    push(n - 1, n, R - 1);
    for (int j = n - 1; j >= 0; --j) {
        int p = ord[j], a = l[p], d = r[p], v = x[p];
        if (a >= 0)
            r[a] = d;
        if (d < n)
            l[d] = a;
        if ((a >= 0 || d < n) && (a < 0 || x[a] < v) && (d == n || x[d] < v))
            push(a, d, v - 1);
    }
}
// max interior gap length at each threshold, zero for none.
struct Gate {
    int left, right, h;
};
struct Cut {
    int a, b, lo, hi;
    int height() const { return b - a - 1; }
};
struct Slice {
    int hi, end;
};
struct Level {
    int p, start;
    vector<Slice> slices;
};
struct Index {
    int n = 0, base = 1;
    vector<Gate> shortcut;
    vector<Cut> rows;
    vector<Level> levels;
    // Stack contains strict suffix minima in increasing position and rank.
    // Each removal closes at most one visible pair. Equal rank replaces its predecessor.
    void build(const vi &x, int R, int cutoff) {
        n = x.size();
        base = cutoff;
        shortcut.assign(R, {n, -1, 0});
        levels.clear();
        rows.clear();
        int B = 1;
        while (B < R)
            B *= 2;
        vi mx(2 * B);
        vi st;
        vector<Cut> pool;
        auto close = [&](int a, int b, int low, int stop) {
            int u = b - a - 1;
            if (!u)
                return;
            assert(low < stop);
            if (u >= cutoff)
                pool.push_back({a, b, low, stop - 1});
            for (int l = low + B, r = stop + B; l < r; l >>= 1, r >>= 1) {
                if (l & 1) {
                    mx[l] = max(mx[l], u);
                    l++;
                }
                if (r & 1) {
                    --r;
                    mx[r] = max(mx[r], u);
                }
            }
        };
        for (int b = 0; b < n; b++) {
            int v = x[b], stop = R;
            auto &a = shortcut[v];
            if (a.left == n)
                a.left = b;
            a.right = b;
            while (!st.empty() && x[st.back()] > v) {
                int i = st.back();
                st.pop_back();
                close(i, b, x[i], stop);
                stop = x[i];
            }
            if (!st.empty()) {
                int i = st.back();
                close(i, b, v, stop);
                if (x[i] == v)
                    st.pop_back();
            }
            st.push_back(b);
        }
        for (int i = 2; i < 2 * B; i++)
            mx[i] = max(mx[i], mx[i / 2]);
        for (int i = 0; i < R; ++i) {
            auto &a = shortcut[i];
            a.h = mx[i + B];
            if (i) {
                a.left = min(a.left, shortcut[i - 1].left);
                a.right = max(a.right, shortcut[i - 1].right);
            }
        }
        layout(move(pool), R);
    }
    void layout(vector<Cut> pool, int R) {
        if (pool.empty())
            return;
        // Histogram gives the smallest height threshold reducing the pool by at least half.
        vi freq(n + 1);
        for (auto &c : pool)
            freq[c.height()]++;
        vi born(R + 1), dead(R + 1), id(R);
        int p = base;
        while (!pool.empty()) {
            fill(born.begin(), born.end(), 0);
            fill(dead.begin(), dead.end(), 0);
            for (auto &c : pool) {
                born[c.lo]++;
                dead[c.hi + 1]++;
            }
            Level L{p, (int)rows.size(), {}};
            int active = 0, budget = -1;
            for (int v = 0; v < R; v++) {
                active += born[v] - dead[v];
                budget -= born[v] + dead[v];
                if (budget < 0) {
                    L.slices.push_back({v, 0});
                    budget = active / 2;
                }
                id[v] = int(L.slices.size()) - 1;
                L.slices.back().hi = v;
            }
            vi ptr(L.slices.size() + 1);
            for (auto &c : pool) {
                ptr[id[c.lo]]++;
                ptr[id[c.hi] + 1]--;
            }
            int total = 0;
            for (int j = 0; j < (int)L.slices.size(); ++j) {
                total += ptr[j];
                ptr[j] = rows.size();
                L.slices[j].end = ptr[j] + total;
                rows.resize(rows.size() + total);
            }
            for (auto &c : pool)
                for (int j = id[c.lo], h = id[c.hi]; j <= h; j++)
                    rows[ptr[j]++] = c;
            for (size_t j = 0; j < L.slices.size(); j++)
                assert(L.slices[j].end == ptr[j]);
            levels.push_back(move(L));
            int remain = pool.size();
            while (remain > int(pool.size() / 2)) {
                assert(p < n);
                remain -= freq[p++];
            }
            int w = 0;
            for (auto &c : pool)
                if (c.height() >= p)
                    pool[w++] = c;
            assert(w == remain);
            pool.resize(w);
        }
    }
    int loc(int v, int k, int &lo, int &hi) const {
        int l = 0, r = levels.size();
        while (l + 1 < r) {
            int m = (l + r) / 2;
            if (levels[m].p <= k)
                l = m;
            else
                r = m;
        }
        auto &L = levels[l];
        auto &a = L.slices;
        int t =
            lower_bound(a.begin(), a.end(), v, [](const Slice &s, int key) { return s.hi < key; }) -
            a.begin();
        lo = t ? a[t - 1].end : L.start;
        hi = a[t].end;
        return L.p;
    }
    void report(int v, int k, Out &o) const {
        int l, h;
        loc(v, k, l, h);
        int left = shortcut[v].left;
        for (int j = l; j < h; ++j) {
            const auto &c = rows[j];
            if ((unsigned(v - c.lo) <= unsigned(c.hi - c.lo)) & (c.b - c.a > k)) {
                o.emplace_back(left, c.a);
                left = c.b;
            }
        }
        o.emplace_back(left, shortcut[v].right);
    }
};
inline void birth(Cut &c, const vd &v, double low) {
    int r = min((c.a + 1) * 64, (int)v.size()) - 1, l = c.b * 64;
    while (v[r] > low)
        --r;
    while (v[l] > low)
        ++l;
    assert(r / 64 == c.a && l / 64 == c.b);
    c.a = r;
    c.b = l;
}
struct Method {
    int m = 0, n = 0;
    vi x;
    vd val, dict;
    Tree tree;
    vector<G> g;
    Index idx;
    Out o, tmp;
    // Raw scalar comparisons suffice to enumerate all long gaps and exterior changes.
    // No rank allocation per input position. Prefix, suffix and gap keys are merged.
    void direct(const vd &a, bool onlyGate, int c = 32, const vd *rawcap = nullptr) {
        assert(c == 1 || c == 3 || c == 32 || c == 256);
        int n = a.size();
        idx.n = n;
        idx.base = c;
        vi st;
        vector<Cut> events;
        vector<int> left, right;
        auto gap = [&](int i, int j, int low, int stop) {
            if (j - i <= c)
                return;
            assert(stop >= 0 && a[low] < a[stop]);
            events.push_back({i, j, low, stop});
            dict.push_back(a[low]);
            dict.push_back(a[stop]);
        };
        for (int j = 0; j < n; j++) {
            if (left.empty() || a[j] < a[left.back()]) {
                left.push_back(j);
                dict.push_back(a[j]);
            }
            int stop = -1;
            while (!st.empty() && a[st.back()] > a[j]) {
                int i = st.back();
                st.pop_back();
                gap(i, j, i, stop);
                stop = i;
            }
            if (!st.empty()) {
                int i = st.back();
                gap(i, j, j, stop);
                if (a[i] == a[j])
                    st.pop_back();
            }
            st.push_back(j);
        }
        for (int j = n - 1; j >= 0; --j)
            if (right.empty() || a[j] < a[right.back()]) {
                right.push_back(j);
                dict.push_back(a[j]);
            }
        sort(dict.begin(), dict.end());
        dict.erase(unique(dict.begin(), dict.end()), dict.end());
        int R = dict.size(), B = 1;
        while (B < R)
            B *= 2;
        vi mx(2 * B);
        idx.shortcut.resize(R);
        auto rank = [&](int j) {
            return int(lower_bound(dict.begin(), dict.end(), a[j]) - dict.begin());
        };
        for (auto &g : events) {
            g.lo = rank(g.lo);
            g.hi = rank(g.hi) - 1;
            int u = g.height();
            // Optional: change the gate's unit to the real distance at pair birth.
            if (rawcap) {
                auto c = g;
                birth(c, *rawcap, dict[g.lo]);
                u = c.b - c.a;
            }
            for (int l = g.lo + B, r = g.hi + B + 1; l < r; l >>= 1, r >>= 1) {
                if (l & 1) {
                    mx[l] = max(mx[l], u);
                    l++;
                }
                if (r & 1) {
                    --r;
                    mx[r] = max(mx[r], u);
                }
            }
        }
        for (int i = 2; i < 2 * B; i++)
            mx[i] = max(mx[i], mx[i / 2]);
        int l = n, b = -1;
        for (int j = 0; j < R; j++) {
            while (!left.empty() && a[left.back()] <= dict[j]) {
                l = left.back();
                left.pop_back();
            }
            while (!right.empty() && a[right.back()] <= dict[j]) {
                b = right.back();
                right.pop_back();
            }
            assert(l <= b);
            idx.shortcut[j] = {l, b, mx[B + j]};
        }
        if (!onlyGate)
            idx.layout(move(events), R);
        // Only AFTER hierarchy selection, use original positions in these two fields.
        if (rawcap)
            for (auto &e : idx.rows)
                birth(e, *rawcap, dict[e.lo]);
    }
    void build(int kind, const vi &r, const vd &d, const vd &raw) {
        m = kind;
        n = raw.size();
        if (m == PLAIN) {
            val = raw;
            return;
        }
        if (m == DIRECT || m == FASTG) {
            direct(raw, m == FASTG);
            return;
        }
        dict = d;
        if (m <= GATE || m == LEAN) {
            x = r;
            if (m == TREE || m == GATE || m == LEAN)
                tree.build(x);
        }
        if (m == OLD) {
            g.reserve(n + 1);
            gaps(r, [&](G v) { g.push_back(v); });
            sort(g.begin(), g.end(), [](auto &l, auto &r) { return l.u < r.u; });
        }
        if (m == GATE || m == FULL || m == LEAN)
            idx.build(r, d.size(), m == GATE ? n : (m == FULL ? 1 : 32));
    }
    template <bool withTree, typename V, typename T> void byblock(const V &a, T v, int k) {
        int l = -1, b = -1;
        for (int p = 0; p < n; p += k) {
            int i = p, j = min(n, p + k) - 1;
            if constexpr (withTree) {
                i = tree.seek(p, j, v, false, x);
                if (i > j)
                    continue;
                j = tree.seek(i, j, v, true, x);
            } else {
                while (i <= j && a[i] > v)
                    i++;
                if (i > j)
                    continue;
                while (j > i && a[j] > v)
                    j--;
            }
            if (l < 0)
                l = i;
            else if (i - b > k) {
                o.emplace_back(l, b);
                l = i;
            }
            b = j;
        }
        if (l >= 0)
            o.emplace_back(l, b);
    }
    __attribute__((noinline)) void query(double t, int k) {
        o.clear();
        if (m == PLAIN) {
            byblock<false>(val, t, k);
            return;
        }
        if ((m == DIRECT || m == FASTG) && k < 32) {
            byblock<false>(val, t, k);
            return;
        }
        int v = int(upper_bound(dict.begin(), dict.end(), t) - dict.begin()) - 1;
        if (v < 0)
            return;
        if (m == GATE || m == FULL || m == LEAN || m == FASTG || m == DIRECT) {
            auto &r = idx.shortcut[v];
            if (k > r.h) {
                o.emplace_back(r.left, r.right);
                return;
            }
            if (m == FASTG) {
                byblock<false>(val, t, k);
                return;
            }
            if (m != GATE && k >= idx.base) {
                idx.report(v, k, o);
                return;
            }
        }
        if (m == OLD) {
            tmp.clear();
            auto it = lower_bound(g.begin(), g.end(), k, [](auto &h, int k) { return h.u < k; });
            for (; it != g.end(); ++it)
                if (it->lo <= v && v <= it->hi)
                    tmp.emplace_back(it->x, it->y);
            sort(tmp.begin(), tmp.end(), [](auto &a, auto &b) { return a.second < b.second; });
            for (size_t i = 1; i < tmp.size(); i++)
                o.emplace_back(tmp[i - 1].second, tmp[i].first);
        } else if (m == RAW) {
            int l = -1, b = -1;
            for (int i = 0; i < n; i++)
                if (x[i] <= v) {
                    if (l < 0)
                        l = i;
                    else if (i - b > k) {
                        o.emplace_back(l, b);
                        l = i;
                    }
                    b = i;
                }
            if (l >= 0)
                o.emplace_back(l, b);
        } else if (m == BLOCK)
            byblock<false>(x, v, k);
        else
            byblock<true>(x, v, k);
    }
    // Actual binary serialization, including the v and level directories.
    void transfer(bool writing, string path) {
        if (m == PLAIN) {
            assert(!writing);
            ifstream in(path, ios::binary);
            val.resize(n);
            assert(in.read((char *)val.data(), n * sizeof(double)));
            return;
        }
        FILE *f = fopen(path.c_str(), writing ? "wb" : "rb");
        assert(f);
        auto bytes = [&](void *p, size_t s) {
            if (s)
                assert((writing ? fwrite(p, 1, s, f) : fread(p, 1, s, f)) == s);
        };
        auto vec = [&](auto &a) {
            size_t z = a.size();
            bytes(&z, sizeof z);
            if (!writing)
                a.resize(z);
            bytes(a.data(), z * sizeof(a[0]));
        };
        bytes(&n, 4);
        vec(dict);
        vec(x);
        vec(tree.a);
        tree.init(n);
        vec(g);
        idx.n = n;
        bytes(&idx.base, 4);
        vec(idx.shortcut);
        vec(idx.rows);
        size_t h = idx.levels.size();
        bytes(&h, sizeof h);
        if (!writing)
            idx.levels.resize(h);
        for (auto &L : idx.levels) {
            bytes(&L.p, 4);
            bytes(&L.start, 4);
            vec(L.slices);
        }
        if (writing) {
            assert(!fflush(f));
            assert(!fsync(fileno(f)));
        }
        assert(!fclose(f));
    }
};
