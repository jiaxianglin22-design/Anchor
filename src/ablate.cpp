#include "engine.hpp"
struct Test {
    Q x;
    U digest;
    int z;
};
template <int Kind> __attribute__((noinline)) pair<LL, bool> ev(const Fast &a, const Q &q, Out &o) {
    o.clear();
    if constexpr (Kind == 0) {
        Anchor::Eval e{a, q.v, q.k};
        e.run(o);
        return {e.reads, false};
    } else {
        ShortPath<Kind> e{a, q.v, q.k};
        e.run(o);
        return {e.reads, e.dense};
    }
}
using Fun = pair<LL, bool> (*)(const Fast &, const Q &, Out &);
Fun variants[] = {ev<0>, ev<1>, ev<2>, ev<3>};
int main(int argc, char **argv) {
    cout << "key,band,run,pos,mode,cpu,wall,z,probes,dense,token\n";
    for (int arg = 1; arg < argc; arg++) {
        string k = argv[arg], p = "tapes/" + k, f = "columns/" + k + ".f8";
        vd v(filesystem::file_size(f) / 8);
        assert(ifstream(f, ios::binary).read((char *)v.data(), v.size() * 8));
        ifstream a(p + ".mix"), b(p + ".truth");
        string line;
        getline(b, line);
        Test t;
        vector<Test> query[2];
        while (a >> t.x.g >> t.x.id >> t.x.q >> t.x.k >> t.x.v) {
            assert(getline(b, line));
            for (char &c : line)
                if (c == ',')
                    c = ' ';
            string g;
            int i, q, h;
            assert(istringstream(line) >> g >> i >> q >> h >> t.z >> t.digest);
            assert(g == t.x.g && i == t.x.id && q == t.x.q && h == t.x.k);
            query[t.x.k >= 127].push_back(t);
        }
        Fast A;
        A.optimized(v);
        for (int band = 0; band < 2; band++) {
            Out o;
            auto &work = query[band];
            int order[] = {0, 1, 3, 2};
            for (auto &q : work) {
                for (auto f : variants) {
                    auto [r, d] = f(A, q.x, o);
                    assert(int(o.size()) == q.z && hashout(o) == q.digest && r <= 4LL * q.z);
                }
            }
            for (int run = 0; run < 8; run++)
                for (int i = 0; i < 4; i++) {
                    int mode = (order[i] + run + arg) % 4;
                    auto apply = variants[mode];
                    LL reads = 0, dense = 0, z = 0;
                    U val = 0;
                    auto t0 = nowt();
                    for (auto &q : work) {
                        auto [r, d] = apply(A, q.x, o);
                        reads += r;
                        dense += d;
                        z += o.size();
                        if (o.size())
                            val = (val * 65537 + o.front().first) * 65537 + o.back().second;
                    }
                    auto elapsed = nowt() - t0;
                    cout << k << "," << band << "," << run << "," << i << "," << mode << ","
                         << elapsed << "," << z << "," << reads << "," << dense << "," << val
                         << "\n";
                }
        }
        cout.flush();
    }
}
