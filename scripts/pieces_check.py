"""Count queries with multiple cuts in one middle piece. Independent of the key search."""

from bisect import bisect_right
from collections import Counter
from itertools import product
from math import inf

if not __debug__:
    raise RuntimeError("Run with assertions enabled.")
stats = Counter()
for n in range(1, 9):
    for X in product((0, 1, inf), repeat=n):
        for b in range(2, 6):
            for t in (-1, 0, 1):
                anchors = []
                for l in range(0, n, b):
                    u = min(range(l, min(n, l + b)), key=X.__getitem__)
                    if X[u] <= t:
                        anchors.append(u)
                hits = [i for i, v in enumerate(X) if v <= t]
                for k in range(1, n + 1):
                    stats["queries"] += 1
                    d = Counter()
                    for l, r in zip(hits, hits[1:]):
                        if r - l <= k:
                            continue
                        i = bisect_right(anchors, l) - 1
                        if 0 <= i < len(anchors) - 1:
                            assert r <= anchors[i + 1]
                            d[i] += 1
                    multi = {anchors[i + 1] // b - anchors[i] // b for i, c in d.items() if c > 1}
                    certain = any(v >= k // b + 2 for v in multi)
                    uncertain = any(v in (k // b, k // b + 1) for v in multi)
                    stats["any_middle"] += bool(multi)
                    stats["uncertain"] += uncertain
                    stats["certain"] += certain
                    stats["certain_only"] += certain and not uncertain
                    stats["both"] += certain and uncertain
print("metric,count")
for k, v in sorted(stats.items()):
    print(k, v, sep=",")
assert stats["queries"] == 885744 and stats["uncertain"] == 6931
