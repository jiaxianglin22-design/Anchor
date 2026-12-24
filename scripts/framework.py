"""Recompute the four panels of the worked example with four readings per block."""

from itertools import accumulate, combinations, pairwise
from math import inf

X = (0, 3, 3, 1, 1, 3, 3, 0, 4, 3, 3, 3, 1, 1, 0, 3)
b = 4
blocks = [X[i : i + b] for i in range(0, len(X), b)]
mu = list(map(min, blocks))
anchors = [i * b + block.index(mu[i]) for i, block in enumerate(blocks)]
edges = []
for i, j in combinations(range(len(blocks)), 2):
    birth = max(mu[i], mu[j])
    death = min(mu[i + 1 : j], default=inf)
    if birth < death:
        edges.append((birth, j - i, i, j, death))
edges.sort()


def key(e, k):
    _, d, i, j, death = e
    if k < b:
        return max(
            (min(X[h : h + k]) for h in range(anchors[i] + 1, anchors[j] - k + 1)), default=-inf
        )
    s = k - (d - 1) * b - 1
    if s < 0:
        return death
    if s >= 2 * b - 2:
        return -inf
    offsets = [*accumulate(reversed(blocks[i]), min), *accumulate(blocks[j], min)]
    return min(death, sorted(offsets, reverse=True)[s])


def stack_bits(row):
    stack = []
    bits = []
    for v in row:
        while stack and stack[-1] < v:
            stack.pop()
            bits.append("0")
        stack.append(v)
        bits.append("1")
    return "".join(bits) + "0" * len(stack)


def trace(t, k):
    g = k // b
    hits = [p for p, v in enumerate(X) if v <= t]
    active = [a for a in anchors if a in hits]

    def cuts(lo, hi):
        return [(u, v) for u, v in pairwise(hits) if lo <= u and v <= hi and v - u > k]

    out = cuts(0, active[0]) + cuts(active[-1], len(X) - 1)
    tested = []

    def visit(e):
        _, _, i, j, death = e
        if death <= t:
            return []
        found = cuts(anchors[i], anchors[j])
        tested.append((edges.index(e) + 1, len(found)))
        out.extend(found)
        return found

    for e in edges:
        if e[0] <= t < e[4] and e[1] >= g + 2:
            assert visit(e)
    prefix = [e for e in edges if e[0] <= t and e[1] in (g, g + 1)]

    def search(seq):
        if not seq:
            return
        p = max(range(len(seq)), key=lambda h: key(seq[h], k))
        win = seq[p]
        found = visit(win)
        assert bool(found) == (key(win, k) > t)
        if found:
            search(seq[:p])
            search(seq[p + 1 :])

    search(prefix)
    out.sort()
    assert out == cuts(0, len(X) - 1)
    intervals = list(zip([hits[0]] + [v for _, v in out], [u for u, _ in out] + [hits[-1]]))
    probes = 2 + 2 * len(tested)
    assert probes <= 4 * len(intervals)
    return [key(e, k) for e in prefix], tested, out, intervals, probes


def check():
    assert anchors == [0, 7, 9, 14]
    assert edges == [(0, 1, 0, 1, inf), (0, 2, 1, 3, 3), (3, 1, 1, 2, inf), (3, 1, 2, 3, inf)]
    assert [key(e, 2) for e in edges if e[1] == 1] == [3, -inf, 3]
    rows = [
        [key(e, b * g + r) for g in [1, 2] for e in edges if e[1] in (g, g + 1)] for r in range(b)
    ]
    assert rows == [
        [1, 3, 3, 3, 0],
        [1, 1, 0, 1, 0],
        [1, 1, 0, 1, 0],
        [-inf, 0, -inf, -inf, -inf],
    ]
    assert stack_bits(rows[0]) == "1011110000"
    assert all(len(stack_bits(row)) == 10 for row in rows)
    expected = {
        2: (
            [3],
            [(2, 1), (1, 2)],
            [(0, 3), (4, 7), (7, 12)],
            [(0, 0), (3, 4), (7, 7), (12, 14)],
            6,
        ),
        4: ([1, 3], [(2, 1), (1, 0)], [(7, 12)], [(0, 7), (12, 14)], 6),
        5: ([1, 1], [(1, 0)], [], [(0, 14)], 4),
    }
    for k, answer in expected.items():
        observed = trace(1, k)
        assert observed == answer, (k, observed)
        print(f"t=1 k={k}  sessions={observed[3]}  probes={observed[4]}")
    print("PASS: edge lifetimes, short and long keys, stack bits and query traces.")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run with assertions enabled.")
    check()
