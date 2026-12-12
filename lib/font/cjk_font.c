#include "cjk_font.h"

#ifdef CJK_FONT_HOST_TEST
// host side regression build (zh/host_test) - plain libc instead of the
// CHDK wrappers, so the loader / lookup / decoder can be tested off camera
#include "cjk_host_shim.h"
#else
#include "stdlib.h"
#include "stdio.h"
#include "string.h"
#endif

//-------------------------------------------------------------------
#define CJK_MAGIC       0x314B4A43  /* 'C','J','K','1' */
#define CJK_MAX_HEIGHT  64
#define CJK_MAX_WBYTES  8
#define CJK_MAX_COUNT   0x10000
#define CJK_UBUF_SIZE   256         // uncached bounce buffer for SD reads

// Header as separate structure so it maps directly onto the file layout -
// do not change !
typedef struct __attribute__((packed)) {
    unsigned int    magic;
    unsigned short  height;
    unsigned short  wbytes;
    unsigned int    count;
    unsigned int    index_off;
    unsigned int    glyphs_off;
} cjk_hdr_t;

static cjk_font_t cjk_fonts[CJK_FONT_COUNT];

static const char *const cjk_font_paths[CJK_FONT_COUNT] = {
    "A/CHDK/FONTS/CJK.RBF",
    "A/CHDK/FONTS/CJK16.RBF",
};

//-------------------------------------------------------------------
// Read 'len' bytes from fd into 'dest' (cached memory) through a small
// uncached bounce buffer.  The uncached / DMA pool is scarce and must never
// be held while drawing, so it is only borrowed for the duration of a read.
static int cjk_read(int fd, unsigned char *dest, int len, unsigned char *ubuf)
{
    int total = 0;

    while (len > 0)
    {
        int chunk = (len > CJK_UBUF_SIZE) ? CJK_UBUF_SIZE : len;
        if (read(fd, ubuf, chunk) != chunk)
            return -1;
        memcpy(dest, ubuf, chunk);
        dest += chunk;
        len -= chunk;
        total += chunk;
    }

    return total;
}

//-------------------------------------------------------------------
static void cjk_font_load_slot(int slot)
{
    cjk_hdr_t h;
    unsigned short *index = 0;
    unsigned char *glyphs = 0;
    unsigned char *ubuf;
    unsigned int idx_size, glyph_size;
    long fsize;
    int fd, i;

    fd = open(cjk_font_paths[slot], O_RDONLY, 0777);
    if (fd < 0)
        return;

    ubuf = (unsigned char*)umalloc(CJK_UBUF_SIZE);
    if (!ubuf)
    {
        close(fd);
        return;
    }

    do
    {
        fsize = lseek(fd, 0, SEEK_END);
        if (fsize < (long)sizeof(h))
            break;
        lseek(fd, 0, SEEK_SET);

        if (cjk_read(fd, (unsigned char*)&h, sizeof(h), ubuf) != (int)sizeof(h))
            break;

        // sanity check the header before trusting any offset in it
        if (h.magic != CJK_MAGIC ||
            h.height == 0 || h.height > CJK_MAX_HEIGHT ||
            h.wbytes == 0 || h.wbytes > CJK_MAX_WBYTES ||
            h.count == 0 || h.count > CJK_MAX_COUNT)
            break;

        idx_size = h.count * 2;
        glyph_size = h.count * h.height * h.wbytes;

        if ((unsigned long)h.index_off + idx_size > (unsigned long)fsize)
            break;
        if ((unsigned long)h.glyphs_off + glyph_size > (unsigned long)fsize)
            break;

        index = (unsigned short*)malloc(idx_size);
        glyphs = (unsigned char*)malloc(glyph_size);
        if (!index || !glyphs)
            break;

        lseek(fd, h.index_off, SEEK_SET);
        if (cjk_read(fd, (unsigned char*)index, idx_size, ubuf) != (int)idx_size)
            break;

        // the codepoint table must be strictly ascending - the binary search
        // in cjk_glyph_index() depends on it
        for (i = 1; i < (int)h.count; i++)
        {
            if (index[i-1] >= index[i])
                break;
        }
        if (i < (int)h.count)
            break;

        lseek(fd, h.glyphs_off, SEEK_SET);
        if (cjk_read(fd, glyphs, glyph_size, ubuf) != (int)glyph_size)
            break;

        // only publish once both tables are fully loaded
        cjk_fonts[slot].height = h.height;
        cjk_fonts[slot].wbytes = h.wbytes;
        cjk_fonts[slot].count  = h.count;
        cjk_fonts[slot].index  = index;
        cjk_fonts[slot].glyphs = glyphs;
        index = 0;
        glyphs = 0;
    } while (0);

    if (index)
        free(index);
    if (glyphs)
        free(glyphs);
    ufree(ubuf);
    close(fd);
}

//-------------------------------------------------------------------
void cjk_font_init(void)
{
    int i;

    for (i = 0; i < CJK_FONT_COUNT; i++)
    {
        if (!cjk_fonts[i].index)
            cjk_font_load_slot(i);
    }
}

