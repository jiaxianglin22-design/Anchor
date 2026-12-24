"""Variable-width model of the theorem. No C++ or fixed machine layout."""

from collections import Counter
from itertools import accumulate, combinations, product

INF = float("inf")
D = Counter()
if not __debug__:
    raise RuntimeError("Enable assertions for this check.")


def exhaustive(x, b):
    n = len(x)
    blocks = [x[i : i + b] for i in range(0, n, b)]
    m = len(blocks)
    mu = [min(y) for y in blocks]
    anchor = [i * b + y.index(mu[i]) for i, y in enumerate(blocks)]
    E = []
    for i, j in combinations(range(m), 2):
        birth = max(mu[i], mu[j])
        death = min(mu[i + 1 : j], default=INF)
        if birth < death:
            E.append((birth, j - i, i, j, death))
    E.sort()
    D["block_layouts"] += 1
    for k in range(1, n + 1):
        g = k // b
        F = {}
        for e in E:
            birth, d, i, j, death = e
            if d not in (g, g + 1):
                continue
            if g == 0:
                F[e] = max(
                    (min(x[u : u + k]) for u in range(anchor[i] + 1, anchor[j] - k + 1)),
                    default=-INF,
                )
            else:
                right = blocks[j] + (INF,) * (b - len(blocks[j]))
                both = sorted(
                    [*accumulate(blocks[i][::-1], min), *accumulate(right, min)], reverse=True
                )
                s = k - (d - 1) * b - 1
                F[e] = death if s < 0 else -INF if s >= 2 * b - 2 else min(death, both[s])
        for t in (-1, 0, 1):
            D["queries"] += 1
            hits = [h for h, xh in enumerate(x) if xh <= t]
            H = [h for h, v in enumerate(mu) if v <= t]
            if not hits:
                D["empty"] += 1
                assert not H and all(e[0] > t for e in E)
                continue
            expected = [(x, y) for x, y in zip(hits, hits[1:]) if y - x > k]
            truth = [*zip(H, H[1:])]
            assert sorted((e[2], e[3]) for e in E if e[0] <= t < e[4]) == truth

            def cuts(l, r, hits=hits, k=k):
                h = [u for u in hits if l <= u <= r]
                return [(x, y) for x, y in zip(h, h[1:]) if y - x > k]

            out = cuts(0, anchor[H[0]]) + cuts(anchor[H[-1]], n - 1)
            pc = 0
            actual = {}
            for e in E:
                birth, d, i, j, death = e
                if t < birth:
                    continue
                C = cuts(anchor[i], anchor[j]) if t < death else []
                if e in F:
                    D["key_decisions"] += 1
                    D["dead_eligible"] += int(t >= death)
                    assert (F[e] > t) == bool(C)
                    actual[e] = C
                elif d >= g + 2 and t < death:
                    assert C
                    out.extend(C)
                    pc += 1
                else:
                    assert not C

            def visit(a, F=F, t=t, actual=actual, out=out):
                if not a:
                    return 0, 0, 0
                e = max(a, key=F.get)
                visit_cost = 2 * int(e[4] > t)
                if not actual[e]:
                    return 1, 0, visit_cost
                out.extend(actual[e])
                i = a.index(e)
                l, u, L = visit(a[:i])
                r, v, R = visit(a[i + 1 :])
                return l + r + 1, u + v + 1, L + R + visit_cost

            if g:
                probes, ok, cost = visit(list(actual))
            else:
                probes = ok = cost = 0
                A = list(F)
                for q in range(0, len(A), b):
                    a = A[q : q + b]
                    e = max(a, key=F.get)
                    if F[e] <= t:
                        continue
                    if e in actual:
                        assert actual[e]
                        probes += 1
                        ok += 1
                        cost += 2
                        out.extend(actual[e])
                    candidates = [j for j in a if j != e and j in actual]
                    # Prefix restriction preserves the recursive maxima.
                    u, v, c = visit(candidates)
                    probes += u
                    ok += v
                    cost += c
            z = len(expected) + 1
            assert sorted(out) == expected
            assert probes <= 2 * ok + 1 and pc + ok <= z - 1
            accesses = 2 + 2 * pc + cost
            assert accesses <= 4 * z
            D["attain_4z"] += int(accesses == 4 * z)
            D["multi_cut_query"] += int(any(len(C) > 1 for C in actual.values()))


if __name__ == "__main__":
    for n in range(1, 9):
        for x in product((0, 1, INF), repeat=n):
            D["columns"] += 1
            for b in range(2, 6):
                exhaustive(x, b)
    print("metric,count")
    for k, v in sorted(D.items()):
        print(f"{k},{v}")
