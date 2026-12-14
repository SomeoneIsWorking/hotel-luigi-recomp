/* The loops of the CPU skinning jobs (lm3_imports.c, which includes this once per kind of CPU): SKIN_RUN (main+0x5ae930,
 * without AABB) and SKIN_AABB_RUN (main+0x4dae80, with AABB at job+112/+128 and counts at job+144). SKIN_ATTR is the
 * target attribute, SK_FMA(a, s, acc) is the fused a * s + acc of four floats. */
SKIN_ATTR static inline __attribute__((always_inline)) void SKIN_RUN_IMPL(uint64_t job, float *out_base, float *aabb_out, int with_aabb) {
    const float *bones = (const float *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 0);
    const uint8_t *rec0 = (const uint8_t *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 8);
    const float *in0 = (const float *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 16);
    const uint16_t *cnt = (const uint16_t *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + (with_aabb ? 144 : 80));
    __m128 bmin = _mm_castsi128_ps(_mm_set1_epi32(0x7f7fffff));
    __m128 bmax = _mm_castsi128_ps(_mm_set1_epi32((int)0xff7fffffu));
    uint32_t j = 0, end;
    for (end = cnt[0]; j < end; j++) {                     /* one bone */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12, *a = bones + (size_t)r[0] * 16;
        __m128 a0 = SK_COL(a, 0), a1 = SK_COL(a, 1), a2 = SK_COL(a, 2), a3 = SK_COL(a, 3);
        __m128 p = _mm_mul_ps(a0, SK_S(0));
        p = SK_FMA(a1, SK_S(1), p);
        __m128 n = _mm_mul_ps(a0, SK_S(4)); n = SK_FMA(a1, SK_S(5), n);
        __m128 t = _mm_mul_ps(a0, SK_S(8)); t = SK_FMA(a1, SK_S(9), t);
        n = SK_FMA(a2, SK_S(6), n); t = SK_FMA(a2, SK_S(10), t);
        p = _mm_add_ps(p, a3);
        p = SK_FMA(a2, SK_S(2), p);
        skin_store(out_base + (size_t)j * 12, p, n, t, (const uint32_t *)fin);
        if (with_aabb) {
            __m128 pw = skin_with_w(p, fin + 3);
            bmin = _mm_min_ps(pw, bmin); bmax = _mm_max_ps(pw, bmax);
        }
    }
    for (end = j + cnt[1]; j < end; j++) {                 /* two */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12, *A = bones + (size_t)r[0] * 16, *B = bones + (size_t)r[1] * 16;
        float w[2]; memcpy(w, r + 4, sizeof w);
        __m128 w0 = _mm_set1_ps(w[0]), w1 = _mm_set1_ps(w[1]);
        __m128 m1 = _mm_mul_ps(SK_COL(A, 1), w0), m0 = _mm_mul_ps(SK_COL(A, 0), w0), m2 = _mm_mul_ps(SK_COL(A, 2), w0), p = _mm_mul_ps(SK_COL(A, 3), w0);
        m1 = SK_FMA(SK_COL(B, 1), w1, m1); m0 = SK_FMA(SK_COL(B, 0), w1, m0);
        p = SK_FMA(m0, SK_S(0), p);
        m2 = SK_FMA(SK_COL(B, 2), w1, m2);
        __m128 n = _mm_mul_ps(m0, SK_S(4)); n = SK_FMA(m1, SK_S(5), n);
        p = SK_FMA(SK_COL(B, 3), w1, p);
        __m128 t = _mm_mul_ps(m0, SK_S(8)); t = SK_FMA(m1, SK_S(9), t);
        n = SK_FMA(m2, SK_S(6), n);
        p = SK_FMA(m1, SK_S(1), p); p = SK_FMA(m2, SK_S(2), p);
        t = SK_FMA(m2, SK_S(10), t);
        skin_store(out_base + (size_t)j * 12, p, n, t, (const uint32_t *)fin);
        if (with_aabb) {
            __m128 pw = skin_with_w(p, fin + 3);
            bmin = _mm_min_ps(pw, bmin); bmax = _mm_max_ps(pw, bmax);
        }
    }
    for (end = j + cnt[2]; j < end; j++) {                 /* three */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12;
        const float *A = bones + (size_t)r[0] * 16, *B = bones + (size_t)r[1] * 16, *C = bones + (size_t)r[2] * 16;
        float w[3]; memcpy(w, r + 4, sizeof w);
        __m128 w0 = _mm_set1_ps(w[0]), w1 = _mm_set1_ps(w[1]), w2 = _mm_set1_ps(w[2]);
        __m128 m1 = _mm_mul_ps(SK_COL(A, 1), w0); m1 = SK_FMA(SK_COL(B, 1), w1, m1);
        __m128 m0 = _mm_mul_ps(SK_COL(A, 0), w0), m2 = _mm_mul_ps(SK_COL(A, 2), w0);
        m0 = SK_FMA(SK_COL(B, 0), w1, m0);
        __m128 p = _mm_mul_ps(SK_COL(A, 3), w0);
        m1 = SK_FMA(SK_COL(C, 1), w2, m1); m0 = SK_FMA(SK_COL(C, 0), w2, m0);
        p = SK_FMA(SK_COL(B, 3), w1, p); m2 = SK_FMA(SK_COL(B, 2), w1, m2);
        m2 = SK_FMA(SK_COL(C, 2), w2, m2);
        __m128 n = _mm_mul_ps(m0, SK_S(4));
        p = SK_FMA(m0, SK_S(0), p);
        __m128 t = _mm_mul_ps(m0, SK_S(8));
        p = SK_FMA(SK_COL(C, 3), w2, p); p = SK_FMA(m1, SK_S(1), p);
        n = SK_FMA(m1, SK_S(5), n); t = SK_FMA(m1, SK_S(9), t);
        n = SK_FMA(m2, SK_S(6), n); t = SK_FMA(m2, SK_S(10), t);
        p = SK_FMA(m2, SK_S(2), p);
        skin_store(out_base + (size_t)j * 12, p, n, t, (const uint32_t *)fin);
        if (with_aabb) {
            __m128 pw = skin_with_w(p, fin + 3);
            bmin = _mm_min_ps(pw, bmin); bmax = _mm_max_ps(pw, bmax);
        }
    }
    for (end = j + cnt[3]; j < end; j++) {                 /* four */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12;
        const float *A = bones + (size_t)r[0] * 16, *B = bones + (size_t)r[1] * 16, *C = bones + (size_t)r[2] * 16, *D = bones + (size_t)r[3] * 16;
        float w[4]; memcpy(w, r + 4, sizeof w);
        __m128 w0 = _mm_set1_ps(w[0]), w1 = _mm_set1_ps(w[1]), w2 = _mm_set1_ps(w[2]), w3 = _mm_set1_ps(w[3]);
        __m128 m1 = _mm_mul_ps(SK_COL(A, 1), w0), m0 = _mm_mul_ps(SK_COL(A, 0), w0);
        m1 = SK_FMA(SK_COL(B, 1), w1, m1);
        __m128 m2 = _mm_mul_ps(SK_COL(A, 2), w0);
        m0 = SK_FMA(SK_COL(B, 0), w1, m0);
        __m128 p = _mm_mul_ps(SK_COL(A, 3), w0);
        p = SK_FMA(SK_COL(B, 3), w1, p); m2 = SK_FMA(SK_COL(B, 2), w1, m2);
        m0 = SK_FMA(SK_COL(C, 0), w2, m0); m1 = SK_FMA(SK_COL(C, 1), w2, m1);
        p = SK_FMA(SK_COL(C, 3), w2, p); m2 = SK_FMA(SK_COL(C, 2), w2, m2);
        m1 = SK_FMA(SK_COL(D, 1), w3, m1); m0 = SK_FMA(SK_COL(D, 0), w3, m0);
        p = SK_FMA(m0, SK_S(0), p);
        m2 = SK_FMA(SK_COL(D, 2), w3, m2);
        __m128 n = _mm_mul_ps(m0, SK_S(4)); n = SK_FMA(m1, SK_S(5), n);
        p = SK_FMA(SK_COL(D, 3), w3, p);
        __m128 t = _mm_mul_ps(m0, SK_S(8)); t = SK_FMA(m1, SK_S(9), t); t = SK_FMA(m2, SK_S(10), t);
        p = SK_FMA(m1, SK_S(1), p);
        n = SK_FMA(m2, SK_S(6), n);
        p = SK_FMA(m2, SK_S(2), p);
        skin_store(out_base + (size_t)j * 12, p, n, t, (const uint32_t *)fin);
        if (with_aabb) {
            __m128 pw = skin_with_w(p, fin + 3);
            bmin = _mm_min_ps(pw, bmin); bmax = _mm_max_ps(pw, bmax);
        }
    }
    if (with_aabb) {
        _mm_storeu_ps(aabb_out, bmin);
        _mm_storeu_ps(aabb_out + 4, bmax);
    }
}
SKIN_ATTR static void SKIN_RUN(uint64_t job, float *out_base, float *aabb_out) {
    (void)aabb_out;
    SKIN_RUN_IMPL(job, out_base, NULL, 0);
}
SKIN_ATTR static void SKIN_AABB_RUN(uint64_t job, float *out_base, float *aabb_out) {
    SKIN_RUN_IMPL(job, out_base, aabb_out, 1);
}
