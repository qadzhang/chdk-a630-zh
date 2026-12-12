//-------------------------------------------------------------------
// test_cjk.c — host side regression tests for the CJK glyph layer
//
// Covers everything in include/cjk_font.h / lib/font/cjk_font.c that can be
// exercised without a camera:
//   - UTF-8 decoding (incl. malformed input and the progress guarantee)
//   - text units / clipping (the invariant the 8x16 layout math relies on)
//   - CJK1 file loading and header validation
//   - codepoint lookup (binary search) and glyph data bounds
//   - nearest neighbour scaling and LSB-first bit order
//   - the real generated fonts in CHDK/FONTS + the charset they must cover
//
// The drawing loops themselves live in lib/font/rbf_font.c (menu path) and
// core/gui_draw.c (8x16 path) and are only verified by compiling the
// firmware; what both of them share - cjk_glyph_pixel() - is tested here.
//
// Usage: test_cjk <project_root>
//-------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "cjk_font.h"

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK(cond) do { \
    tests_run++; \
    if (!(cond)) { \
        tests_failed++; \
        printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_EQ(a, b) do { \
    long _a = (long)(a), _b = (long)(b); \
    tests_run++; \
    if (_a != _b) { \
        tests_failed++; \
        printf("  FAIL %s:%d  %s == %s  (%ld != %ld)\n", __FILE__, __LINE__, #a, #b, _a, _b); \
    } \
} while (0)

//-------------------------------------------------------------------
// UTF-8 decoding
//-------------------------------------------------------------------
static void test_utf8_decode(void)
{
    const char *s;
    const char *p;

    s = "A";
    CHECK_EQ(utf8_next(&s), 0x41);
    CHECK_EQ(s - "A", 1);

    s = "\xC3\xA9";                       /* e acute, U+00E9 */
    CHECK_EQ(utf8_next(&s), 0xE9);
    CHECK_EQ(s - "\xC3\xA9", 2);

    s = "\xE4\xB8\xAD";                   /* U+4E2D */
    CHECK_EQ(utf8_next(&s), 0x4E2D);
    CHECK_EQ(s - "\xE4\xB8\xAD", 3);

    s = "\xF0\x9F\x98\x80";               /* U+1F600, outside the u16 index */
    CHECK_EQ(utf8_next(&s), 0x1F600);
    CHECK_EQ(s - "\xF0\x9F\x98\x80", 4);

    /* bad lead byte: consumed, decoded as '?' */
    s = "\xFF\x41";
    CHECK_EQ(utf8_next(&s), '?');
    CHECK_EQ(utf8_next(&s), 0x41);

    /* truncated sequence: only the lead byte is consumed, so the caller
       keeps making progress and the following bytes are decoded on their own */
    s = "\xE4\xB8\x41";
    CHECK_EQ(utf8_next(&s), '?');
    CHECK_EQ(utf8_next(&s), '?');
    CHECK_EQ(utf8_next(&s), 0x41);
    CHECK_EQ(*s, 0);

    /* continuation byte on its own is a bad lead byte */
    s = "\x80";
    CHECK_EQ(utf8_next(&s), '?');

    /* progress guarantee: every call advances at least one byte */
    p = "a\xE4\xB8\xAD\xFF\xC3\xA9z\xE4";
    while (*p)
    {
        const char *before = p;
        int cp = utf8_next(&p);
        CHECK(p > before);
        CHECK(cp >= 0);
    }
}

//-------------------------------------------------------------------
// text units and clipping
//-------------------------------------------------------------------
static void test_units_and_clip(void)
{
    CHECK_EQ(utf8_units(""), 0);
    CHECK_EQ(utf8_units("abc"), 3);
    CHECK_EQ(utf8_units("\xE4\xB8\xAD\xE6\x96\x87"), 4);          /* two CJK = 4 units */
    CHECK_EQ(utf8_units("a\xE4\xB8\xAD" "b"), 4);                 /* 1 + 2 + 1 */
    CHECK_EQ(utf8_units("ab\ncd"), 2);                            /* first line only */
    CHECK_EQ(utf8_units("\xFF\xFE"), 2);                          /* invalid bytes = 1 unit each */

    /* range variant: stop at an explicit end pointer */
    {
        const char *s = "a\xE4\xB8\xAD" "b";                      /* 1 + 3 + 1 bytes */
        CHECK_EQ(utf8_units_range(s, s + 1), 1);
        CHECK_EQ(utf8_units_range(s, s + 4), 3);
        CHECK_EQ(utf8_units_range(s, s + 5), 4);
        CHECK_EQ(utf8_units_range(s, 0), 4);
    }

    /* the invariant the 8x16 layout math depends on */
    {
        const char *s = "Menu \xE4\xB8\xAD\xE6\x96\x87 12";
        const char *p = s;
        int sum = 0;
        while (*p)
        {
            int cp = utf8_next(&p);
            sum += (cp >= CJK_CODEPOINT_MIN) ? 2 : 1;
        }
        CHECK_EQ(sum, utf8_units(s));
    }

    /* clipping never splits a sequence and never exceeds max_units */
    CHECK_EQ(utf8_clip_units("abc", 10), 3);
    CHECK_EQ(utf8_clip_units("abc", 3), 3);
    CHECK_EQ(utf8_clip_units("abc", 2), 2);
    CHECK_EQ(utf8_clip_units("abc", 0), 0);
    CHECK_EQ(utf8_clip_units("\xE4\xB8\xAD\xE6\x96\x87", 4), 6);   /* both glyphs fit exactly */
    CHECK_EQ(utf8_clip_units("\xE4\xB8\xAD\xE6\x96\x87", 3), 3);   /* second glyph needs 2 more */
    CHECK_EQ(utf8_clip_units("\xE4\xB8\xAD\xE6\x96\x87", 2), 3);
    CHECK_EQ(utf8_clip_units("\xE4\xB8\xAD\xE6\x96\x87", 1), 0);   /* a CJK glyph never half fits */
    CHECK_EQ(utf8_clip_units("a\xE4\xB8\xAD" "b", 3), 4);          /* 'a' + one CJK */

    {
        const char *samples[] = {
            "abc", "a\xE4\xB8\xAD" "b", "\xE4\xB8\xAD\xE6\x96\x87\xE4\xB8\xAD",
            "x\xFF\xE4\xB8", "\xE4\xB8\xAD" "12345678", NULL
        };
        int i, max_units;

        for (i = 0; samples[i]; i++)
        {
            for (max_units = 0; max_units <= 12; max_units++)
            {
                const char *s = samples[i];
                int off = utf8_clip_units(s, max_units);
                const char *p = s;
                int units = 0;
                int end = off;

                CHECK(off >= 0 && off <= (int)strlen(s));

                /* decode the kept prefix: must be valid and within budget */
                while (p - s < end)
                {
                    const char *before = p;
                    int cp = utf8_next(&p);
                    CHECK(p > before);
                    CHECK(p - s <= end);
                    units += (cp >= CJK_CODEPOINT_MIN) ? 2 : 1;
                }
                CHECK_EQ(p - s, end);
                CHECK(units <= max_units);

                /* and one more character would have exceeded it */
                if (s[end])
                {
                    const char *q = s + end;
                    int cp = utf8_next(&q);
                    int w = (cp >= CJK_CODEPOINT_MIN) ? 2 : 1;
                    CHECK(units + w > max_units);
                }
            }
        }
    }
}

//-------------------------------------------------------------------
// unit aware padding (replaces printf("%-Ns") / "%Ns" on translated text)
//-------------------------------------------------------------------
static void test_pad_units(void)
{
    char b[64];
    char small[8];

    /* left align */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "abc", 5, 0);
    CHECK_EQ(strcmp(b, "abc  "), 0);
    CHECK_EQ(utf8_units(b), 5);

    /* right align */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "abc", 5, 1);
    CHECK_EQ(strcmp(b, "  abc"), 0);

    /* exact fit, no padding */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "abcde", 5, 0);
    CHECK_EQ(strcmp(b, "abcde"), 0);

    /* a CJK glyph is two units */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "\xE4\xB8\xAD", 6, 0);
    CHECK_EQ(utf8_units(b), 6);
    CHECK_EQ(strlen(b), 3 + 4);

    /* wider than the field: clipped on a character boundary, then padded so
       the field is exactly 'units' wide (printf "%-Ns" semantics) */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "\xE4\xB8\xAD\xE6\x96\x87", 3, 0);
    CHECK_EQ(strlen(b), 4);          /* one glyph (3 bytes) + one space */
    CHECK_EQ(utf8_units(b), 3);

    /* appending keeps what is already there */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "ab", 3, 0);
    utf8_pad_units(b, sizeof(b), "cd", 3, 1);
    CHECK_EQ(strcmp(b, "ab  cd"), 0);

    /* tight buffer: no overflow and no split sequence */
    small[0] = 0;
    utf8_pad_units(small, sizeof(small), "\xE4\xB8\xAD\xE6\x96\x87\xE4\xB8\xAD", 20, 0);
    CHECK(strlen(small) < sizeof(small));
    {
        const char *q = small;
        int n = 0;
        while (*q)
        {
            const char *before = q;
            int cp = utf8_next(&q);
            CHECK(q > before);
            CHECK(cp >= CJK_CODEPOINT_MIN || cp < 0x80);
            n++;
        }
        CHECK(n >= 1);
    }

    /* zero width field keeps nothing */
    b[0] = 0;
    utf8_pad_units(b, sizeof(b), "abc", 0, 0);
    CHECK_EQ(strlen(b), 0);
}

