#include <iostream>
#include <cstdint>
#include <cstring>
#include "rs.h"

using namespace std;

uint8_t of_modnn(int x)
{
    uint16_t field_size = (1 << 8) - 1;
    while (x >= field_size)
    {
        x -= field_size;
        x = (x >> 8) + (x & field_size);
    }
    return x;
}

int of_galois_field_2_8_invert_vdm(uint8_t *src, int k)
{
    int i, j, row, col;
    uint8_t *b, *c, *p;
    uint8_t t, xx;

    if (k == 1) /* degenerate case, matrix must be p^0 = 1 */
        return 0;
    /*
     * c holds the coefficient of P(x) = Prod (x - p_i), i=0..k-1
     * b holds the coefficient for the matrix inversion
     */
    c = (uint8_t *)malloc(1 * k * sizeof(uint8_t));
    b = (uint8_t *)malloc(1 * k * sizeof(uint8_t));
    p = (uint8_t *)malloc(1 * k * sizeof(uint8_t));

    for (j = 1, i = 0; i < k; i++, j += k)
    {
        c[i] = 0;
        p[i] = src[j]; /* p[i] */
    }
    /*
     * construct coeffs. recursively. We know c[k] = 1 (implicit)
     * and start P_0 = x - p_0, then at each stage multiply by
     * x - p_i generating P_i = x P_{i-1} - p_i P_{i-1}
     * After k steps we are done.
     */
    c[k - 1] = p[0]; /* really -p(0), but x = -x in GF(2^m) */
    for (i = 1; i < k; i++)
    {
        uint8_t p_i = p[i]; /* see above comment */
        for (j = k - 1 - (i - 1); j < k - 1; j++)
            c[j] ^= of_gf_2_8_mul_table[p_i][c[j + 1]];
        c[k - 1] ^= p_i;
    }

    for (row = 0; row < k; row++)
    {
        /*
         * synthetic division etc.
         */
        xx = p[row];
        t = 1;
        b[k - 1] = 1; /* this is in fact c[k] */
        for (i = k - 2; i >= 0; i--)
        {
            b[i] = c[i + 1] ^ of_gf_2_8_mul_table[xx][b[i + 1]];
            t = of_gf_2_8_mul_table[xx][t] ^ b[i];
        }
        for (col = 0; col < k; col++)
            src[col * k + row] = of_gf_2_8_mul_table[of_gf_2_8_inv[t]][b[col]];
    }
    free(c);
    free(b);
    free(p);
    return 0;
}

void of_galois_field_2_8_matmul(uint8_t *a, uint8_t *b, uint8_t *c, int n, int k, int m)
{
    int row, col, i;

    for (row = 0; row < n; row++)
    {
        for (col = 0; col < m; col++)
        {
            uint8_t *pa = &a[row * k];
            uint8_t *pb = &b[col];
            uint8_t acc = 0;
            for (i = 0; i < k; i++, pa++, pb += m)
                acc ^= of_gf_2_8_mul_table[*pa][*pb];
            c[row * m + col] = acc;
        }
    }
}

void of_rs_2m_build_encoding_matrix(uint8_t *enc_matrix, int k, int r)
{
    uint8_t *tmp_m, *p;
    int col, row;
    tmp_m = (uint8_t *)malloc((k + r) * (k));

    /*
     * fill the matrix with powers of field elements, starting from 0.
     * The first row is special, cannot be computed with exp. table.
     */
    tmp_m[0] = 1; // 矩阵应该是k+r行k列，存储顺序为按行存储
    for (col = 1; col < k; col++)
        tmp_m[col] = 0;
    for (p = tmp_m + k, row = 0; row < k + r - 1; row++, p += k)
    {
        for (col = 0; col < k; col++)
            p[col] = of_gf_2_8_exp[of_modnn(row * col)];
    }

    /*
     * quick code to build systematic matrix: invert the top
     * k*k vandermonde matrix, multiply right the bottom n-k rows
     * by the inverse, and construct the identity matrix at the top.
     */
    of_galois_field_2_8_invert_vdm(tmp_m, k);
    of_galois_field_2_8_matmul(tmp_m + k * k, tmp_m, enc_matrix + k * k, r, k, k);
    /*
     * the upper matrix is I so do not bother with a slow multiply
     */
    memset(enc_matrix, 0, k * k * sizeof(uint8_t));

    for (p = enc_matrix, col = 0; col < k; col++, p += k + 1)
        *p = 1;

    free(tmp_m);

    // for (int i = 0; i < k + r; i++)
    // {
    //     for (int j = 0; j < k; j++)
    //     {
    //         printf("%3u ", enc_matrix[i * k + j]);
    //     }
    //     printf("\n"); // 每打印完一行就换行
    // }
}