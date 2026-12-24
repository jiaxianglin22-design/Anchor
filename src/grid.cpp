// A deterministic endpoint check on a full year of GB grid frequency.
// Uses the same engine, SQLite adapter and independent scan as the other workloads.
#include "statements.hpp"
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    // Some SQLite builds disable implicit initialization.
    if (sqlite3_initialize() != SQLITE_OK)
        return 1;
    constexpr int n = 366 * 86400;
    vd x(n);
    ifstream in(argv[1], ios::binary);
    assert(in.read(reinterpret_cast<char *>(x.data()), n * sizeof(double)));
    assert(in.peek() == EOF);
    cout << "side,k,method,hits,z,probes,endpoint_digest,span_seconds\n";
    for (int side = 0; side < 2; ++side) {
        if (side)
            for (double &v : x)
                v = -v;
        double threshold = nextafter(side ? -50.2 : 49.8, -INFINITY);
        Statement s("Fast");
        s.prepare(x);
        assert(x.size() == n && s.e.a.val.empty());
        s.e.a.val.swap(x);
        for (int k = 1; k <= 4096; k *= 2) {
            Query q{0, 200, k, threshold, 0, {}};
            reference(s.e.a.val, q);
            for (bool patch : {false, true}) {
                s.e.patched = patch;
                s.run.ask(threshold, k);
                const auto &a = s.run.out;
                assert(a == q.ref && s.e.probes <= 4LL * LL(a.size()));
                LL span = 0;
                for (const auto &lr : a)
                    span += lr.second - lr.first + 1;
                assert(span >= q.hits && (k != 1 || span == q.hits));
                cout << (side ? "high" : "low") << ',' << k << ',' << (patch ? "Patch" : "Fast")
                     << ',' << q.hits << ',' << a.size() << ',' << s.e.probes << ',' << hashout(a)
                     << ',' << span << "\n";
            }
        }
        s.e.a.val.swap(x);
    }
    assert(cout.good());
    return 0;
}
