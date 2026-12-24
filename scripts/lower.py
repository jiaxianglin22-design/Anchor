"""Finite tests of the single endpoint-bit lower bound. Python 3.10+, no packages."""

from collections import Counter
from itertools import product
from math import log2

if not __debug__:
    raise RuntimeError("Run without -O")


def entropy(p):
    return -(p * log2(p) + (1 - p) * log2(1 - p)) if 0 < p < 1 else 0.0


def geometry(P, b, G, pad):
    R, L = 16 * P, b - 1
    n = 5 * b * (1 + G * R) + pad
    assert (n // (5 * b) - 1) // R == G and b >= 2
    starts = [5 * b * (i + 1) for i in range(G * R)]
    owner = [-1] * n
    for id, v in enumerate(starts):
        for u in range(v, v + L):
            owner[u] = id
    w = 4 * b + 2
    spans = bad = 0
    for s in range(n):
        ids = set()
        for e in range(s, min(n, s + w + 1)):
            if owner[e] >= 0:
                ids.add(owner[e])
            if e - s + 1 <= w:
                assert len(ids) <= 1
                spans += 1
            elif len(ids) > 1:
                bad += 1
                assert len(ids) == 2 and owner[s] >= 0 and owner[e] == owner[s] + 1
    assert bad == G * R - 1
    req = 0
    for U in product(range(R), repeat=G * L):
        A = [G * (L + 1) + 2] * n
        A[b - 1] = 0
        for id, v in enumerate(starts):
            g, i = divmod(id, R)
            A[v + b - 1] = g * (L + 1) + 1
            for j in range(L):
                A[v + L - 1 - j] = g * (L + 1) + j + 1 + (U[g * L + j] == i)
        for row, label in enumerate(U):
            g, j = divmod(row, L)
            t = g * (L + 1) + j + 1
            k = 4 * b + L - j
            # No formula for the hits is used in computing the answer.
            H = [idx for idx, a in enumerate(A) if a <= t]
            ends = [(u, v) for u, v in zip(H, H[1:]) if v - u > k]
            assert len(ends) == 1 and H[0] == b - 1 and H[-1] == 5 * b * R * (g + 1) + b - 1
            u, v = ends[0]
            assert v - u == k + 1 and u == 5 * b * (g * R + label) + b - 1
            assert (u // b) % 2 == label % 2
            if b % 2 == 0:
                assert u % 2 == 1  # raw coordinate parity would be constant
            req += 1
    return n, R ** (G * L), req, spans, bad


def paths(q, G, depth):
    # The label of the requested row is 0 in group 0, by relabelling.
    # All non-target hidden addresses are treated as losses, even when
    # the actual guess would be correct. Empty probes can be deleted.
    R = 2 * q
    bits = [0] * (G * R)
    count = 0
    for choices in product(range(q), repeat=2 * G - 1):
        count += 1
        for slot, u in enumerate(choices, 1):
            pos = (slot // 2) * R + slot % 2 + 2 * u
            bits[pos] |= 1 << (count - 1)
    assert count == q ** (2 * G - 1) and not bits[0]
    largest = [0] * (depth + 1)
    total = ties = cross = 0

    def extend(d, lost, ended):
        nonlocal total, ties, cross
        if d:
            total += 1
            p = lost.bit_count()
            largest[d] = max(largest[d], p)
            assert p * q <= d * count
            ties += p * q == d * count
        if d < depth:
            for i, bit in enumerate(bits):
                if i >= R and not ended and bit & ~lost:
                    cross += 1
                extend(d + 1, lost if ended else lost | bit, ended or i == 0)

    extend(0, 0, False)
    assert total == sum((G * R) ** d for d in range(1, depth + 1))
    assert largest[1:] == [count * min(d, q) // q for d in range(1, depth + 1)]
    return total, count, ties, cross, largest[1:]


def conditional_cells(q, G, L):
    R, M = 2 * q, G * L
    labels = list(product(range(R), repeat=M))
    # V is equivalent to the mask addresses plus each row's visible
    # positive address, or a missing label if no visible positive exists.
    hidden_count = [0] * (len(labels) * M)
    hist = Counter()
    tested = []
    nmask = q ** (2 * G)
    for slots in product(range(q), repeat=2 * G):
        masked = [(slots[2 * g] * 2, slots[2 * g + 1] * 2 + 1) for g in range(G)]
        groups = {}
        for ix, U in enumerate(labels):
            V = tuple(-1 if u in masked[j // L] else u for j, u in enumerate(U))
            B = tuple(u % 2 for u, v in zip(U, V) if v < 0)
            assert B not in groups.setdefault(V, {})
            groups[V][B] = ix
            for j, v in enumerate(V):
                hidden_count[M * ix + j] += v < 0
        for V, rec in groups.items():
            h = V.count(-1)
            assert len(rec) == 2**h
            hist[h] += 1
            if h:
                tested.append((h, tuple(rec[y] for y in product((0, 1), repeat=h))))
    assert set(hidden_count) == {nmask // q}
    assert sum(h * 2**h * p for h, p in hist.items()) * q == len(labels) * nmask * M
    return labels, nmask, hist, tested


def posterior(h):
    out = []
    N = 2**h
    for word in range(2**N):
        posterior0 = [i for i in range(N) if not (word >> i) & 1]
        posterior1 = [i for i in range(N) if (word >> i) & 1]
        # Integer counts under uniform prior. Entropy in bits.
        joint = marginal = mistakes = 0.0
        for idx in [posterior0, posterior1]:
            if not idx:
                continue
            joint += len(idx) * log2(len(idx))
            for j in range(h):
                ones = sum((i >> j) & 1 for i in idx)
                marginal += len(idx) * entropy(ones / len(idx))
                mistakes += min(ones, len(idx) - ones)
        out.append((joint, marginal, mistakes))
    return out


def entropy_check(q, G, L, full):
    labels, nmask, hist, where = conditional_cells(q, G, L)
    N, M = len(labels), L * G
    normal = N * nmask
    slots = normal * M // q
    tables = {h: posterior(h) for h in range(1, M + 1)}
    cells = Counter(where)
    if full:
        assert N == 16
        # Label 0's state fixed to zero, the complement is redundant.
        words = range(0, 2**N, 2)
    else:
        words = sorted(
            {
                sum(fn(U) << i for i, U in enumerate(labels))
                for fn in (
                    lambda U: 0,
                    lambda U: U[0] % 2,
                    lambda U: sum(U) % 2,
                    lambda U: int(sum(U) % 3 == 0),
                    lambda U: int(U[0] >= q),
                )
            }
        )
    strict = 0
    for state in words:
        joint = marginal = mistakes = 0.0
        for (h, cell), mul in cells.items():
            advice = sum(((state >> x) & 1) << k for k, x in enumerate(cell))
            a, r, e = tables[h][advice]
            joint += a * mul
            marginal += r * mul
            mistakes += e * mul
        I = (slots - joint) / normal
        F = (M / q) * (1 - entropy(mistakes / slots))
        assert -1e-9 <= I <= 1 + 1e-9
        assert joint <= marginal + 1e-8 and marginal <= slots * entropy(mistakes / slots) + 1e-8
        assert F <= I + 1e-9
        strict += marginal > joint + 1e-8
    return N, nmask, sorted(hist.items()), len(words), strict


def run():
    print("geometry (P,b,G,pad) -> n,columns,requests,legal_windows,overwide_twins")
    for args in [(1, 2, 3, 0), (1, 3, 2, 1), (1, 4, 1, 18), (2, 3, 1, 4), (8, 2, 2, 11)]:
        print(args, geometry(*args))
    print(
        "paths (q,G,depth) -> paths,masks_per_path,equalities,prefixes_exposing_another_group,max_lost_by_length"
    )
    for args in [(2, 2, 6), (8, 2, 4), (64, 1, 3)]:
        print(args, paths(*args))
    print(
        "entropy (q,G,L,all_advice) -> inputs,masks,views_by_hidden_count,advice_partitions,strict_subadditivity"
    )
    for args in [
        (2, 1, 2, True),
        (2, 2, 1, True),
        (8, 1, 1, True),
        (8, 1, 2, False),
        (8, 2, 1, False),
        (64, 1, 1, False),
    ]:
        print(args, entropy_check(*args))
    print("PASS")


if __name__ == "__main__":
    run()
