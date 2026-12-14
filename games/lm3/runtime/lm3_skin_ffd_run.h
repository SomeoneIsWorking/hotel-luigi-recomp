/* The loops of the 4x4x4 cubic Bezier FFD lattice CPU skinning jobs (main+0x520aa0 with AABB, main+0x5f24f0 without AABB;
 * Gooigi's squishy body deformation, issue #208). Included once per kind of CPU (SSE + FMA and SSE2 via hl_fmadd_ps_soft).
 * Each vertex is skinned by 1..4 bones into lattice space, then the 4x4x4 Bernstein lattice (48 vec4s = 16 (X,Y,Z) triples)
 * is evaluated at both p and q = p + 0.01*n so out_pos = L(p) and out_normal = L(q) - L(p), matching the lifted NEON
 * operation order bit for bit. */
SKIN_ATTR static inline __attribute__((always_inline)) void SKIN_FFD_EVAL(
    const float *lat, __m128 p, __m128 n, __m128 t, const float *fin, float *out,
    __m128 *bmin, __m128 *bmax, int with_aabb)
{
    const __m128 one = _mm_set1_ps(1.0f), three = _mm_set1_ps(3.0f), eps = _mm_set1_ps(0.01f);
    __m128 q = SK_FMA(eps, n, p);
    __m128 pom = _mm_sub_ps(one, p), pom2 = _mm_mul_ps(pom, pom), p2 = _mm_mul_ps(p, p);
    __m128 pb0 = _mm_mul_ps(pom2, pom);
    __m128 pb1 = _mm_mul_ps(_mm_mul_ps(p, three), pom2);
    __m128 pb2 = _mm_mul_ps(_mm_mul_ps(pom, three), p2);
    __m128 pb3 = _mm_mul_ps(p2, p);
    _MM_TRANSPOSE4_PS(pb0, pb1, pb2, pb3); /* pb0=Bx(p), pb1=By(p), pb2=Bz(p) */

    __m128 qom = _mm_sub_ps(one, q), qom2 = _mm_mul_ps(qom, qom), q2 = _mm_mul_ps(q, q);
    __m128 qb0 = _mm_mul_ps(qom2, qom);
    __m128 qb1 = _mm_mul_ps(_mm_mul_ps(q, three), qom2);
    __m128 qb2 = _mm_mul_ps(_mm_mul_ps(qom, three), q2);
    __m128 qb3 = _mm_mul_ps(q2, q);
    _MM_TRANSPOSE4_PS(qb0, qb1, qb2, qb3); /* qb0=Bx(q), qb1=By(q), qb2=Bz(q) */

    __m128 px = _mm_setzero_ps(), py = _mm_setzero_ps(), pz = _mm_setzero_ps();
    __m128 qx = _mm_setzero_ps(), qy = _mm_setzero_ps(), qz = _mm_setzero_ps();
#define SK_FFD_J(i, j, pby, qby, first) do { \
    __m128 pw = _mm_mul_ps(pb2, _mm_shuffle_ps((pby), (pby), _MM_SHUFFLE(j, j, j, j))); \
    __m128 qw = _mm_mul_ps(qb2, _mm_shuffle_ps((qby), (qby), _MM_SHUFFLE(j, j, j, j))); \
    const float *lp = lat + ((i) * 4 + (j)) * 12; \
    __m128 lx = _mm_loadu_ps(lp), ly = _mm_loadu_ps(lp + 4), lz = _mm_loadu_ps(lp + 8); \
    if (first) { \
        px = _mm_mul_ps(pw, lx); py = _mm_mul_ps(pw, ly); pz = _mm_mul_ps(pw, lz); \
        qx = _mm_mul_ps(qw, lx); qy = _mm_mul_ps(qw, ly); qz = _mm_mul_ps(qw, lz); \
    } else { \
        px = SK_FMA(pw, lx, px); py = SK_FMA(pw, ly, py); pz = SK_FMA(pw, lz, pz); \
        qx = SK_FMA(qw, lx, qx); qy = SK_FMA(qw, ly, qy); qz = SK_FMA(qw, lz, qz); \
    } \
} while (0)
#define SK_FFD_I(i, first_row) do { \
    __m128 pby = _mm_mul_ps(pb1, _mm_shuffle_ps(pb0, pb0, _MM_SHUFFLE(i, i, i, i))); \
    __m128 qby = _mm_mul_ps(qb1, _mm_shuffle_ps(qb0, qb0, _MM_SHUFFLE(i, i, i, i))); \
    SK_FFD_J(i, 0, pby, qby, first_row); \
    SK_FFD_J(i, 1, pby, qby, 0); \
    SK_FFD_J(i, 2, pby, qby, 0); \
    SK_FFD_J(i, 3, pby, qby, 0); \
} while (0)
    SK_FFD_I(0, 1);
    SK_FFD_I(1, 0);
    SK_FFD_I(2, 0);
    SK_FFD_I(3, 0);