//-------------------------------------------------------------------
// byte budget clipping and pad/limit to an exact unit width
//-------------------------------------------------------------------
static void test_fit_and_clip_bytes(void)
{
    char b[32];

    /* byte budget: never split a sequence */
    CHECK_EQ(utf8_clip("\xE4\xB8\xAD\xE6\x96\x87", 10, 4), 3);
    CHECK_EQ(utf8_clip("\xE4\xB8\xAD\xE6\x96\x87", 10, 3), 3);
    CHECK_EQ(utf8_clip("\xE4\xB8\xAD\xE6\x96\x87", 10, 2), 0);
    CHECK_EQ(utf8_clip("abc", 10, 2), 2);
    CHECK_EQ(utf8_clip("abc", 2, 10), 2);
    CHECK_EQ(utf8_clip("abc", 10, 10), 3);
    CHECK_EQ(utf8_clip("abc", 0, 10), 0);

    /* fit: pad short, clip long, keep exact */
    strcpy(b, "abc");
    CHECK_EQ(utf8_fit_units(b, sizeof(b), 6), 6);
    CHECK_EQ(strcmp(b, "abc   "), 0);

    strcpy(b, "abcdefgh");
    CHECK_EQ(utf8_fit_units(b, sizeof(b), 3), 3);
    CHECK_EQ(strcmp(b, "abc"), 0);

    strcpy(b, "\xE4\xB8\xAD\xE6\x96\x87");          /* 4 units */
    CHECK_EQ(utf8_fit_units(b, sizeof(b), 3), 2);   /* one glyph kept, no split */
    CHECK_EQ(strlen(b), 3);
    CHECK_EQ(utf8_fit_units(b, sizeof(b), 6), 6);
    CHECK_EQ(utf8_units(b), 6);

    strcpy(b, "abcd");
    CHECK_EQ(utf8_fit_units(b, sizeof(b), 4), 4);
    CHECK_EQ(strcmp(b, "abcd"), 0);
}

