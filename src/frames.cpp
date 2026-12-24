// Include the unchanged SQL statement wrapper and independent exact reference.
#define ANCHOR_FRAMES
#include "statements.hpp"

void measure_frames(const string &key, int frame, vd &x, const vector<Query> &qs, ostream &out,
                    int passes) {
    const int n = int(x.size());
    vector<unique_ptr<Statement>> methods;
    const vi order{0, 1, 3, 2};
    for (string m : {"Fast", "Patch", "Tier", "OFold"}) {
        auto st = make_unique<Statement>(m);
        st->prepare(x);
        assert(!st->e.fallback && st->e.a.val.empty());
        methods.push_back(move(st));
    }
    blocks.prepare(x, frame);
    if (frame)
        vd().swap(x);
    assert(!frame || !blocks.raw);
    for (int r = -1; r < passes; r++) {
        for (int i = 0; i < 4; i++) {
            const int h = (r < 0 ? i : (order[i] + r) % 4);
            auto &st = *methods[h];
            for (const auto &q : qs) {
                blocks.reset();
                auto begin = Clock::now();
                st.run.ask(q.threshold, q.gap);
                const auto dt =
                    chrono::duration_cast<chrono::nanoseconds>(Clock::now() - begin).count();
                const auto &result = st.run.out;
                if (result != q.ref) {
                    cerr << "Endpoint mismatch, " << key << ", " << st.tag << ", " << q.id << endl;
                    abort();
                }
                assert(sqlite3_stmt_status(st.run.s, SQLITE_STMTSTATUS_SORT, 0) == 0);
                assert(blocks.probes == st.e.probes && blocks.decodes <= blocks.probes);
                assert(!st.e.aa || blocks.probes <= 4LL * LL(result.size()));
                assert((frame == 0 && blocks.decodes == 0) || frame != 0);
                if (r < 0)
                    continue;
                out << key << ',' << n << ',' << frame << ',' << r << ',' << i << ',' << st.tag
                    << ',' << q.id << ',' << q.rank << ',' << q.threshold << ',' << q.gap << ','
                    << q.hits << ',' << result.size() << ',' << blocks.probes << ','
                    << blocks.decodes << ',' << blocks.zbytes << ',' << blocks.bytes() << ',' << dt
                    << ',' << hashout(result) << '\n';
            }
        }
        out.flush();
        assert(out);
    }
    cerr << key << ' ' << frame << " source width, " << blocks.bytes() << " bytes, " << qs.size()
         << " queries checked per pass per method." << endl;
}

int main(int argc, char **argv) {
    assert(argc == 4 && sqlite3_initialize() == SQLITE_OK);
    const string cols = argv[1], mode = argv[2];
    bool smoke = mode == "test";
    assert(smoke || mode == "frames");
    cerr << "GCC " << __VERSION__ << ", SQLite " << sqlite3_libversion() << ", Zstandard "
         << ZSTD_versionString() << endl;
    ofstream output(argv[3]);
    assert(output);
    output << setprecision(17)
           << "key,n,frame,round,order,method,id,q,threshold,k,f,z,probes,decodes,zbytes,stored_"
              "bytes,ns,hash\n";
    for (string key : {"grid10", "wave10", "market10"}) {
        for (int frame : {0, 64, 512}) {
            vd x;
            vector<Query> qs;
            real_data(cols + "/" + key + ".f8", smoke ? 65539 : 10000000, x, qs, false);
            measure_frames(key, frame, x, qs, output, smoke ? 1 : 8);
        }
    }
}