#undef SK_FFD_I
#undef SK_FFD_J

    float ox = ffd_hsum_add(px), oy = ffd_hsum_add(py), oz = ffd_hsum_add(pz);
    float nx = ffd_hsum_addp(_mm_sub_ps(qx, px));
    float ny = ffd_hsum_addp(_mm_sub_ps(qy, py));
    float nz = ffd_hsum_addp(_mm_sub_ps(qz, pz));
    const uint32_t *in_u = (const uint32_t *)fin;
    uint32_t *out_u = (uint32_t *)out;
    float tf[4];
    _mm_storeu_ps(tf, t);
    out[0] = ox; out[1] = oy; out[2] = oz; out_u[3] = in_u[3];
    out[4] = nx; out[5] = ny; out[6] = nz; out_u[7] = in_u[7];
    out[8] = tf[0]; out[9] = tf[1]; out[10] = tf[2]; out_u[11] = in_u[11];
    if (with_aabb) {
        __m128 op = _mm_loadu_ps(out);
        *bmin = _mm_min_ps(op, *bmin);
        *bmax = _mm_max_ps(op, *bmax);
    }
}

SKIN_ATTR static inline __attribute__((always_inline)) void SKIN_FFD_IMPL(uint64_t job, float *out_base, float *aabb_out, int with_aabb) {
    const float *bones = (const float *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 0);
    const uint8_t *rec0 = (const uint8_t *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 8);
    const float *in0 = (const float *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + 16);
    const float *lat = (const float *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + (with_aabb ? 80 : 72));
    const uint16_t *cnt = (const uint16_t *)(uintptr_t)*(const uint64_t *)(uintptr_t)(job + (with_aabb ? 160 : 80));
    __m128 bmin = _mm_castsi128_ps(_mm_set1_epi32(0x7f7fffff));
    __m128 bmax = _mm_castsi128_ps(_mm_set1_epi32((int)0xff7fffffu));
    uint32_t j = 0, end;
    for (end = cnt[0]; j < end; j++) {                     /* one bone */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12, *a = bones + (size_t)r[0] * 16;
        __m128 a0 = SK_COL(a, 0), a1 = SK_COL(a, 1), a2 = SK_COL(a, 2), a3 = SK_COL(a, 3);
        __m128 p = SK_FMA(a2, SK_S(2), SK_FMA(a1, SK_S(1), SK_FMA(a0, SK_S(0), a3)));
        __m128 n = SK_FMA(a2, SK_S(6), SK_FMA(a1, SK_S(5), _mm_mul_ps(a0, SK_S(4))));
        __m128 t = SK_FMA(a2, SK_S(10), SK_FMA(a1, SK_S(9), _mm_mul_ps(a0, SK_S(8))));
        SKIN_FFD_EVAL(lat, p, n, t, fin, out_base + (size_t)j * 12, &bmin, &bmax, with_aabb);
    }
    for (end = j + cnt[1]; j < end; j++) {                 /* two */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12;
        const float *A = bones + (size_t)r[0] * 16, *B = bones + (size_t)r[1] * 16;
        float w[2]; memcpy(w, r + 4, sizeof w);
        __m128 w0 = _mm_set1_ps(w[0]), w1 = _mm_set1_ps(w[1]);
        __m128 m0 = SK_FMA(SK_COL(B, 0), w1, _mm_mul_ps(SK_COL(A, 0), w0));
        __m128 m1 = SK_FMA(SK_COL(B, 1), w1, _mm_mul_ps(SK_COL(A, 1), w0));
        __m128 m2 = SK_FMA(SK_COL(B, 2), w1, _mm_mul_ps(SK_COL(A, 2), w0));
        __m128 m3 = SK_FMA(SK_COL(B, 3), w1, _mm_mul_ps(SK_COL(A, 3), w0));
        __m128 p = SK_FMA(m2, SK_S(2), SK_FMA(m1, SK_S(1), SK_FMA(m0, SK_S(0), m3)));
        __m128 n = SK_FMA(m2, SK_S(6), SK_FMA(m1, SK_S(5), _mm_mul_ps(m0, SK_S(4))));
        __m128 t = SK_FMA(m2, SK_S(10), SK_FMA(m1, SK_S(9), _mm_mul_ps(m0, SK_S(8))));
        SKIN_FFD_EVAL(lat, p, n, t, fin, out_base + (size_t)j * 12, &bmin, &bmax, with_aabb);
    }
    for (end = j + cnt[2]; j < end; j++) {                 /* three */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12;
        const float *A = bones + (size_t)r[0] * 16, *B = bones + (size_t)r[1] * 16, *C = bones + (size_t)r[2] * 16;
        float w[3]; memcpy(w, r + 4, sizeof w);
        __m128 w0 = _mm_set1_ps(w[0]), w1 = _mm_set1_ps(w[1]), w2 = _mm_set1_ps(w[2]);
        __m128 m0 = SK_FMA(SK_COL(C, 0), w2, SK_FMA(SK_COL(B, 0), w1, _mm_mul_ps(SK_COL(A, 0), w0)));
        __m128 m1 = SK_FMA(SK_COL(C, 1), w2, SK_FMA(SK_COL(B, 1), w1, _mm_mul_ps(SK_COL(A, 1), w0)));
        __m128 m2 = SK_FMA(SK_COL(C, 2), w2, SK_FMA(SK_COL(B, 2), w1, _mm_mul_ps(SK_COL(A, 2), w0)));
        __m128 m3 = SK_FMA(SK_COL(C, 3), w2, SK_FMA(SK_COL(B, 3), w1, _mm_mul_ps(SK_COL(A, 3), w0)));
        __m128 p = SK_FMA(m2, SK_S(2), SK_FMA(m1, SK_S(1), SK_FMA(m0, SK_S(0), m3)));
        __m128 n = SK_FMA(m2, SK_S(6), SK_FMA(m1, SK_S(5), _mm_mul_ps(m0, SK_S(4))));
        __m128 t = SK_FMA(m2, SK_S(10), SK_FMA(m1, SK_S(9), _mm_mul_ps(m0, SK_S(8))));
        SKIN_FFD_EVAL(lat, p, n, t, fin, out_base + (size_t)j * 12, &bmin, &bmax, with_aabb);
    }
    for (end = j + cnt[3]; j < end; j++) {                 /* four */
        const uint8_t *r = rec0 + (size_t)j * 20; const float *fin = in0 + (size_t)j * 12;
        const float *A = bones + (size_t)r[0] * 16, *B = bones + (size_t)r[1] * 16, *C = bones + (size_t)r[2] * 16, *D = bones + (size_t)r[3] * 16;
        float w[4]; memcpy(w, r + 4, sizeof w);
        __m128 w0 = _mm_set1_ps(w[0]), w1 = _mm_set1_ps(w[1]), w2 = _mm_set1_ps(w[2]), w3 = _mm_set1_ps(w[3]);
        __m128 m0 = SK_FMA(SK_COL(D, 0), w3, SK_FMA(SK_COL(C, 0), w2, SK_FMA(SK_COL(B, 0), w1, _mm_mul_ps(SK_COL(A, 0), w0))));
        __m128 m1 = SK_FMA(SK_COL(D, 1), w3, SK_FMA(SK_COL(C, 1), w2, SK_FMA(SK_COL(B, 1), w1, _mm_mul_ps(SK_COL(A, 1), w0))));
        __m128 m2 = SK_FMA(SK_COL(D, 2), w3, SK_FMA(SK_COL(C, 2), w2, SK_FMA(SK_COL(B, 2), w1, _mm_mul_ps(SK_COL(A, 2), w0))));
        __m128 m3 = SK_FMA(SK_COL(D, 3), w3, SK_FMA(SK_COL(C, 3), w2, SK_FMA(SK_COL(B, 3), w1, _mm_mul_ps(SK_COL(A, 3), w0))));
        __m128 p = SK_FMA(m2, SK_S(2), SK_FMA(m1, SK_S(1), SK_FMA(m0, SK_S(0), m3)));
        __m128 n = SK_FMA(m2, SK_S(6), SK_FMA(m1, SK_S(5), _mm_mul_ps(m0, SK_S(4))));
        __m128 t = SK_FMA(m2, SK_S(10), SK_FMA(m1, SK_S(9), _mm_mul_ps(m0, SK_S(8))));
        SKIN_FFD_EVAL(lat, p, n, t, fin, out_base + (size_t)j * 12, &bmin, &bmax, with_aabb);
    }
    if (with_aabb) {
        _mm_storeu_ps(aabb_out, bmin);
        _mm_storeu_ps(aabb_out + 4, bmax);
    }
}
SKIN_ATTR static void SKIN_FFD_RUN(uint64_t job, float *out_base, float *aabb_out) {
    (void)aabb_out;
    SKIN_FFD_IMPL(job, out_base, NULL, 0);
}
SKIN_ATTR static void SKIN_FFD_AABB_RUN(uint64_t job, float *out_base, float *aabb_out) {
    SKIN_FFD_IMPL(job, out_base, aabb_out, 1);
}