//-------------------------------------------------------------------
// scaling and bit order, using a synthetic font
//-------------------------------------------------------------------
static unsigned short syn_index[3] = { 0x3002, 0x4E00, 0x4E2D };
static unsigned char  syn_glyphs[3 * 16 * 2];      /* height 16, wbytes 2 */
static cjk_font_t    syn_font = { 16, 2, 3, syn_index, syn_glyphs };

static void syn_init(void)
{
    memset(syn_glyphs, 0, sizeof(syn_glyphs));
    /* glyph 2 (U+4E2D): single pixel at (4,2) -> row 2, byte 0, bit 4 */
    syn_glyphs[2 * 16 * 2 + 2 * 2 + 0] = 0x10;
    /* glyph 0 (U+3002): pixels at (0,15) and (15,0) -> LSB first / MSB last */
    syn_glyphs[0 * 16 * 2 + 15 * 2 + 0] = 0x01;
    syn_glyphs[0 * 16 * 2 + 0 * 2 + 1] = 0x80;
}

static void test_lookup_and_scaling(void)
{
    const unsigned char *g;

    syn_init();

    /* binary search */
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x3002), 0);
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x4E00), 1);
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x4E2D), 2);
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x4E01), -1);     /* between entries */
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x2000), -1);     /* below first */
    CHECK_EQ(cjk_glyph_index(&syn_font, 0xFFFD), -1);     /* above last */
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x41), -1);       /* below CJK_CODEPOINT_MIN */
    CHECK_EQ(cjk_glyph_index(&syn_font, 0x1F600), -1);    /* above the u16 index */
    CHECK_EQ(cjk_glyph_index(0, 0x4E2D), -1);

    /* glyph data bounds */
    CHECK(cjk_glyph_data(0, 0) == 0);
    CHECK(cjk_glyph_data(&syn_font, -1) == 0);
    CHECK(cjk_glyph_data(&syn_font, 3) == 0);
    g = cjk_glyph_data(&syn_font, 2);
    CHECK(g == syn_glyphs + 2 * 16 * 2);
    CHECK(cjk_glyph_data(&syn_font, 0) == syn_glyphs);

    /* identity: 16x16 glyph into a 16x16 cell */
    g = cjk_glyph_data(&syn_font, 2);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 4, 2, 16, 16), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 3, 2, 16, 16), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 4, 1, 16, 16), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 5, 2, 16, 16), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 4, 3, 16, 16), 0);

    /* LSB first: bit 0 of a row byte is the leftmost pixel, bit 15 the rightmost */
    g = cjk_glyph_data(&syn_font, 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 0, 15, 16, 16), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 1, 15, 16, 16), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 15, 0, 16, 16), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 14, 0, 16, 16), 0);

    /* 2x upscale: each source pixel becomes a 2x2 block */
    g = cjk_glyph_data(&syn_font, 2);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 8, 4, 32, 32), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 9, 5, 32, 32), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 7, 4, 32, 32), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 8, 3, 32, 32), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 10, 4, 32, 32), 0);

    /* 2x downscale: samples source (2dx, 2dy) */
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 2, 1, 8, 8), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 1, 1, 8, 8), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 2, 0, 8, 8), 0);

    /* non square cell (the OSD path scales X and Y independently) */
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 4, 1, 16, 8), 1);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 4, 0, 16, 8), 0);
    CHECK_EQ(cjk_glyph_pixel(&syn_font, g, 8, 2, 32, 16), 1);
}

