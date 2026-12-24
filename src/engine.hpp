#pragma once
#ifdef NDEBUG
#error The benchmark uses checked calls. Compile without NDEBUG.
#endif
#ifdef _WIN32
#include <io.h>
#define fsync _commit
#endif
#include "base.hpp"
#include "scan.hpp"
#ifdef ANCHOR_FRAMES
#include "frames.hpp"
#endif
#include <sqlite3.h>
using U = uint64_t;
struct Tm {
    LL cpu, wall;
};
#ifdef _WIN32
Tm nowt() {
    return {0, chrono::duration_cast<chrono::nanoseconds>(
                   chrono::steady_clock::now().time_since_epoch())
                   .count()};
}
#else
LL tnow(clockid_t c) {
    timespec x;
    assert(clock_gettime(c, &x) == 0);
    return x.tv_sec * 1000000000LL + x.tv_nsec;
}
Tm nowt() {
    return {tnow(CLOCK_PROCESS_CPUTIME_ID), tnow(CLOCK_MONOTONIC)};
}
#endif
Tm operator-(Tm a, Tm b) {
    return {a.cpu - b.cpu, a.wall - b.wall};
}
ostream &operator<<(ostream &o, Tm a) {
    return o << a.cpu << "," << a.wall;
}
using St = sqlite3_stmt *;
struct DB {
    sqlite3 *db = nullptr;
    void ok(int i) {
        if (i != SQLITE_OK) {
            cerr << i << " " << sqlite3_errmsg(db) << endl;
            abort();
        }
    }
    void sql(const string &q) { ok(sqlite3_exec(db, q.c_str(), nullptr, nullptr, nullptr)); }
    St prep(string q) {
        St p;
        ok(sqlite3_prepare_v2(db, q.c_str(), -1, &p, nullptr));
        return p;
    }
    void open(string path, bool wr) {
        ok(sqlite3_open_v2(path.c_str(), &db,
                           wr ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY,
                           nullptr));
        sql("PRAGMA cache_size=-32768;PRAGMA mmap_size=0;PRAGMA threads=0;PRAGMA "
            "temp_store=MEMORY;");
        if (wr)
            sql("PRAGMA journal_mode=DELETE;PRAGMA synchronous=FULL;BEGIN IMMEDIATE;CREATE TABLE "
                "chunks(seq INTEGER PRIMARY KEY, contents BLOB NOT NULL);");
    }
    void close() {
        ok(sqlite3_close(db));
        db = nullptr;
    }
};
struct IO {
    DB db;
    St stmt;
    bool wr;
    int seq = 0, have = 0;
    const char *at = nullptr;
    IO(string file, bool writing) : wr(writing) {
        db.open(file, wr);
        stmt = db.prep(wr ? "INSERT INTO chunks VALUES(?1,?2)"
                          : "SELECT contents FROM chunks ORDER BY seq");
    }
    void bytes(void *p, size_t n) {
        auto a = (char *)p;
        while (n) {
            if (wr) {
                int len = min<size_t>(n, 1 << 20);
                db.ok(sqlite3_bind_int(stmt, 1, ++seq));
                db.ok(sqlite3_bind_blob(stmt, 2, a, len, SQLITE_STATIC));
                assert(sqlite3_step(stmt) == SQLITE_DONE);
                db.ok(sqlite3_reset(stmt));
                db.ok(sqlite3_clear_bindings(stmt));
                n -= len;
                a += len;
            } else {
                if (!have) {
                    assert(sqlite3_step(stmt) == SQLITE_ROW);
                    at = (const char *)sqlite3_column_blob(stmt, 0);
                    have = sqlite3_column_bytes(stmt, 0);
                    assert(have);
                }
                size_t l = min<size_t>(have, n);
                memcpy(a, at, l);
                n -= l;
                a += l;
                at += l;
                have -= l;
            }
        }
    }
    template <class X> void scalar(X &v) { bytes(&v, sizeof(v)); }
    template <class V> void vec(V &a) {
        size_t z = a.size();
        scalar(z);
        if (!wr)
            a.resize(z);
        bytes(a.data(), z * sizeof(a[0]));
    }
    void close() {
        if (!wr)
            assert(have == 0 && sqlite3_step(stmt) == SQLITE_DONE);
        db.ok(sqlite3_finalize(stmt));
        if (wr)
            db.sql("COMMIT");
        db.close();
    }
};
void source(string name, vd &v, bool write) {
    IO x(name, write);
    x.vec(v);
    x.close();
}
struct MinTree {
    int B = 1;
    vd t;
    void make(const vd &a) {
        while (B * 32 < (int)a.size())
            B *= 2;
        t.assign(2 * B, INFINITY);
        for (int i = 0; i < (int)a.size(); i++)
            t[B + i / 32] = min(t[B + i / 32], a[i]);
        for (int i = B - 1; i; i--)
            t[i] = min(t[2 * i], t[2 * i + 1]);
    }
    int seek(int l, int r, double v, int back) const {
        int p = back ? r : l;
        while (p >= l && p <= r) {
            if (raw[p] <= v)
                return p;
            int i = p / 32 + B;
            if (t[i] <= v) {
                p += back ? -1 : 1;
                continue;
            }
            while (i > 1 && ((i & 1) != back || t[i ^ 1] > v))
                i /= 2;
            if (i == 1)
                return -1;
            i ^= 1;
            while (i < B) {
                i = i * 2 + back;
                if (t[i] > v)
                    i ^= 1;
            }
            p = (i - B) * 32 + (back ? 31 : 0);
        }
        return -1;
    }
    const double *raw = nullptr;
};

