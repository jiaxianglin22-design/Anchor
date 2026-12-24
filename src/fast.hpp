// Storage and query operations are inherited. The payload layouts do not change.
struct Fast : Anchor {
    // Include within a Cert subclass. ev has the order of Cert::collect(raw,true).
    void fast_sweep(vi *birth = nullptr) {
        const int N = int(ev.size()), M = (n + B - 1) / B;
        if (birth) {
            birth->clear();
            birth->reserve(N);
        }
        if (!N)
            return;
        struct Action {
            double t;
            int code;
        };
        vector<Action> actions;
        actions.reserve(2 * size_t(N));
        for (int id = 0; id < N; ++id) {
            actions.push_back({ev[id].born, id});
            if (isfinite(ev[id].stop))
                actions.push_back({ev[id].stop, id - N});
        }
        sort(actions.begin(), actions.end(), [](const Action &a, const Action &b) {
            return a.t < b.t || (a.t == b.t && a.code < b.code);
        });
        // A bit per nonempty distance, then one per nonempty word, recursively.
        using W = unsigned long long;
        vector<vector<W>> marks;
        for (int count = M; count > 1;) {
            count = (count + 63) / 64;
            marks.emplace_back(count, 0);
        }
        auto toggle = [&](int d) {
            for (auto &row : marks) {
                W &word = row[d >> 6];
                W old = word;
                word ^= W(1) << (d & 63);
                if (old && word)
                    break;
                d >>= 6;
            }
        };
        auto higher = [&](int d) {
            for (int h = 0; h < int(marks.size()); ++h) {
                W word = marks[h][d >> 6] & ((~W(1)) << (d & 63));
                if (word) {
                    int p = (d & ~63) + __builtin_ctzll(word);
                    while (h) {
                        --h;
                        p = p * 64 + __builtin_ctzll(marks[h][p]);
                    }
                    return p;
                }
                d >>= 6;
            }
            return -1;
        };
        // id N is a sentinel preceding the first live event.
        vi tailOf(M, N), before(N + 1, N), after(N + 1, N), pos(N + 1, -1);
        int head = -1;
        nodes.reserve(2 * size_t(N));
        for (const auto &u : actions) {
            if (versions.empty() || versions.back() != u.t) {
                versions.push_back(u.t);
                heads.push_back(-1);
            }
            const int version = int(versions.size()) - 1;
            int prev, dest;
            if (u.code >= 0) {
                int id = u.code, d = ev[id].d();
                if (birth)
                    birth->push_back(id);
                prev = tailOf[d];
                if (prev == N) {
                    int p = higher(d);
                    if (p >= 0)
                        prev = tailOf[p];
                    toggle(d);
                }
                int next = after[prev];
                after[prev] = before[next] = tailOf[d] = id;
                before[id] = prev;
                after[id] = next;
                dest = pos[id] = int(nodes.size());
                nodes.push_back({id, pos[next], -1, -1});
            } else {
                int id = u.code + N, d = ev[id].d();
                prev = before[id];
                int next = after[id];
                after[prev] = next;
                before[next] = prev;
                if (tailOf[d] == id) {
                    if (prev != N && ev[prev].d() == d)
                        tailOf[d] = prev;
                    else {
                        tailOf[d] = N;
                        toggle(d);
                    }
                }
                dest = pos[next];
            }
            while (prev != N) {
                auto &p = nodes[pos[prev]];
                if (p.stamp < 0 || p.stamp == version) {
                    p.stamp = version;
                    p.alt = dest;
                    break;
                }
                const int child = dest;
                dest = pos[prev] = int(nodes.size());
                nodes.push_back({prev, child, -1, -1});
                prev = before[prev];
            }
            if (prev == N)
                head = dest;
            heads.back() = head;
        }
        assert(nodes.size() <= 3 * size_t(N));
    }