//-------------------------------------------------------------------
const cjk_font_t* cjk_font_get(int slot)
{
    if (slot < 0 || slot >= CJK_FONT_COUNT)
        return 0;

    if (!cjk_fonts[slot].index)
        return 0;

    return &cjk_fonts[slot];
}

//-------------------------------------------------------------------
int cjk_glyph_index(const cjk_font_t *f, int cp)
{
    int lo, hi, mid;

    if (!f || !f->index || cp < CJK_CODEPOINT_MIN || cp > 0xFFFF)
        return -1;

    lo = 0;
    hi = (int)f->count - 1;
    while (lo <= hi)
    {
        mid = (lo + hi) / 2;
        if (f->index[mid] == cp)
            return mid;
        if (f->index[mid] < cp)
            lo = mid + 1;
        else
            hi = mid - 1;
    }

    return -1;
}

//-------------------------------------------------------------------
const unsigned char* cjk_glyph_data(const cjk_font_t *f, int idx)
{
    if (!f || !f->glyphs || idx < 0 || (unsigned int)idx >= f->count)
        return 0;

    return f->glyphs + (unsigned int)idx * f->height * f->wbytes;
}

//-------------------------------------------------------------------
int utf8_next(const char **sp)
{
    const unsigned char *s = (const unsigned char*)*sp;
    const unsigned char *s0 = s;
    unsigned char c = *s++;
    int cp, extra, i;

    if (c < 0x80)
    {
        *sp = (const char*)s;
        return c;
    }

    if ((c & 0xE0) == 0xC0)      { cp = c & 0x1F; extra = 1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
    else
    {
        *sp = (const char*)s;            /* bad lead byte: consume it */
        return '?';
    }

    for (i = 0; i < extra; i++)
    {
        unsigned char cc = *s;
        if ((cc & 0xC0) != 0x80)
        {
            *sp = (const char*)(s0 + 1); /* bad sequence: consume lead only */
            return '?';
        }
        cp = (cp << 6) | (cc & 0x3F);
        s++;
    }

    *sp = (const char*)s;
    return cp;
}

//-------------------------------------------------------------------
int utf8_units_range(const char *s, const char *end)
{
    int u = 0;

    while (*s && (!end || s < end) && (*s != '\n'))
    {
        int cp = utf8_next(&s);
        u += (cp >= CJK_CODEPOINT_MIN) ? 2 : 1;
    }

    return u;
}

//-------------------------------------------------------------------
int utf8_units(const char *s)
{
    return utf8_units_range(s, 0);
}

//-------------------------------------------------------------------
int utf8_clip(const char *s, int max_units, int max_bytes)
{
    const char *p = s;
    int u = 0;

    while (*p)
    {
        const char *next = p;
        int cp = utf8_next(&next);
        int w = (cp >= CJK_CODEPOINT_MIN) ? 2 : 1;

        if (u + w > max_units)
            break;
        if ((int)(next - s) > max_bytes)
            break;

        u += w;
        p = next;
    }

    return (int)(p - s);
}

//-------------------------------------------------------------------
int utf8_clip_units(const char *s, int max_units)
{
    return utf8_clip(s, max_units, 0x7FFFFFFF);
}

//-------------------------------------------------------------------
int utf8_fit_units(char *dst, int dst_size, int units)
{
    int u = utf8_units(dst);

    if (u < units)
    {
        utf8_pad_units(dst, dst_size, "", units - u, 0);
        return utf8_units(dst);
    }

    if (u > units)
    {
        dst[utf8_clip_units(dst, units)] = 0;
        return utf8_units(dst);
    }

    return u;
}

//-------------------------------------------------------------------
int utf8_pad_units(char *dst, int dst_size, const char *src, int units, int right_align)
{
    int len = (int)strlen(dst);
    int keep = 0, used = 0;
    const char *p = src;
    int pad, i, room;

    if (units < 0)
        units = 0;
    if (len > dst_size - 1)
        len = dst_size - 1;

    // how much of src fits: unit budget and buffer budget, never splitting a
    // UTF-8 sequence
    while (*p)
    {
        const char *next = p;
        int cp = utf8_next(&next);
        int w = (cp >= CJK_CODEPOINT_MIN) ? 2 : 1;
        int n = (int)(next - p);

        if (used + w > units)
            break;
        if (len + keep + n > dst_size - 1)
            break;

        used += w;
        keep += n;
        p = next;
    }

    pad = units - used;
    if (pad < 0)
        pad = 0;

    if (right_align)
    {
        // padding goes first, but never at the cost of the text itself
        room = (dst_size - 1) - (len + keep);
        if (pad > room)
            pad = room;
        for (i = 0; i < pad; i++)
            dst[len++] = ' ';
    }

    memcpy(dst + len, src, keep);
    len += keep;

    if (!right_align)
    {
        room = (dst_size - 1) - len;
        if (pad > room)
            pad = room;
        for (i = 0; i < pad; i++)
            dst[len++] = ' ';
    }

    dst[len] = 0;
    return len;
}