//-------------------------------------------------------------------
// CJK1 file loading
//-------------------------------------------------------------------
typedef struct __attribute__((packed)) {
    unsigned int    magic;
    unsigned short  height;
    unsigned short  wbytes;
    unsigned int    count;
    unsigned int    index_off;
    unsigned int    glyphs_off;
} test_hdr_t;

#define TEST_MAGIC 0x314B4A43

static unsigned char *build_blob(unsigned int magic, unsigned short height, unsigned short wbytes,
                                 const unsigned short *cps, unsigned int count,
                                 const unsigned char *glyphs, size_t *out_len,
                                 unsigned int index_off_ov, unsigned int glyphs_off_ov)
{
    size_t idx_size = (size_t)count * 2;
    size_t glyph_size = (size_t)count * height * wbytes;
    size_t total = 20 + idx_size + glyph_size;
    unsigned char *blob = (unsigned char*)calloc(1, total ? total : 1);
    test_hdr_t h;
    unsigned int i;

    h.magic = magic;
    h.height = height;
    h.wbytes = wbytes;
    h.count = count;
    h.index_off = index_off_ov ? index_off_ov : 20;
    h.glyphs_off = glyphs_off_ov ? glyphs_off_ov : (unsigned int)(20 + idx_size);

    memcpy(blob, &h, sizeof(h));
    for (i = 0; i < count; i++)
    {
        blob[20 + i * 2]     = (unsigned char)(cps[i] & 0xFF);
        blob[20 + i * 2 + 1] = (unsigned char)(cps[i] >> 8);
    }
    if (glyphs)
        memcpy(blob + 20 + idx_size, glyphs, glyph_size);

    *out_len = total;
    return blob;
}

