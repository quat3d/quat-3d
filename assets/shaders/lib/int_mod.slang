// int_mod.slang — Euclidean remainder of integers that may be negative
// (0 <= euclid_mod(a, n) < n for n > 0), the wrap of toroidal / clipmap
// indices and of texel coordinates across a seam.
//
// Built from unsigned remainders of non-negative values only:
// for a < 0, a mod n = n - 1 - ((-a - 1) mod n). `%` on a negative int is
// not portable in practice: the NVIDIA L4 driver (620.70) evaluated
// OpSRem(-1, 12) as 3, the unsigned remainder of 0xffffffff, while lavapipe
// returned -1 (#389). Never write `((a % n) + n) % n` on a signed `a`.

// n > 0 (n <= 0 is undefined: callers pass counts, periods and widths).
public int euclid_mod(int a, int n) {
    uint un = uint(n);
    return a >= 0 ? int(uint(a) % un) : int(un - 1u - (uint(-(a + 1)) % un));
}

// Per component; every n > 0.
public int3 euclid_mod(int3 a, int3 n) {
    return int3(euclid_mod(a.x, n.x), euclid_mod(a.y, n.y), euclid_mod(a.z, n.z));
}
