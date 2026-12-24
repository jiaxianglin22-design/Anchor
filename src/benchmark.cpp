// Single-process SQLite driver. The orchestrator starts one process per pass.
#include "engine.hpp"
#ifdef _WIN32
// Peak RSS is collected only in the Linux campaign.
LL peak() {
    return -1;
}
#else
LL peak() {
    ifstream f("/proc/self/status");
    string a;
    LL b;
    while (f >> a) {
        if (a == "VmHWM:" && f >> b)
            return b;
        getline(f, a);
    }
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return u.ru_maxrss;
}
#endif
int main(int ac, char **av) {
    // Some SQLite builds disable implicit initialization.
    if (sqlite3_initialize() != SQLITE_OK)
        return 1;
    assert(ac == 8);
#ifndef _WIN32
    rlimit lim{4ULL << 30, 4ULL << 30};
    assert(!setrlimit(RLIMIT_AS, &lim));
#endif
    string f = av[1], key = av[2], m = av[3], scratch = av[4], log = av[5];
    int n = stoi(av[6]), num = stoi(av[7]);
    string raw = scratch + ".db", aux = scratch + "." + m + ".db";
    if (m == "INIT") {
        filesystem::remove(raw);
        auto t = nowt();
        vd a(n);
        {
            ifstream r(f, ios::binary);
            assert(r.read((char *)a.data(), 8LL * n));
        }
        source(raw, a, true);
        auto elapsed = nowt() - t;
        cout << key << "," << n << "," << elapsed << "," << filesystem::file_size(raw) << ","
             << peak() << "," << sqlite3_libversion() << "\n";
        assert(num == 0);
        return 0;
    }
    vector<Q> tape;
    Q z;
    ifstream in(scratch + ".q");
    while (in >> z.g >> z.id >> z.q >> z.k >> z.v)
        tape.push_back(z);
    assert((int)tape.size() == num);
    auto beg = nowt();
    LL bytes = 0;
    if (m != "OT" && Engine(m).name != "P") {
        filesystem::remove(aux);
        Engine e(m);
        source(raw, e.a.val, false);
        e.build();
        e.transfer(aux, true);
        bytes = filesystem::file_size(aux);
    }
    auto built = nowt();
    Engine e(m);
    e.load(raw, aux);
    Run run;
    run.start(raw, e);
    auto opened = nowt();
    ofstream a(log);
    a << "group,id,q,k,z,hash,w,cpu,wall,probes\n";
    int single = 0;
    ofstream endpoints;
    auto path = getenv("ANCHOR_ENDPOINTS");
    if (path)
        endpoints.open(path);
    int cursor = 0;
    for (auto &z : tape) {
        auto t = nowt();
        run.ask(z.v, z.k);
        auto dt = nowt() - t;
        auto &o = run.out;
        if (path) {
            for (auto [l, r] : o)
                endpoints << cursor << ',' << l << ',' << r << '\n';
            ++cursor;
            assert(endpoints);
        }
        if (z.g == "C" && o.size() == 1)
            single++;
        a << z.g << ',' << z.id << ',' << z.q << ',' << z.k << ',' << o.size() << ',' << hashout(o)
          << ',' << e.w << ',' << dt << ',' << e.probes << '\n';
    }
    assert(sqlite3_stmt_status(run.s, SQLITE_STMTSTATUS_SORT, 0) == 0);
    run.close();
    cout << key << "," << m << "," << n << "," << built - beg << "," << opened - built << ","
         << bytes << "," << peak() << ","
         << (e.fold ? e.fold->vers.size() : (e.proof ? e.cert.versions.size() : e.a.dict.size()))
         << ","
         << (e.fold ? e.fold->nodes.size() : (e.proof ? e.cert.ev.size() : e.a.idx.rows.size()))
         << "," << single << ","
#ifndef REFERENCE_BUILDER
         << (e.aa ? e.aa->row_replays :
#else
         << (
#endif
             e.tt ? e.tt->bytes
                  : (e.fw ? e.fallback : e.sm.bytes()))
         << "\n";
    if (m != "OT" && e.name != "P")
        filesystem::remove(aux);
    return 0;
}
