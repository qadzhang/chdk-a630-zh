#ifndef CJK_FONT_H
#define CJK_FONT_H

//-------------------------------------------------------------------
// CJK glyph font support (Chinese / Japanese / Korean)
//
// The stock RBF fonts and the built in 8x16 font only cover single byte
// charsets, so text in those fonts is drawn one byte per glyph.  CJK text
// is stored as UTF-8; codepoints >= CJK_CODEPOINT_MIN are looked up in a
// shared glyph table loaded from the SD card and drawn on top of the
// current font - colors come from the caller, the size comes from the font
// file, scaled (nearest neighbour) into the target cell.
//
// File layout ("CJK1", little endian):
//   u32 magic       'C','J','K','1' packed LE = 0x314B4A43
//   u16 height      glyph cell height in pixels
//   u16 wbytes      bytes per glyph row
//   u32 count       number of glyphs
//   u32 index_off   file offset of the index table (count * u16, ascending)
//   u32 glyphs_off  file offset of the glyph bitmaps (count * height * wbytes)
//   index table and glyph data follow; pixel bit order: LSB first
//
// Note: used in modules and platform independent code.
// Do not add platform dependent stuff in here.
//-------------------------------------------------------------------

#define CJK_CODEPOINT_MIN   0x2000   /* below this the base fonts are used */

// Font slots - the file names are fixed, they are not user selectable
#define CJK_FONT_MENU       0        /* A/CHDK/FONTS/CJK.RBF   - menu / RBF path   */
#define CJK_FONT_OSD        1        /* A/CHDK/FONTS/CJK16.RBF - 8x16 (OSD, dialogs) */
#define CJK_FONT_COUNT      2

typedef struct {
    unsigned short   height;   // glyph cell height in pixels
    unsigned short   wbytes;   // bytes per glyph row
    unsigned int     count;    // number of glyphs
    unsigned short  *index;    // count codepoints, ascending
    unsigned char   *glyphs;   // count * height * wbytes
} cjk_font_t;

// Load any font slot that is not loaded yet. Safe to call more than once;
// a slot whose file is missing is simply retried on the next call.
extern void cjk_font_init(void);

// Returns the font for 'slot', or 0 if it is not available.
extern const cjk_font_t* cjk_font_get(int slot);

// Binary search of the codepoint table; returns glyph index or -1.
extern int cjk_glyph_index(const cjk_font_t *f, int cp);

// Base pointer of the bitmap of glyph 'idx' (0 if not available).
extern const unsigned char* cjk_glyph_data(const cjk_font_t *f, int idx);

// Decode the next UTF-8 codepoint from *sp, advancing the pointer.
// Invalid sequences decode as '?' but always consume at least the lead
// byte, so callers walking a string always make progress.
extern int utf8_next(const char **sp);

// Text units of the first line (up to '\n' or NUL): 1 per ASCII / Latin
// codepoint, 2 per CJK codepoint.  Layout code in the 8x16 path works in
// these units (1 unit == FONT_WIDTH pixels), so a CJK glyph occupies two
// character cells without changing any of the existing layout math.
extern int utf8_units(const char *s);
extern int utf8_units_range(const char *s, const char *end);

// Byte offset at which to cut 's' so that at most max_units units remain,
// never splitting a UTF-8 sequence.
extern int utf8_clip_units(const char *s, int max_units);

// Same, with an additional byte budget (used to append into a fixed buffer).
extern int utf8_clip(const char *s, int max_units, int max_bytes);

// Pad 'dst' with spaces, or clip it on a character boundary, so that it
// occupies exactly 'units' text units.  Replaces the pad/limit patterns
// built on sprintf("%12s", "") + osd_buf[12] = 0, which count bytes.
extern int utf8_fit_units(char *dst, int dst_size, int units);

// Append 'src' to the NUL terminated buffer 'dst' (dst_size bytes), padded
// with spaces so the appended text occupies exactly 'units' text units.
// Text wider than 'units' is clipped on a character boundary.  Used where
// the original code padded with printf("%-Ns") / "%Ns", which counts bytes
// and misaligns (and can split) UTF-8.  Returns the new length of 'dst'.
extern int utf8_pad_units(char *dst, int dst_size, const char *src, int units, int right_align);

// Sample one pixel of glyph 'g' (from cjk_glyph_data) scaled into a
// tw x th cell, nearest neighbour.  Returns 1 if the pixel is set.
static inline int cjk_glyph_pixel(const cjk_font_t *f, const unsigned char *g, int dx, int dy, int tw, int th)
{
    int sx = (dx * (int)f->wbytes * 8) / tw;
    int sy = (dy * (int)f->height) / th;
    return (g[(unsigned int)sy * f->wbytes + (sx >> 3)] >> (sx & 7)) & 1;
}

//-------------------------------------------------------------------
#endif