    // Insert into the public section of the Anchor-like class.
    struct StackKey {
        double key;
        int count;
    };
    int row_replays = 0;
    void fast_rows(const vd &v) {
        const int N = int(chain.size());
        if (!N)
            return;
        // Per-residue *run* budgets, not a worst-case N double stack per residue.
        const int cap = B + (N + B - 1) / B;
        struct State {
            vector<StackKey> s;
            int next = 0;
            bool spill = false;
        };
        array<State, B> state;
        for (auto &r : longrow) {
            r.n = N;
            r.M = (N + B - 1) / B;
            while (r.P < r.M)
                r.P *= 2;
            r.shape.resize(r.M);
            r.before.resize(r.M);
            r.tree.resize(2 * r.P);
        }
        constexpr int T = 32;
        alignas(64) double tile[B][T];
        int g = 1;
        for (int base = 0; base < N; base += T) {
            const int count = min(T, N - base);
            for (int t = 0; t < count; ++t) {
                const int i = base + t;
                while (offset[g + 1] <= i)
                    ++g;
                auto &e = ev[chain[i]];
                int a = e.a * B, b = e.b * B;
                // Merge two running minima in descending order, preserving equal-key ordering.
                double u = v[a + B - 1], w = v[b];
                int l = B - 1, r = 0;
                bool upper = (g == e.d());
                if (!upper)
                    tile[0][t] = e.stop;
                int out = upper ? 1 - B : 1;
                while (out < B) {
                    if (out >= 0)
                        tile[out][t] = min(e.stop, max(u, w));
                    ++out;
                    if (u >= w) {
                        u = l ? min(u, v[a + (--l)]) : double(-INFINITY);
                    } else {
                        ++r;
                        w = r < B ? min(w, b + r < n ? v[b + r] : double(INFINITY))
                                  : double(-INFINITY);
                    }
                }
                if (upper)
                    tile[B - 1][t] = -INFINITY;
            }
            for (int h = 0; h < B; ++h) {
                auto &d = state[h];
                if (d.spill)
                    continue;
                auto &s = d.s;
                auto *shape = longrow[h].shape.data();
                int z = d.next;
                for (int t = 0; t < count; ++t) {
                    double y = tile[h][t];
                    while (!s.empty() && s.back().key < y) {
                        z += s.back().count;
                        s.pop_back();
                    }
                    if (!s.empty() && s.back().key == y)
                        ++s.back().count;
                    else {
                        if (int(s.size()) == cap) {
                            d.spill = true;
                            ++row_replays;
                            break;
                        }
                        s.push_back({y, 1});
                    }
                    shape[z >> 7].mark(z & 127);
                    ++z;
                }
                d.next = z;
            }
        }
        // Replay only the overflowed rows in a single increasing residue pass.
        if (row_replays) {
            struct Ptr {
                int l, r, h;
                double a, b;
            };
            vector<Ptr> ptr;
            ptr.reserve(N);
            for (int id : chain) {
                auto &e = ev[id];
                int l = (e.a + 1) * B - 1, r = e.b * B;
                ptr.push_back({l, r, 0, v[l], v[r]});
            }
            vd f(N);
            for (int r = 0; r < B; ++r)
                if (state[r].spill) {
                    for (int g = 1; g < m; ++g)
                        for (int i = offset[g]; i < offset[g + 1]; ++i) {
                            auto &u = ptr[i];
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
                            while (u.h < h) {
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
                                ++u.h;
                            }
                            f[i] = min(e.stop, max(u.a, u.b));
                        }
                    longrow[r] = packed::Range{};
                    longrow[r].init(f);
                }
        }
        // Rightmost minimum of the stack height before bits in each byte.
        struct Item {
            int delta, minval, pos;
        };
        array<Item, 256> lut;
        for (int u = 0; u < 256; ++u) {
            Item a{0, 0, 0};
            for (int j = 0; j < 8; ++j) {
                if (a.delta <= a.minval) {
                    a.minval = a.delta;
                    a.pos = j;
                }
                a.delta += 2 * ((u >> j) & 1) - 1;
            }
            lut[u] = a;
        }
        for (int r = 0; r < B; ++r)
            if (!state[r].spill) {
                auto &row = longrow[r];
                int sum = 0;
                for (int i = 0; i < row.M; ++i) {
                    row.before[i] = sum;
                    const auto &q = row.shape[i];
                    if (i == row.M - 1 && N % B)
                        row.tree[row.P + i] = row.part(i, 0, 2 * (N % B));
                    else {
                        int z = 2 * sum - i * 128;
                        packed::Min best;
                        for (int j = 0; j < 16; ++j) {
                            auto &a = lut[(q.bits[j >> 3] >> ((j & 7) * 8)) & 255];
                            if (z + a.minval <= best.excess)
                                best = {z + a.minval, i * 128 + j * 8 + a.pos};
                            z += a.delta;
                        }
                        row.tree[row.P + i] = best;
                    }
                    sum += q.prefix(128);
                }
                assert(sum == N);
                for (int i = row.P - 1; i > 0; --i)
                    row.tree[i] = packed::better(row.tree[i * 2], row.tree[2 * i + 1]);
            }
    }

