// Standalone example. The index borrows its column and returns inclusive intervals.
#include "engine.hpp"

static Out report(const Fast &index, double t, int k, bool patch, LL &probes) {
    Out result;
    if (patch && k < 127) {
        PatchEval q{index, t, k};
        q.run(result);
        probes = q.reads;
    } else {
        Anchor::Eval q{index, t, k};
        q.run(result);
        probes = q.reads;
    }
    assert(probes <= 4LL * static_cast<LL>(result.size()));
    return result;
}

static Out scan_column(const vd &values, double t, int k) {
    Out spans;
    for (int i = 0; i < static_cast<int>(values.size()); ++i) {
        if (values[i] > t) continue;
        if (spans.empty() || i - spans.back().second > k)
            spans.emplace_back(i, i);
        else
            spans.back().second = i;
    }
    return spans;
}

static void self_test() {
    mt19937 gen(19027);
    int tests = 0;
    for (int n : {1, 2, 3, 16, 63, 64, 65, 127, 128, 129, 203, 512, 1025, 8195}) {
        for (int sample = 0; sample < 12; ++sample) {
            vd x(n);
            for (auto &v : x) {
                auto label = gen() % 10;
                v = (label == 0 || sample == 0) ? INFINITY : sample == 1 ? 0 : label - 1;
            }
            Anchor reference;
            reference.build(x);
            Fast index;
            index.optimized(x);
            for (double t : {-1., 0., 1., 3., 8.}) {
                set<int> gaps{1, 2, 3, 31, 63, 64, 65, 126, 127, 128, 129, 251, 512, n};
                for (int k : gaps) {
                    if (k > n) continue;
                    const Out expected = scan_column(x, t, k);
                    Out answer;
                    Anchor::Eval q{reference, t, k};
                    q.run(answer);
                    assert(expected == answer);
                    LL probes = 0;
                    assert(report(index, t, k, false, probes) == expected);
                    assert(probes == q.reads);
                    assert(report(index, t, k, true, probes) == expected);
                    ++tests;
                }
            }
        }
    }
    cout << "PASS: " << tests << " requests, three indexed paths and a scan\n";
}

int main(int argc, char **argv) try {
    if (argc == 2 && string(argv[1]) == "--test") {
        self_test();
        return 0;
    }
    vd values{0, 3, 3, 1, 1, 3, 3, 0, 4, 3, 3, 3, 1, 1, 0, 3};
    double threshold = 1;
    int gap = 2;
    bool patch = false;
    if (argc != 1) {
        if (argc != 4 && argc != 5) {
            cerr << "Usage: query [COLUMN.f8 THRESHOLD GAP [Fast|Patch]] or query --test\n";
            return 2;
        }
        auto bytes = filesystem::file_size(argv[1]);
        if (!bytes || bytes % 8 || bytes / 8 > 100000000)
            throw invalid_argument("Expected 1 to 100 million little-endian doubles");
        values.resize(bytes / 8);
        ifstream input(argv[1], ios::binary);
        if (!input.read(reinterpret_cast<char *>(values.data()), bytes))
            throw runtime_error("Short read");
        for (double x : values)
            if (isnan(x) || x == -INFINITY) throw invalid_argument("Use +inf for missing entries");
        size_t a = 0, b = 0;
        threshold = stod(argv[2], &a);
        gap = stoi(argv[3], &b);
        if (a != strlen(argv[2]) || b != strlen(argv[3]) || !isfinite(threshold) ||
            gap < 1 || static_cast<size_t>(gap) > values.size())
            throw invalid_argument("Expected a finite threshold and an integer gap in [1,n]");
        if (argc == 5) {
            patch = string(argv[4]) == "Patch";
            if (!patch && string(argv[4]) != "Fast") throw invalid_argument("Unknown traversal");
        }
    }
    Fast index;
    index.optimized(values);
    LL probes = 0;
    auto result = report(index, threshold, gap, patch, probes);
    cout << "left,right\n";
    for (const auto &[l, r] : result) cout << l << ',' << r << '\n';
    cerr << "sessions=" << result.size() << " probes=" << probes << " block_size=64\n";
    return 0;
} catch (const exception &e) {
    cerr << "query: " << e.what() << '\n';
    return 2;
}
