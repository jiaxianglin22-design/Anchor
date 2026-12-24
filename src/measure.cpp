#include "statements.hpp"
void measure(const string &scenario, const string &key, int size, vd &x, const vector<Query> &qs,
             ostream &log) {
    bool small = scenario == "space" || scenario == "sql";
    const vector<string> names = small
                                     ? vector<string>{"Fast", "Window", "Ray", "V"}
                                     : vector<string>{"Fast", "Patch", "Tier", "OFold", "V", "OT"};
    const vi order = small ? vi{0, 1, 3, 2} : vi{0, 1, 5, 2, 4, 3};
    vector<unique_ptr<Statement>> methods;
    for (auto &name : names) {
        if (scenario == "space" && name != "Fast" && name != "Ray")
            continue;
        auto p = make_unique<Statement>(name);
        p->prepare(x);
        methods.push_back(move(p));
    }
    const int A = int(methods.size());
    for (int r = -1; r < (scenario == "space" ? 1 : A); ++r) {
        for (int i = 0; i < A; i++) {
            int h = (r < 0 ? i : (order[i] + r) % A);
            auto &m = *methods[h];
            assert(m.e.a.val.empty());
            m.e.a.val.swap(x);
            for (auto &q : qs) {
                auto start = Clock::now();
                m.run.ask(q.threshold, q.gap);
                auto dt = chrono::duration_cast<chrono::nanoseconds>(Clock::now() - start).count();
                const auto &ans = m.run.out;
                if (ans != q.ref) {
                    cerr << "Mismatch " << scenario << " " << key << " size " << size << " "
                         << m.tag << " " << q.id << " " << ans.size() << " " << q.ref.size()
                         << endl;
                    abort();
                }
                if (m.tag != "Window")
                    assert(sqlite3_stmt_status(m.run.s, SQLITE_STMTSTATUS_SORT, 0) == 0);
                LL visits = (m.e.aa || m.e.tt || m.e.fold) ? m.e.probes : (m.tag == "Ray" ? 0 : -1);
                if (m.e.fallback) {
                    // For k>64 the backup counts successful accesses to live block PAIRS
                    // and excludes the two outside reads. Restore units of 64-value visits.
                    assert(m.e.combo && q.gap > 64);
                    visits = 2 * m.e.probes + (ans.empty() ? 0 : 2);
                }
                if (m.e.aa)
                    assert(visits <= 4LL * LL(ans.size()));
                if (r < 0)
                    continue;
                log << scenario << ',' << key << ',' << size << ',' << m.e.a.val.size() << ',' << r
                    << ',' << i << ',' << m.tag << ',' << q.id << ',' << q.rank << ','
                    << q.threshold << ',' << q.gap << ',' << q.hits << ',' << ans.size() << ','
                    << visits << ',' << dt << ',' << m.payload << ',' << m.entries << ','
                    << hashout(ans) << ',' << m.e.fallback << '\n';
            }
            m.e.a.val.swap(x);
        }
        log.flush();
        assert(log);
    }
    cerr << scenario << ' ' << key << ' ' << x.size() << " records, " << qs.size()
         << " requests verified per method." << endl;
}

int main(int argc, char **argv) {
    assert(sqlite3_initialize() == SQLITE_OK);
    assert(argc == 4);
    string cols = argv[1];
    string mode = argv[2];
    cerr << __VERSION__ << " SQLite " << sqlite3_libversion() << endl;
    ofstream output(argv[3]);
    assert(output);
    output << setprecision(17)
           << "scenario,key,scale,n,round,order,method,id,q,threshold,k,f,z,probes,ns,vector_bytes,"
              "events,hash,fallback\n";
    if (mode == "proof" || mode == "test") {
        for (int g : {1, 4, 16, 64, 256}) {
            vd x;
            vector<Query> qs;
            proof_data(g, x, qs);
            measure("proof", "two", g, x, qs, output);
            if (mode == "test")
                break;
        }
    }
    if (mode == "space" || mode == "sql" || mode == "real" || mode == "test") {
        for (string key : {"grid10", "wave10", "market10"}) {
            for (int n : {1 << 16, 1 << 18, 1 << 20, 10000000}) {
                if (mode == "test" && n != (1 << 16))
                    continue;
                if (mode == "space" && n >= (1 << 20))
                    continue;
                if (mode == "sql" && n != (1 << 20))
                    continue;
                if (mode == "real" && n != 10000000)
                    continue;
                vd x;
                vector<Query> qs;
                real_data(cols + "/" + key + ".f8", n, x, qs, mode != "real");
                measure(mode == "test" ? "sql" : mode, key, n, x, qs, output);
            }
        }
    }
}
