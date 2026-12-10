/* Yaz0 in C for tools/yaz0.py: the same greedy matcher as yaz0.compress() (for each
 * 3-byte key the newest 64 earlier places within 4 KB, longest match wins, first on a
 * tie), so its output is byte for byte the Python one's, only much faster.
 * Built on first use by yaz0.py: cc -O2 -shared -fPIC -o _yaz0_fast.so yaz0_fast.c */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define HASH_BITS 16
#define WINDOW 0x1000
#define MAX_LEN 0x111
#define CANDIDATES 64

/* out must hold 16 + n + n / 8 + 16 bytes; returns the compressed size, or -1 */
long yaz0_compress(const uint8_t *data, long n, uint8_t *out)
{
    int32_t *head = malloc(sizeof(int32_t) << HASH_BITS);
    int32_t *prev = malloc(sizeof(int32_t) * (n > 0 ? n : 1));
    if (!head || !prev) { free(head); free(prev); return -1; }
    memset(head, 0xFF, sizeof(int32_t) << HASH_BITS);
    memcpy(out, "Yaz0", 4);
    out[4] = n >> 24; out[5] = n >> 16; out[6] = n >> 8; out[7] = n;
    memset(out + 8, 0, 8);
    long o = 16, pos = 0;
#define KEY(p) (((uint32_t)data[p] << 16) | ((uint32_t)data[(p) + 1] << 8) | data[(p) + 2])
#define HASH(k) ((((k) * 2654435761u) >> (32 - HASH_BITS)) & ((1u << HASH_BITS) - 1))
#define INSERT(p) do { if ((p) + 3 <= n) { uint32_t h_ = HASH(KEY(p)); prev[p] = head[h_]; head[h_] = (int32_t)(p); } } while (0)
    while (pos < n) {
        long flags_at = o++;
        uint8_t flags = 0;
        for (int bit = 7; bit >= 0; bit--) {
            if (pos >= n) break;
            long best_len = 0, best_dist = 0;
            if (pos + 3 <= n) {
                uint32_t key = KEY(pos);
                int seen = 0;
                for (int32_t start = head[HASH(key)]; start >= 0 && seen < CANDIDATES; start = prev[start]) {
                    long dist = pos - start;
                    if (dist > WINDOW) break;
                    if (KEY(start) != key) continue;
                    seen++;
                    long limit = n - pos < MAX_LEN ? n - pos : MAX_LEN;
                    long length = 3;
                    while (length < limit && data[start + length] == data[pos + length]) length++;
                    if (length > best_len) {
                        best_len = length; best_dist = dist;
                        if (length == limit) break;
                    }
                }
            }
            if (best_len >= 3) {
                long d = best_dist - 1;
                if (best_len >= 0x12) {
                    out[o++] = d >> 8; out[o++] = d & 0xFF; out[o++] = best_len - 0x12;
                } else {
                    out[o++] = ((best_len - 2) << 4) | (d >> 8); out[o++] = d & 0xFF;
                }
                for (long p = pos; p < pos + best_len; p++) INSERT(p);
                pos += best_len;
            } else {
                flags |= 1 << bit;
                out[o++] = data[pos];
                INSERT(pos);
                pos++;
            }
        }
        out[flags_at] = flags;
    }
    free(head); free(prev);
    return o;
}

/* returns 0, or -1 on bad data */
long yaz0_decompress(const uint8_t *data, long n, uint8_t *out, long size)
{
    long src = 16, o = 0;
    while (o < size) {
        if (src >= n) return -1;
        uint8_t header = data[src++];
        for (int bit = 7; bit >= 0 && o < size; bit--) {
            if (header & (1 << bit)) {
                if (src >= n) return -1;
                out[o++] = data[src++];
            } else {
                if (src + 1 >= n) return -1;
                uint8_t b1 = data[src], b2 = data[src + 1];
                src += 2;
                long distance = (((long)(b1 & 0x0F) << 8) | b2) + 1, length = b1 >> 4;
                if (length == 0) { if (src >= n) return -1; length = data[src++] + 0x12; }
                else length += 2;
                if (distance > o) return -1;
                for (long i = 0; i < length && o < size; i++, o++) out[o] = out[o - distance];
            }
        }
    }
    return 0;
}