static int write_file(const char *path, const unsigned char *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    size_t n;
    if (!f)
        return 0;
    n = fwrite(data, 1, len, f);
    fclose(f);
    return n == len;
}

static char tmp_root[256];

static int make_card_tree(void)
{
    char path[300];

    snprintf(tmp_root, sizeof(tmp_root), "/tmp/cjk_test_XXXXXX");
    if (!mkdtemp(tmp_root))
        return 0;
    snprintf(path, sizeof(path), "%s/A", tmp_root);
    if (mkdir(path, 0755) != 0)
        return 0;
    snprintf(path, sizeof(path), "%s/A/CHDK", tmp_root);
    if (mkdir(path, 0755) != 0)
        return 0;
    snprintf(path, sizeof(path), "%s/A/CHDK/FONTS", tmp_root);
    if (mkdir(path, 0755) != 0)
        return 0;
    if (chdir(tmp_root) != 0)
        return 0;
    return 1;
}

static void drop_card_tree(void)
{
    char cmd[400];
    if (tmp_root[0])
    {
        snprintf(cmd, sizeof(cmd), "rm -rf '%s'", tmp_root);
        if (system(cmd) != 0)
            printf("  (warning: could not clean %s)\n", tmp_root);
        tmp_root[0] = 0;
    }
}

static const unsigned short ok_cps[3] = { 0x3002, 0x4E00, 0x4E2D };

// The loader uses the camera paths "A/CHDK/FONTS/...".  On the host there is
// no "A/" prefix, so give it one: a temp dir with A -> project root.
static int make_card_link(const char *project_root)
{
    char path[300];

    snprintf(tmp_root, sizeof(tmp_root), "/tmp/cjk_real_XXXXXX");
    if (!mkdtemp(tmp_root))
        return 0;
    snprintf(path, sizeof(path), "%s/A", tmp_root);
    if (symlink(project_root, path) != 0)
        return 0;
    if (chdir(tmp_root) != 0)
        return 0;
    return 1;
}

static void case_load_ok(void)
{
    unsigned char glyphs[3 * 16 * 2];
    unsigned char *blob;
    size_t len;
    const cjk_font_t *f;
    unsigned int i;

    CHECK(make_card_tree());
    for (i = 0; i < sizeof(glyphs); i++)
        glyphs[i] = (unsigned char)(i * 7 + 1);

    blob = build_blob(TEST_MAGIC, 16, 2, ok_cps, 3, glyphs, &len, 0, 0);
    CHECK(write_file("A/CHDK/FONTS/CJK.RBF", blob, len));
    free(blob);

    /* second slot, different geometry */
    blob = build_blob(TEST_MAGIC, 24, 3, ok_cps, 3, NULL, &len, 0, 0);
    CHECK(write_file("A/CHDK/FONTS/CJK16.RBF", blob, len));
    free(blob);

    cjk_font_init();

    f = cjk_font_get(CJK_FONT_MENU);
    CHECK(f != 0);
    if (f)
    {
        CHECK_EQ(f->height, 16);
        CHECK_EQ(f->wbytes, 2);
        CHECK_EQ(f->count, 3);
        CHECK_EQ(cjk_glyph_index(f, 0x4E00), 1);
        CHECK_EQ(cjk_glyph_index(f, 0x4E2D), 2);
        CHECK_EQ(cjk_glyph_index(f, 0x4E01), -1);
        CHECK(memcmp(cjk_glyph_data(f, 1), glyphs + 1 * 16 * 2, 16 * 2) == 0);
    }

    f = cjk_font_get(CJK_FONT_OSD);
    CHECK(f != 0);
    if (f)
    {
        CHECK_EQ(f->height, 24);
        CHECK_EQ(f->wbytes, 3);
        CHECK_EQ(f->count, 3);
    }

    /* out of range slots */
    CHECK(cjk_font_get(-1) == 0);
    CHECK(cjk_font_get(CJK_FONT_COUNT) == 0);

    /* calling init again must not reload or corrupt anything */
    cjk_font_init();
    f = cjk_font_get(CJK_FONT_MENU);
    CHECK(f != 0);
    if (f)
        CHECK_EQ(f->count, 3);

    drop_card_tree();
}

