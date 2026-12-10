#!/usr/bin/env python3
"""Генерира константите на SHA-256/SHA-512 (дробните части на корените на простите числа)."""
def primes(n):
    out, k = [], 2
    while len(out) < n:
        if all(k % p for p in out): out.append(k)
        k += 1
    return out
def iroot(x, r):
    lo, hi = 0, 1 << (x.bit_length() // r + 2)
    while lo < hi:
        m = (lo + hi + 1) // 2
        if m ** r <= x: lo = m
        else: hi = m - 1
    return lo
def frac(p, r, bits):
    return iroot(p << (r * bits), r) & ((1 << bits) - 1)
P = primes(80)
o = ["/* генерирано от tools/gen_crypto_tables.py */", "#pragma once"]
o.append("static const uint32_t K256[64] = {" + ", ".join("0x%08x" % frac(p, 3, 32) for p in P[:64]) + "};")
o.append("static const uint32_t H256[8] = {" + ", ".join("0x%08x" % frac(p, 2, 32) for p in P[:8]) + "};")
o.append("static const uint64_t K512[80] = {" + ", ".join("0x%016xULL" % frac(p, 3, 64) for p in P[:80]) + "};")
o.append("static const uint64_t H512[8] = {" + ", ".join("0x%016xULL" % frac(p, 2, 64) for p in P[:8]) + "};")
o.append("static const uint64_t H384[8] = {" + ", ".join("0x%016xULL" % frac(p, 2, 64) for p in P[8:16]) + "};")
print("\n".join(o))
