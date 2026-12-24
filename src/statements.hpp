// Resident SQLite statements and a direct endpoint oracle.
#include "engine.hpp"
using Clock = chrono::steady_clock;
const int width = 64, R = 128, L = 63;
struct Query {
    int id, rank, gap;
    double threshold;
    LL hits;
    Out ref;
};
void reference(const vd &x, Query &q) {
    int first = -1, last = -1;
    for (int i = 0; i < (int)x.size(); i++) {
        if (x[i] > q.threshold)
            continue;
        q.hits++;
        if (first >= 0 && i - last > q.gap) {
            q.ref.emplace_back(first, last);
            first = -1;
        }
        if (first < 0)
            first = i;
        last = i;
    }
    if (first >= 0)
        q.ref.emplace_back(first, last);
}
void proof_data(int G, vd &x, vector<Query> &qs) {
    mt19937 gen(12062026u);
    x.assign(5 * width * (1 + G * R), G * (L + 1) + 2);
    x[width - 1] = 0;
    for (int g = 0; g < G; g++) {
        int off = g * (L + 1);
        for (int j = 0; j < L; j++) {
            int label = gen() % R;
            for (int i = 0; i < R; i++) {
                int a = 5 * width * (1 + g * R + i);
                x[a + L - 1 - j] = off + j + 1 + (i == label);
                x[a + width - 1] = off + 1;
            }
            if (g == G - 1) {
                Query q{j, -1, 4 * width + L - j, double(off + j + 1), 0, {}};
                reference(x, q); // by now all rows with values <= this threshold are filled
                int a = 5 * width * (g * R + label);
                Out expected = {{width - 1, a + width - 1},
                                {a + 5 * width + L - j, 5 * width * G * R + width - 1}};
                assert(q.ref == expected && (q.ref[0].second / width) % 2 == label % 2);
                qs.push_back(move(q));
            }
        }
    }
}
void real_data(const string &path, int n, vd &x, vector<Query> &qs, bool small) {
    x.resize(n);
    ifstream in(path, ios::binary);
    assert(in.read(reinterpret_cast<char *>(x.data()), n * sizeof(double)));
    vd s = x;
    for (int q : {100, 500, 900}) {
        auto it = s.begin() + LL(n - 1) * q / 1000;
        nth_element(s.begin(), it, s.end());
        double t = *it;
        assert(isfinite(t));
        for (int gap = 1; gap <= 4096; gap *= 2) {
            if (small && gap != 1 && gap != 64 && gap != 4096)
                continue;
            Query a{int(qs.size()), q, gap, t, 0, {}};
            reference(x, a);
            qs.push_back(move(a));
        }
    }
}
template <class T> LL bytes(const vector<T> &v) {
    return LL(v.size()) * sizeof(T);
}
LL common(const Cert &a) {
    return bytes(a.first) + bytes(a.last) + bytes(a.versions) + bytes(a.heads) + bytes(a.nodes);
}
LL fastPayload(const Fast &f) {
    LL b = common(f) + bytes(f.ev) + bytes(f.by) + bytes(f.tops) + bytes(f.center) + bytes(f.adj) +
           bytes(f.chain) + bytes(f.offset);
    for (auto &t : f.longrow)
        b += bytes(t.shape) + bytes(t.tree) + bytes(t.before);
    for (auto &t : f.shortrow)
        b += bytes(t.tree) + bytes(t.micro);
    return b;
}
struct Statement {
    Engine e;
    Run run;
    string tag;
    LL payload = -1, entries = -1;
    explicit Statement(const string &t) : e(t == "Window" ? "V" : t), tag(t) {}
    void prepare(vd &x) {
        auto &db = run.db;
        assert(sqlite3_open(":memory:", &db.db) == SQLITE_OK);
        db.sql("PRAGMA temp_store=MEMORY; PRAGMA threads=0;");
        if (tag == "Window") {
            db.sql("CREATE TABLE samples(pos INTEGER PRIMARY KEY, v REAL NOT NULL); BEGIN;");
            auto insert = db.prep("INSERT INTO samples VALUES (?1,?2)");
            for (int j = 0; j < (int)x.size(); j++) {
                db.ok(sqlite3_bind_int(insert, 1, j));
                db.ok(sqlite3_bind_double(insert, 2, x[j]));
                assert(sqlite3_step(insert) == SQLITE_DONE);
                db.ok(sqlite3_reset(insert));
            }
            db.ok(sqlite3_finalize(insert));
            db.sql("COMMIT;");
            run.s = db.prep(R"SQL(WITH hits AS (
    SELECT pos AS l, lag(pos) OVER (ORDER BY pos) AS prev
    FROM samples WHERE v <= ?1
   ), starts AS (
    SELECT l,prev FROM hits WHERE prev IS NULL OR l-prev > ?2
   )
   SELECT l,coalesce(lead(prev) OVER (ORDER BY l),
              (SELECT max(pos) FROM samples WHERE v <= ?1)) AS r
   FROM starts ORDER BY l)SQL");
            return;
        }
        e.a.val.swap(x);
        e.a.n = int(e.a.val.size());
        e.b.raw = e.a.val.data();
        if (e.aa) {
            e.aa->optimized(e.a.val);
            payload = fastPayload(*e.aa);
            entries = e.aa->ev.size();
        } else if (e.tt) {
            e.tt->build(e.a.val);
            payload = e.tt->bytes;
        } else if (tag == "Ray") {
            e.build();
            auto &d = e.ray;
            for (auto &v : d.ev)
                d.ends.emplace_back(v.a, v.b);
            vector<Cert::Event>().swap(d.ev);
            payload = common(d) + bytes(d.ends);
            entries = d.ends.size();
        } else if (tag == "OFold" || tag == "OT") {
            e.build();
            if (tag == "OFold" && !e.fallback) {
                assert(e.fold);
                const auto &d = *e.fold;
                payload = bytes(d.mu) + bytes(d.vers) + bytes(d.heads) + bytes(d.nodes);
            }
        }
        e.a.val.swap(x);
        db.ok(sqlite3_create_module_v2(db.db, "sessions", &vmod, &e, nullptr));
        run.s = db.prep(stmt);
    }
    ~Statement() { run.close(); }
};