static void case_load_reject(const char *what, unsigned int magic, unsigned short height,
                             unsigned short wbytes, const unsigned short *cps, unsigned int count,
                             unsigned int index_off_ov, unsigned int glyphs_off_ov,
                             long truncate_to, int write_file_at_all)
{
    unsigned char *blob;
    size_t len;
    const cjk_font_t *f;

    CHECK(make_card_tree());

    if (write_file_at_all)
    {
        blob = build_blob(magic, height, wbytes, cps, count, NULL, &len, index_off_ov, glyphs_off_ov);
        if (truncate_to >= 0 && (size_t)truncate_to < len)
            len = (size_t)truncate_to;
        CHECK(write_file("A/CHDK/FONTS/CJK.RBF", blob, len));
        free(blob);
    }

    cjk_font_init();
    f = cjk_font_get(CJK_FONT_MENU);
    if (f)
    {
        tests_failed++;
        printf("  FAIL loader accepted a bad font (%s)\n", what);
    }
    tests_run++;
    CHECK(cjk_font_get(CJK_FONT_OSD) == 0);   /* second slot absent as well */

    drop_card_tree();
}

static void case_bad_magic(void)      { case_load_reject("bad magic", 0x12345678, 16, 2, ok_cps, 3, 0, 0, -1, 1); }
static void case_zero_height(void)    { case_load_reject("height 0", TEST_MAGIC, 0, 2, ok_cps, 3, 0, 0, -1, 1); }
static void case_big_height(void)     { case_load_reject("height 65", TEST_MAGIC, 65, 2, ok_cps, 3, 0, 0, -1, 1); }
static void case_zero_wbytes(void)    { case_load_reject("wbytes 0", TEST_MAGIC, 16, 0, ok_cps, 3, 0, 0, -1, 1); }
static void case_big_wbytes(void)     { case_load_reject("wbytes 9", TEST_MAGIC, 16, 9, ok_cps, 3, 0, 0, -1, 1); }
static void case_zero_count(void)     { case_load_reject("count 0", TEST_MAGIC, 16, 2, ok_cps, 0, 0, 0, -1, 1); }
static void case_index_past_eof(void) { case_load_reject("index past EOF", TEST_MAGIC, 16, 2, ok_cps, 3, 0x7FFF0000, 0, -1, 1); }
static void case_glyph_past_eof(void) { case_load_reject("glyphs past EOF", TEST_MAGIC, 16, 2, ok_cps, 3, 0, 0x7FFF0000, -1, 1); }
static void case_trunc_header(void)   { case_load_reject("truncated header", TEST_MAGIC, 16, 2, ok_cps, 3, 0, 0, 10, 1); }
static void case_trunc_body(void)     { case_load_reject("truncated body", TEST_MAGIC, 16, 2, ok_cps, 3, 0, 0, 24, 1); }
static void case_missing_file(void)   { case_load_reject("missing file", TEST_MAGIC, 16, 2, ok_cps, 3, 0, 0, -1, 0); }

static void case_descending_index(void)
{
    static const unsigned short desc[3] = { 0x4E2D, 0x4E00, 0x3002 };
    case_load_reject("descending index", TEST_MAGIC, 16, 2, desc, 3, 0, 0, -1, 1);
}

