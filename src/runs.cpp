// Separate comparison. Reuse the query interface and the independently checked workload.
#define ANCHOR_RUNS
#include "statements.hpp"
static void verify_runs() {
    int cols = 0, tests = 0;
    for (int n = 1, bound = 3; n <= 8; n++, bound *= 3) {
        for (int b = 0; b < bound; ++b) {
            vd x(n);
            int trits = b;
            ++cols;
            for (double &v : x) {
                int h = trits % 3;
                v = h == 2 ? INFINITY : h;
                trits /= 3;
            }
            ThresholdRuns runs;
            runs.build(x);
            for (double t : {-1., 0., 1.})
                for (int k = 1; k <= n; ++k) {
                    Query q{0, 0, k, t, 0, {}};
                    reference(x, q);
                    Out got;
                    runs.query(t, k, got);
                    assert(got == q.ref);
                    if (k == 1)
                        assert(runs.examined == (LL)got.size());
                    ++tests;
                }
        }
    }
    assert(cols == 9840 && tests == 221436);
    cerr << cols << " columns, " << tests << " exhaustive checks of Runs passed.\n";
}
static void run_grid(const string &file, const string &key, int n, ostream &log) {
    vd x;
    vector<Query> qs;
    real_data(file, n, x, qs, false);
    assert(qs.size() == 39);
    vector<unique_ptr<Statement>> a;
    const vector<string> names = {"Fast", "Patch", "Tier", "Runs"};
    for (const auto &tag : names) {
        auto p = make_unique<Statement>(tag == "Runs" ? "V" : tag);
        if (tag == "Runs") {
            p->e.rl = make_unique<ThresholdRuns>();
            auto &r = *p->e.rl;
            r.build(x);
            p->prepare(x);
            p->payload = bytes(r.version) + bytes(r.head) + bytes(r.nodes);
            p->entries = r.nodes.size();
        } else
            p->prepare(x);
        a.push_back(move(p));
    }
    const int order[] = {0, 1, 3, 2};
    for (int round = -1; round < 8; ++round) {
        for (int i = 0; i < 4; ++i) {
            const int slot = round < 0 ? i : (order[i] + round) % 4;
            auto &item = *a[slot];
            item.e.a.val.swap(x);
            LL count = 0;
            for (const Query &q : qs) {
                auto start = Clock::now();
                item.run.ask(q.threshold, q.gap);
                LL ns = chrono::duration_cast<chrono::nanoseconds>(Clock::now() - start).count();
                assert(item.run.out == q.ref);
                assert(sqlite3_stmt_status(item.run.s, SQLITE_STMTSTATUS_SORT, 0) == 0);
                if (item.e.aa)
                    assert(item.e.probes <= 4LL * LL(q.ref.size()));
                if (q.gap == 1)
                    count = q.ref.size();
                if (item.e.rl)
                    assert(item.e.probes == 0 && count == item.e.rl->examined);
                if (round < 0)
                    continue;
                log << "runs," << key << ',' << n << ',' << n << ',' << round << ',' << i << ','
                    << names[slot] << ',' << q.id << ',' << q.rank << ',' << q.threshold << ','
                    << q.gap << ',' << q.hits << ',' << q.ref.size() << ',' << item.e.probes << ','
                    << ns << ',' << item.payload << ',' << item.entries << ','
                    << hashout(item.run.out) << ',' << count << '\n';
            }
            item.e.a.val.swap(x);
        }
        log.flush();
        assert(log);
    }
    cerr << key << ' ' << n << " verified\n";
}
int main(int argc, char **argv) {
    assert(argc == 4 && sqlite3_initialize() == SQLITE_OK);
    verify_runs();
    const string cols = argv[1], mode = argv[2];
    assert(mode == "test" || mode == "runs");
    ofstream log(argv[3]);
    assert(log);
    log << setprecision(17)
        << "scenario,key,scale,n,round,order,method,id,q,threshold,k,f,z,probes,ns,vector_bytes,"
           "events,hash,runs\n";
    for (const string &k : {"grid10", "wave10", "market10"})
        run_grid(cols + "/" + k + ".f8", k, mode == "runs" ? 10000000 : 65536, log);
}
