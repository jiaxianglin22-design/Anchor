"""Verify the aligned block-extrema witness and one-search examples in the paper.
Python 3.10+. No inputs, randomness, downloads or external programs.
"""

import itertools as it

import numpy as np


def summarize(x, b):
    y = x.reshape(-1, b)
    # Include both extreme values and both leftmost/rightmost witnesses.
    return np.stack(
        [
            y.min(1),
            y.max(1),
            y.argmin(1),
            y.argmax(1),
            b - 1 - y[:, ::-1].argmin(1),
            b - 1 - y[:, ::-1].argmax(1),
        ],
        1,
    )


def sessions(x, t, k):
    h = np.flatnonzero(x <= t)
    if len(h) == 0:
        return []
    q = np.flatnonzero(np.diff(h) > k)
    return list(zip(h[np.r_[0, q + 1]].tolist(), h[np.r_[q, len(h) - 1]].tolist()))


def paired(b, m):
    # On this input any adaptive search has to inspect every block to be exact.
    assert b >= 6 and b % 2 == 0
    n = m * b
    x = np.arange(n, dtype=np.int32) % 2
    y = summarize(x, b)
    assert sessions(x, 0, 2) == [(0, n - 2)]
    for i in range(m):
        a = i * b + 2
        x[a] = 1
        assert np.array_equal(summarize(x, b), y)
        assert sessions(x, 0, 2) == [(0, a - 2), (a + 2, n - 2)]
        x[a] = 0
    return m


def examples():
    # Exact worked example with first minimum in each active block.
    x = np.array([0, 3, 3, 1, 1, 3, 3, 0, 4, 3, 3, 3, 1, 1, 0, 3])
    assert sessions(x, 1, 2) == [(0, 0), (3, 4), (7, 7), (12, 14)]
    assert sessions(x, 1, 4) == [(0, 7), (12, 14)]
    assert sessions(x, 1, 5) == [(0, 14)]
    # Two crossing distances (1,2), k=4, b=3. Both live edges fail to cut.
    assert sessions(np.array([0, 2, 2, 1, 2, 0, 2, 2, 2, 1, 2, 0]), 1, 4) == [(0, 11)]
    # Premature pruning with a dead edge if its key is left uncapped.
    assert sessions(np.array([2, 0, 1, 1, 0, 2, 2, 0]), 1, 2) == [(1, 4), (7, 7)]
    # Tight, no-cache family: four choices of z for each b from 2 to 9.
    total = 0
    for b in range(2, 10):
        for z in (1, 2, 3, 2**b):
            x = np.ones(2 * z * b, dtype=np.int32)
            x[b - 1 :: 2 * b] = 0
            x[b :: 2 * b] = 0
            assert len(sessions(x, 0, b)) == z
            # Long key at d=g=1 and r=0 selects the b-th item.
            key = []
            for i in range(2 * z - 1):
                l = x[i * b : (i + 1) * b][::-1]
                r = x[(i + 1) * b : (i + 2) * b]
                key.append(
                    sorted([*np.minimum.accumulate(l), *np.minimum.accumulate(r)], reverse=True)[
                        b - 1
                    ]
                )
            assert key == [i % 2 for i in range(2 * z - 1)]
            todo = [(0, len(key))]
            reads = 2
            while todo:
                l, r = todo.pop()
                if l == r:
                    continue
                j = l + int(np.argmax(key[l:r]))
                reads += 2
                if key[j] > 0:
                    todo.extend([(l, j), (j + 1, r)])
            assert reads == 4 * z
            total += 1
    return total


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run with assertions enabled.")
    print("tight families", examples())
    print("block_width,blocks,summary_preserving_mutations")
    for b, m in it.product((6, 8, 10, 12, 16, 32, 64, 128), (1, 3, 8, 32, 64, 1024)):
        print(f"{b},{m},{paired(b, m)}")
    print("PASS")