struct Small {
    Method d;
    int b = 8;
    bool only = false;
    void build(const vd &v, int width, bool gate) {
        b = width;
        only = gate;
        vd minima;
        minima.reserve((v.size() + b - 1) / b);
        for (int i = 0; i < int(v.size()); i += b)
            minima.push_back(*min_element(v.begin() + i, v.begin() + min(i + b, (int)v.size())));
        d.direct(minima, gate, 1);
    }
    LL bytes() const {
        LL n = 8 * d.dict.capacity() + 12 * d.idx.shortcut.capacity() + 16 * d.idx.rows.capacity() +
               sizeof(Level) * d.idx.levels.capacity();
        for (auto &l : d.idx.levels)
            n += 8 * l.slices.capacity();
        return n;
    }
    void solve(Method &a, double v, int k, LL &w) {
        if (k < 2 * b - 1) {
            shortscan(a.val, v, k, a.o);
            return;
        }
        int p = (k + 1) / b - 1,
            j = upper_bound(d.dict.begin(), d.dict.end(), v) - d.dict.begin() - 1;
        w = 0;
        if (j < 0)
            return;
        auto &h = d.idx.shortcut[j];
        auto left = [&](int u) {
            int x = u * b;
            while (a.val[x] > v)
                ++x;
            return x;
        };
        auto right = [&](int u) {
            int x = min(a.n, (u + 1) * b) - 1;
            while (a.val[x] > v)
                --x;
            return x;
        };
        if (p > h.h) {
            a.o.emplace_back(left(h.left), right(h.right));
            return;
        }
        if (only) {
            w = -1;
            if (k >= 256)
                a.byblock<false>(a.val, v, k);
            else
                shortscan(a.val, v, k, a.o);
            return;
        }
        int l, r;
        d.idx.loc(j, p, l, r);
        w = r - l;
        int st = left(h.left);
        for (int i = l; i < r; i++) {
            const auto &c = d.idx.rows[i];
            if ((unsigned(j - c.lo) <= unsigned(c.hi - c.lo)) & (c.b - c.a > p)) {
                int x = right(c.a), y = left(c.b);
                if (y - x > k) {
                    a.o.emplace_back(st, x);
                    st = y;
                }
            }
        }
        a.o.emplace_back(st, right(h.right));
    }
};
#include "edges.hpp"
#include "baselines.hpp"
#include "packed.hpp"
#include "fold.hpp"
#include "tier.hpp"
#include "anchor.hpp"
#include "fast.hpp"
#include "patch.hpp"
#ifdef ANCHOR_RUNS
#include "runs.hpp"
#endif
struct Engine {
#ifdef ANCHOR_RUNS
    unique_ptr<ThresholdRuns> rl;
#endif
#ifdef REFERENCE_BUILDER
    unique_ptr<Anchor> aa;
#else
    unique_ptr<Fast> aa;
    bool patched = false;
#endif
    unique_ptr<Tier> tt;
    int mode = 0;
    unique_ptr<Fold> fold;
    int fw = 0;
    bool fallback = false;
    unique_ptr<joined::Both> combo;
    bool same = false;
    packed::Packed pa;
    int ptype = 0;
    Cert cert;
    bool proof = false;
    RawList ray;
    HeadIndex hd;
    int rawlist = 0;
    bool headmode = false;
    Small sm;
    int prior = -1, shortmode = 0;
    bool transient = false, side = false, cap = false, openTree = false;
    LL probes = 0;
    string tag;