//-------------------------------------------------------------------
// the real generated fonts, closed loop with zh/charset.txt
//-------------------------------------------------------------------
static void case_real_fonts(const char *project_root)
{
    const cjk_font_t *menu, *osd;
    char path[512];
    FILE *f;
    char charset[4096];
    size_t n;
    const char *p;
    unsigned int i;
    int covered = 0;

    CHECK(make_card_link(project_root));
    cjk_font_init();

    menu = cjk_font_get(CJK_FONT_MENU);
    osd = cjk_font_get(CJK_FONT_OSD);
    CHECK(menu != 0);
    CHECK(osd != 0);
    if (!menu || !osd)
    {
        drop_card_tree();
        return;
    }

    CHECK_EQ(menu->height, 24);
    CHECK_EQ(menu->wbytes, 3);
    CHECK_EQ(osd->height, 16);
    CHECK_EQ(osd->wbytes, 2);
    CHECK(menu->count > 0);
    CHECK_EQ(menu->count, osd->count);

    /* index must be strictly ascending and every glyph must have ink */
    for (i = 1; i < menu->count; i++)
        CHECK(menu->index[i-1] < menu->index[i]);
    for (i = 0; i < menu->count; i++)
    {
        const unsigned char *g = cjk_glyph_data(menu, i);
        int bits = 0, k;
        CHECK(g != 0);
        if (!g)
            continue;
        for (k = 0; k < (int)(menu->height * menu->wbytes); k++)
            bits += (g[k] != 0);
        CHECK(bits > 0);                 /* no blank glyph */
    }

    /* every codepoint the generator recorded must be in both fonts */
    snprintf(path, sizeof(path), "%s/zh/charset.txt", project_root);
    f = fopen(path, "rb");
    if (!f)
    {
        printf("  (skip: %s not found - run zh/gen_cjk_font.py first)\n", path);
        drop_card_tree();
        return;
    }
    n = fread(charset, 1, sizeof(charset) - 1, f);
    fclose(f);
    charset[n] = 0;

    p = charset;
    while (*p)
    {
        int cp = utf8_next(&p);
        if (cp >= CJK_CODEPOINT_MIN)
        {
            CHECK(cjk_glyph_index(menu, cp) >= 0);
            CHECK(cjk_glyph_index(osd, cp) >= 0);
            covered++;
        }
    }
    CHECK_EQ(covered, (int)menu->count);

    drop_card_tree();
}

//-------------------------------------------------------------------
// harness
//-------------------------------------------------------------------
typedef void (*case_fn)(void);

static void run_forked(const char *name, case_fn fn)
{
    int fds[2];
    pid_t pid;
    int status = 0;
    int counts[2] = { 0, 0 };

    if (pipe(fds) != 0)
    {
        tests_run++;
        tests_failed++;
        printf("  FAIL pipe() for %s\n", name);
        return;
    }

    pid = fork();
    if (pid == 0)
    {
        close(fds[0]);
        tests_run = 0;
        tests_failed = 0;
        fn();
        {
            int out[2];
            out[0] = tests_run;
            out[1] = tests_failed;
            if (write(fds[1], out, sizeof(out)) != (ssize_t)sizeof(out))
                _exit(2);
        }
        close(fds[1]);
        _exit(0);
    }

    close(fds[1]);
    if (read(fds[0], counts, sizeof(counts)) != (ssize_t)sizeof(counts))
    {
        counts[0] = 1;
        counts[1] = 1;
    }
    close(fds[0]);
    waitpid(pid, &status, 0);

    tests_run += counts[0];
    tests_failed += counts[1];
    printf("[%-18s] %3d checks, %d failed\n", name, counts[0], counts[1]);
}

static const char *g_project_root = ".";

static void case_real_fonts_wrapper(void) { case_real_fonts(g_project_root); }

int main(int argc, char **argv)
{
    if (argc > 1)
        g_project_root = argv[1];

    printf("== decode / units / clip / pad ==\n");
    test_utf8_decode();
    test_units_and_clip();
    test_pad_units();
    test_fit_and_clip_bytes();

    printf("== lookup / scaling ==\n");
    test_lookup_and_scaling();

    printf("== loader ==\n");
    run_forked("load ok", case_load_ok);
    run_forked("bad magic", case_bad_magic);
    run_forked("height 0", case_zero_height);
    run_forked("height 65", case_big_height);
    run_forked("wbytes 0", case_zero_wbytes);
    run_forked("wbytes 9", case_big_wbytes);
    run_forked("count 0", case_zero_count);
    run_forked("index past EOF", case_index_past_eof);
    run_forked("glyphs past EOF", case_glyph_past_eof);
    run_forked("truncated header", case_trunc_header);
    run_forked("truncated body", case_trunc_body);
    run_forked("missing file", case_missing_file);
    run_forked("descending index", case_descending_index);

    printf("== real fonts ==\n");
    run_forked("real fonts", case_real_fonts_wrapper);

    printf("\n%d/%d PASS\n", tests_run - tests_failed, tests_run);
    return tests_failed ? 1 : 0;
}
