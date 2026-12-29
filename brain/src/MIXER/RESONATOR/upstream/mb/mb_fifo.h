// Stereo sample FIFO with fixed capacity, for moving audio between the
// host's block size and a module's. Storage comes from an arena; push
// and pop never allocate.
#pragma once

#include <string.h>

struct mb_fifo {
    float* ch[2];
    int len;
    int cap;
};

// Pushes what fits; the rest is dropped.
static inline void mb_fifo_push(mb_fifo* f, float* const src[2], int n)
{
    if (f->len + n > f->cap)
        n = f->cap - f->len;
    for (int c = 0; c < 2; ++c)
        memcpy(f->ch[c] + f->len, src[c], n * sizeof(float));
    f->len += n;
}

// Removes n frames from the front, copying them to dst unless it is NULL.
static inline void mb_fifo_pop(mb_fifo* f, float* const dst[2], int n)
{
    for (int c = 0; c < 2; ++c) {
        if (dst)
            memcpy(dst[c], f->ch[c], n * sizeof(float));
        memmove(f->ch[c], f->ch[c] + n, (f->len - n) * sizeof(float));
    }
    f->len -= n;
}