    Method a;
    MinTree b;
    string name;
    int c;
    bool tree, gate, dir, coarse;
    Engine(string s) : tag(s) {
#ifdef REFERENCE_BUILDER
        if (s == "Anchor") {
            aa = make_unique<Anchor>();
            s = "P";
        }
#else
        if (s == "Fast" || s == "Patch") {
            patched = (s == "Patch");
            aa = make_unique<Fast>();
            s = "P";
        }
#endif
        if (s == "Ray" || s == "Ray256") {
            rawlist = s == "Ray" ? 1 : 256;
            s = "BV";
        }
        if (s == "Packed" || s == "Lite") {
            ptype = s == "Packed" ? 1 : 2;
            s = "BV";
        }
        if (s == "Joint" || s == "Local") {
            combo = make_unique<joined::Both>();
            same = s == "Local";
            s = "BV";
        }
        if (s == "Tier" || s == "Flat" || s == "ScanS") {
            mode = s == "Flat" ? 1 : s == "ScanS" ? 2 : 0;
            tt = make_unique<Tier>();
            s = "P";
        }
        if (s == "OFold") {
            fw = 1024;
            fold = make_unique<Fold>();
            s = "P";
        }
        if (s.rfind("Fold", 0) == 0) {
            fw = stoi(s.substr(4));
            fold = make_unique<Fold>();
            s = "BV";
        }
        if (s == "Head") {
            headmode = true;
            s = "BV";
        }
        if (s == "Cert") {
            proof = true;
            s = "BV";
        }
        if (s == "Cap") {
            cap = true;
            s = "BV";
        }
        if (s == "TV" || s == "BTV" || s == "OT") {
            shortmode = 1;
            openTree = s == "OT";
            s = s == "TV" ? "T" : "BT64";
        }
        if (s == "Full")
            prior = FULL;
        if (s == "Raw")
            prior = RAW;
        if (s == "RankBlock")
            prior = BLOCK;
        if (s == "RankTree")
            prior = TREE;
        if (s == "RankGate")
            prior = GATE;
        if (prior >= 0) {
            name = s;
            return;
        }
        if (s == "V" || s == "DV" || s == "BV") {
            shortmode = 1;
            s = s == "V" ? "P" : s == "DV" ? "D256" : "B64";
        }
        if (s == "DS" || s == "BS") {
            side = true;
            shortmode = 2;
            s = s == "DS" ? "D256" : "B64";
        }
        if (s == "O8" || s == "OG8" || s == "O64" || s == "OG64") {
            transient = true;
            shortmode = 2;
            s = "P";
        }
        name = s;
        coarse = (s == "BT64" || s == "B64");
        c = (s == "D256" || s == "G256") ? 256 : 32;
        tree = (s == "T" || s == "GT" || s == "BT64");
        dir = (s == "B64" || s == "D32" || s == "D256");
        gate = coarse || dir || s == "GT" || s == "G32" || s == "G256";
        assert(gate || tree || s == "P");
    }
    void build() {
        if (rawlist) {
            ray.buildRaw(a.val, rawlist);
            return;
        }
        if (fold) {
            if (fold->make(a.val, fw))
                return;
            fallback = true;
            fold.reset();
            combo = make_unique<joined::Both>();
            same = true;
        }
        if (combo) {
            combo->initialize(a.val, same);
            return;
        }
        if (ptype) {
            pa.construct(a.val);
            return;
        }
        if (headmode) {
            hd.buildHead(a.val);
            return;
        }
        if (proof) {
            cert.build(a.val);
            return;
        }
        if (prior >= 0) {
            vd dict = a.val;
            sort(dict.begin(), dict.end());
            dict.erase(unique(dict.begin(), dict.end()), dict.end());
            vi r;
            r.reserve(a.val.size());
            for (double v : a.val)
                r.push_back(lower_bound(dict.begin(), dict.end(), v) - dict.begin());
            a.build(prior, r, dict, a.val);
            return;
        }
        if (tree)
            b.make(a.val);
        if (coarse) {
            vd m;
            m.reserve((a.val.size() + 63) / 64);
            for (size_t l = 0; l < a.val.size(); l += 64)
                m.push_back(
                    *min_element(a.val.begin() + l, a.val.begin() + min(l + 64, a.val.size())));
            a.direct(m, !dir, 3, cap ? &a.val : nullptr);
        } else if (gate)
            a.direct(a.val, !dir, c);
    }
    void transfer(string file, bool wr) {
        IO f(file, wr);
        if (rawlist) {
            ray.wire(f);
            f.close();
            return;
        }
        if (fw) {
            f.scalar(fallback);
            if (!fallback) {
                fold->wire(f);
                f.close();
                return;
            }
            if (!wr) {
                fold.reset();
                combo = make_unique<joined::Both>();
                same = true;
            }
        }
        if (combo) {
            combo->wireall(f);
            f.close();
            return;
        }
        if (ptype) {
            pa.wire(f, ptype == 2);
            f.close();
            return;
        }
        if (headmode) {
            hd.wire(f);
            f.close();
            return;
        }
        if (proof) {
            cert.io(f);
            f.close();
            return;
        }
        if (prior >= 0) {
            a.m = prior;
            f.scalar(a.n);
            f.vec(a.dict);
            f.vec(a.x);
            f.vec(a.tree.a);
            a.tree.init(a.n);
            auto &i = a.idx;
            f.scalar(i.base);
            f.vec(i.shortcut);
            f.vec(i.rows);
            size_t n = i.levels.size();
            f.scalar(n);
            if (!wr)
                i.levels.resize(n);
            for (auto &h : i.levels) {
                f.scalar(h.p);
                f.scalar(h.start);
                f.vec(h.slices);
            }
            f.close();
            return;
        }
        int key = cap ? 6401 : c;
        int v = key;
        f.scalar(v);
        assert(v == key);
        if (tree) {
            f.scalar(b.B);
            f.vec(b.t);
        }
        if (gate) {
            auto &i = a.idx;
            i.base = coarse ? 3 : v;
            f.vec(a.dict);
            f.vec(i.shortcut);
            if (dir) {
                f.vec(i.rows);
                size_t n = i.levels.size();
                f.scalar(n);
                if (!wr)
                    i.levels.resize(n);
                for (auto &h : i.levels) {
                    f.scalar(h.p);
                    f.scalar(h.start);
                    f.vec(h.slices);
                }
            }
        }
        f.close();
    }
    void load(string raw, string file) {
        if (rawlist == 1) {
            transfer(file, false);
            a.n = ray.n;
            return;
        }
        if (prior >= 0) {
            transfer(file, false);
            return;
        }
        source(raw, a.val, false);
        a.n = a.val.size();
        b.raw = a.val.data();
        if (transient || side)
            sm.build(a.val, (tag == "O64" || tag == "OG64") ? 64 : 8,
                     tag == "OG8" || tag == "OG64");
        if (aa) {
#ifdef REFERENCE_BUILDER
            aa->build(a.val);
#else
            aa->optimized(a.val);
#endif
            return;
        }
        if (tt) {
            tt->build(a.val);
            return;
        }
        if (tag == "OFold") {
            build();
            return;
        }
        if (openTree)
            build();
        else if (name != "P")
            transfer(file, false);
    }
    LL w;
    void query(double v, int k) {
        a.o.clear();
        w = -1;
        probes = 0;

#ifdef ANCHOR_RUNS
        if (rl) {
            rl->query(v, k, a.o);
            return;
        }
#endif
        if (aa) {
#if !defined(REFERENCE_BUILDER) && !defined(FAST_ONLY)
            if (k < 127 && patched) {
                PatchEval eval{*aa, v, k};
                eval.run(a.o);
                w = eval.dense ? -eval.reviews - 1 : eval.reviews;
                probes = eval.reads;
            } else
#endif
            {
                Anchor::Eval eval{*aa, v, k};
                eval.run(a.o);
                w = eval.reviews;
                probes = eval.reads;
            }
            return;
        }
        if (tt) {
            tt->ask(v, k, a.o, mode);
            w = tt->check;
            probes = tt->probes;
            return;
        }
        if (fold) {
            fold->ask(a.val, v, k, a.o);
            w = fold->work;
            probes = fold->probes;
            return;
        }
        if (combo) {
            auto &x = *combo;
            x.raw = &a.val;
            if (k <= 64) {
                if (same)
                    x.localAsk(v, k, a.o);
                else
                    x.small(v, k, a.o);
                w = x.good;
                probes = x.probecap;
            } else {
                x.query(a.val, v, k, a.o);
                w = x.argCalls;
                probes = x.probes;
            }
            return;
        }
        if (rawlist && k >= rawlist) {
            ray.solveRaw(v, k, a.o);
            w = ray.visits;
            return;
        }
        if (prior >= 0) {
            a.query(v, k);
            return;
        }
        if (k < 256 || transient) {
            if (shortmode == 1) {
                shortscan(a.val, v, k, a.o);
                return;
            }
            if (shortmode == 2) {
                sm.solve(a, v, k, w);
                return;
            }
        }
        if (ptype) {
            pa.query(a.val, v, k, a.o);
            w = pa.argCalls;
            probes = pa.probes;
            return;
        }
        if (headmode) {
            hd.solveHead(a.val, v, k, a.o);
            w = hd.visits;
            probes = hd.probes;
            return;
        }
        if (proof) {
            cert.solve(a.val, v, k, a.o);
            w = cert.visits;
            probes = cert.probes;
            return;
        }
        if (coarse && k >= 256) {
            int p = (k + 1) / 64 - 1;
            int j = int(upper_bound(a.dict.begin(), a.dict.end(), v) - a.dict.begin()) - 1;
            w = 0;
            if (j < 0)
                return;
            auto &h = a.idx.shortcut[j];
            auto left = [&](int block) {
                int x = block * 64;
                while (a.val[x] > v)
                    ++x;
                return x;
            };
            auto right = [&](int block) {
                int x = min(a.n, (block + 1) * 64) - 1;
                while (a.val[x] > v)
                    --x;
                return x;
            };
            if (cap ? k >= h.h : p > h.h) {
                a.o.emplace_back(left(h.left), right(h.right));
                return;
            }
            if (dir) {
                int l, r;
                a.idx.loc(j, p, l, r);
                w = r - l;
                int start = left(h.left);
                for (int u = l; u < r; u++) {
                    const auto &d = a.idx.rows[u];
                    if ((unsigned(j - d.lo) <= unsigned(d.hi - d.lo)) &
                        (d.b - d.a > (cap ? k : p))) {
                        int y, x;
                        if (!cap) {
                            ++probes;
                            y = right(d.a);
                            x = left(d.b);
                        } else if (v == a.dict[d.lo]) {
                            y = d.a;
                            x = d.b;
                        } else {
                            ++probes;
                            y = right(d.a / 64);
                            x = left(d.b / 64);
                        }

                        if (x - y > k) {
                            a.o.emplace_back(start, y);
                            start = x;
                        }
                    }
                }
                a.o.emplace_back(start, right(h.right));
                return;
            }
            w = -1;
        }
        if (!coarse && gate && k >= c) {
            w = 0;
            int j = int(upper_bound(a.dict.begin(), a.dict.end(), v) - a.dict.begin()) - 1;
            if (j < 0)
                return;
            auto &h = a.idx.shortcut[j];
            if (k > h.h) {
                a.o.emplace_back(h.left, h.right);
                return;
            }
            if (dir) {
                int l, r;
                a.idx.loc(j, k, l, r);
                w = r - l;
                int x = h.left;
                for (int p = l; p < r; p++) {
                    auto &e = a.idx.rows[p];
                    if ((unsigned(j - e.lo) <= unsigned(e.hi - e.lo)) & (e.b - e.a > k)) {
                        a.o.emplace_back(x, e.a);
                        x = e.b;
                    }
                }
                a.o.emplace_back(x, h.right);
                return;
            }
            w = -1;
        }
        if (!tree) {
            a.byblock<false>(a.val, v, k);
            return;
        }
        int L = -1, R = -1;
        for (int p = 0; p < a.n; p += k) {
            int q = min(p + k, a.n) - 1;
            int i = b.seek(p, q, v, 0);
            if (i < 0)
                continue;
            int j = b.seek(i, q, v, 1);
            assert(i <= j);
            if (L < 0)
                L = i;
            else if (i - R > k) {
                a.o.emplace_back(L, R);
                L = i;
            }
            R = j;
        }
        if (L >= 0)
            a.o.emplace_back(L, R);
    }
};
struct VT : sqlite3_vtab {
    Engine *e;
};
struct Cur : sqlite3_vtab_cursor {
    int i;
    Out ans;
    double v;
    int k;
};
int connectV(sqlite3 *d, void *param, int, const char *const *, sqlite3_vtab **pp, char **) {
    int r =
        sqlite3_declare_vtab(d, "CREATE TABLE x(l INT,r INT,cut REAL HIDDEN,distance INT HIDDEN)");
    if (r)
        return r;
    auto *q = new VT{};
    q->e = (Engine *)param;
    *pp = q;
    return 0;
}
int bestV(sqlite3_vtab *, sqlite3_index_info *i) {
    int p[2] = {-1, -1};
    for (int j = 0; j < i->nConstraint; j++) {
        auto &v = i->aConstraint[j];
        if (v.usable && v.iColumn >= 2 && v.iColumn <= 3 && v.op == SQLITE_INDEX_CONSTRAINT_EQ)
            p[v.iColumn - 2] = j;
    }
    if (p[0] < 0 || p[1] < 0)
        return SQLITE_CONSTRAINT;
    for (int j = 0; j < 2; j++) {
        auto &a = i->aConstraintUsage[p[j]];
        a.argvIndex = j + 1;
        a.omit = 1;
    }
    i->idxNum = 1;
    i->estimatedCost = 1000;
    if (i->nOrderBy == 1 && i->aOrderBy[0].iColumn == 0 && !i->aOrderBy[0].desc)
        i->orderByConsumed = 1;
    return 0;
}
sqlite3_module vmod = []() {
    sqlite3_module m{};
    m.iVersion = 1;
    m.xConnect = connectV;
    m.xBestIndex = bestV;
    m.xDisconnect = [](sqlite3_vtab *v) {
        delete static_cast<VT *>(v);
        return 0;
    };
    m.xOpen = [](sqlite3_vtab *v, sqlite3_vtab_cursor **c) {
        auto *x = new Cur{};
        x->pVtab = v;
        *c = x;
        return 0;
    };
    m.xClose = [](sqlite3_vtab_cursor *c) {
        delete static_cast<Cur *>(c);
        return 0;
    };
    m.xFilter = [](sqlite3_vtab_cursor *c, int, const char *, int n, sqlite3_value **a) {
        auto *p = static_cast<Cur *>(c);
        auto *e = static_cast<VT *>(c->pVtab)->e;
        p->i = 0;
        p->v = sqlite3_value_double(a[0]);
        auto k = sqlite3_value_int64(a[1]);
        if (n != 2 || !isfinite(p->v) || k < 1 || k > e->a.n ||
            sqlite3_value_type(a[0]) == SQLITE_NULL || sqlite3_value_type(a[1]) != SQLITE_INTEGER)
            return SQLITE_CONSTRAINT;
        p->k = k;
        p->ans.swap(e->a.o);
        e->query(p->v, k);
        p->ans.swap(e->a.o);
        return 0;
    };
    m.xNext = [](sqlite3_vtab_cursor *c) {
        static_cast<Cur *>(c)->i++;
        return 0;
    };
    m.xEof = [](sqlite3_vtab_cursor *c) {
        auto *p = static_cast<Cur *>(c);
        return int(p->i >= int(p->ans.size()));
    };
    m.xColumn = [](sqlite3_vtab_cursor *c, sqlite3_context *x, int j) {
        auto *p = static_cast<Cur *>(c);
        auto t = p->ans[p->i];
        if (j == 2)
            sqlite3_result_double(x, p->v);
        else
            sqlite3_result_int(x, j == 3 ? p->k : j == 0 ? t.first : t.second);
        return 0;
    };
    m.xRowid = [](sqlite3_vtab_cursor *c, sqlite3_int64 *z) {
        *z = static_cast<Cur *>(c)->i + 1;
        return 0;
    };
    return m;
}();
string stmt = "SELECT l,r FROM sessions(?1,?2) ORDER BY l";
struct Run {
    DB db;
    St s;
    Out out;
    void start(string path, Engine &e) {
        db.open(path, false);
        db.ok(sqlite3_create_module_v2(db.db, "sessions", &vmod, &e, nullptr));
        s = db.prep(stmt);
    }
    void ask(double v, int k) {
        out.clear();
        db.ok(sqlite3_bind_double(s, 1, v));
        db.ok(sqlite3_bind_int(s, 2, k));
        int rc;
        while ((rc = sqlite3_step(s)) == SQLITE_ROW)
            out.emplace_back(sqlite3_column_int(s, 0), sqlite3_column_int(s, 1));
        if (rc != SQLITE_DONE)
            db.ok(rc);
        db.ok(sqlite3_reset(s));
    }
    void close() {
        db.ok(sqlite3_finalize(s));
        db.close();
    }
};
U hashout(const Out &o) {
    U h = 14695981039346656037ULL;
    for (auto &x : o)
        for (int z : {x.first, x.second})
            for (int i = 0; i < 4; i++)
                h = (h ^ ((z >> (8 * i)) & 255)) * 1099511628211ULL;
    return h;
}
struct Q {
    string g;
    int id, q, k;
    double v;
};