    // Reverse inorder with ties popped. Each null precedes a run of completed
    // nodes; left shifts turn this stream into little-endian preorder bits.
    void fast_short() {
        ng = (adj.size() + B - 1) / B;
        while (H < ng)
            H *= 2;
        for (int k = 1; k < B; k++) {
            shortrow[k].micro.resize(ng);
            shortrow[k].tree.assign(2 * H, -INFINITY);
        }
        for (int j = 0; j < ng; ++j) {
            int lo = j * B, len = min(B, int(adj.size()) - lo);
            alignas(64) double f[B][B];
            for (int i = 0; i < len; ++i) {
                Line y = heights(adj[lo + i]);
                for (int k = 1; k < B; ++k)
                    f[k][i] = y[k];
            }
            for (int k = 1; k < B; ++k) {
                auto &r = shortrow[k];
                auto &u = r.micro[j];
                const double *y = f[k];
                if (k > 1 && !memcmp(f[k], f[k - 1], len * sizeof(double))) {
                    u = shortrow[k - 1].micro[j];
                    r.tree[H + j] = shortrow[k - 1].tree[H + j];
                    continue;
                }
                int p = 0;
                for (int i = 1; i < len; ++i)
                    if (y[i] > y[p])
                        p = i;
                u.best = p;
                r.tree[H + j] = y[p];
                if (len == 1)
                    continue;
                double st[B];
                int top = 0;
                joined::U code = 0;
                for (int i = len - 1; i >= 0; --i)
                    if (i != p) {
                        code <<= 1;
                        while (top && st[top - 1] <= y[i]) {
                            --top;
                            code = (code << 1) | 1;
                        }
                        st[top++] = y[i];
                    }
                u.rest.code = (code << (1 + top)) | ((joined::U(1) << top) - 1);
                u.rest.top = st[0];
            }
        }
        for (int k = 1; k < B; ++k)
            for (int j = H - 1; j > 0; --j)
                shortrow[k].tree[j] = max(shortrow[k].tree[2 * j], shortrow[k].tree[2 * j + 1]);
    }
    template <bool S = true, bool Hshort = true, bool R = true> void optimized(const vd &v) {
        assert(x == nullptr && !v.empty() && v.size() <= 100000000);
        x = &v;
        collect(v, true);
        stamp("collect");
        vi order;
        if constexpr (S)
            fast_sweep(&order);
        else {
            sweep();
            order.resize(ev.size());
            iota(order.begin(), order.end(), 0);
            sort(order.begin(), order.end(),
                 [&](int a, int b) { return tie(ev[a].born, a) < tie(ev[b].born, b); });
        }
        stamp("sweep_birth");
        m = (n + B - 1) / B;
        center.resize(m);
        for (int i = 0; i < m; i++)
            center[i] = min_element(v.begin() + i * B, v.begin() + min(n, i * B + B)) - v.begin();
        offset.assign(m + 2, 0);
        adj.reserve(m);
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
        stamp("center_scatter");
        if constexpr (Hshort)
            fast_short();
        else
            smallbuild();
        stamp("short");
        if constexpr (R)
            fast_rows(v);
        else
            old_rows(v);
        stamp("long");
    }
#ifdef RECORD
    Tm ts = {};
    map<string, Tm> mm;
    void stamp(string s) {
        auto t = nowt();
        mm[s] = t - ts;
        ts = t;
    }
#else
    void stamp(const char *) {}
#endif
    void old_rows(const vd &v) {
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
};
