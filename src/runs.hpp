// Persistent run lists for all sublevel sets of one discrete ordered column.
// The run at coordinate u's birth is owned by the rightmost maximum u.
// Per threshold retain a version of the position-ordered run list.
// There is no raw-value probe or intermediate result materialization at query time.
#include <map>
struct ThresholdRuns {
    struct Change {
        double value;
        int left, right;
    };
    struct Node {
        int left, right, next, version, alternative;
    };
    vector<Node> nodes;
    vector<double> version;
    vector<int> head;
    LL examined = 0;
    int make(int l, int r, int next) {
        const int p = int(nodes.size());
        nodes.push_back({l, r, next, -1, -1});
        return p;
    }
    void build(const vd &x) {
        const int n = int(x.size());
        assert(n > 0 && nodes.empty());
        vector<Change> changes;
        // Monotone stack. Pop on equality so the rightmost maximum owns ties.
        vi st;
        for (int i = 0; i <= n; ++i) {
            while (!st.empty() && (i == n || x[st.back()] <= x[i])) {
                const int u = st.back();
                st.pop_back();
                const int l = st.empty() ? 0 : st.back() + 1;
                if (isfinite(x[u]) && (i == n || x[i] > x[u]))
                    changes.push_back({x[u], l, i - 1});
            }
            if (i < n)
                st.push_back(i);
        }
        vi().swap(st);
        sort(changes.begin(), changes.end(), [](const auto &a, const auto &b) {
            return tie(a.value, a.left) < tie(b.value, b.left);
        });
        // Each replacement subsumes all former runs that intersect it.
        // When a predecessor's single slot is full, propagate a copy leftward.
        map<int, int> live;
        for (const auto &e : changes) {
            if (version.empty() || e.value != version.back()) {
                version.push_back(e.value);
                head.push_back(-1);
            }
            int time = int(version.size()) - 1;
            auto it = live.lower_bound(e.left);
            if (it != live.begin())
                assert(nodes[prev(it)->second].right < e.left - 1);
            while (it != live.end() && it->first <= e.right) {
                assert(nodes[it->second].right <= e.right);
                it = live.erase(it);
            }
            if (it != live.end())
                assert(it->first > e.right + 1);
            int id = make(e.left, e.right, it == live.end() ? -1 : it->second);
            it = live.emplace_hint(it, e.left, id);
            while (it != live.begin()) {
                --it;
                const int p = it->second;
                if (nodes[p].version < 0 || nodes[p].version == time) {
                    nodes[p].version = time;
                    nodes[p].alternative = id;
                    break;
                }
                const Node old = nodes[p];
                it->second = id = make(old.left, old.right, id);
            }
            head.back() = live.begin()->second;
        }
        assert(nodes.size() <= 2 * changes.size());
    }
    void query(double t, int k, Out &out) {
        examined = 0;
        int v = int(upper_bound(version.begin(), version.end(), t) - version.begin()) - 1;
        if (v < 0)
            return;
        int start = -1, end = -1;
        for (int p = head[v]; p != -1;) {
            const auto &nd = nodes[p];
            ++examined;
            if (start < 0)
                start = nd.left;
            else if (nd.left - end > k) {
                out.emplace_back(start, end);
                start = nd.left;
            }
            end = nd.right;
            p = (nd.version >= 0 && nd.version <= v) ? nd.alternative : nd.next;
        }
        if (start >= 0)
            out.emplace_back(start, end);
    }
};
