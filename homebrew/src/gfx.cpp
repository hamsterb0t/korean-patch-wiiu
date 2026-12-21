#include "gfx.h"
#include "ttf.h"

/* layout units: the GamePad's 854x480; the TV shows the same, bigger */
static const float WIDTH = 854, HEIGHT = 480, LEFT = 30, TOP = 10, PITCH = 25.5f, SIZE = 23, TITLE_SIZE = 26;
static const uint32_t BG = 0x15213AFF, BAND = 0x1F3157FF, SELECT = 0x2F4F8CFF, BAR_BG = 0x2B3C5FFF, BAR = 0x4FB3FFFF, WHITE = 0xFFFFFFFF;
static const uint32_t COLOUR[] = {0xE6ECF7FF, WHITE, 0x93A5C6FF, 0x7FE39AFF, 0xFFD25AFF, 0xFF8A80FF, 0xB9D4FFFF, WHITE};

static Ttf g_kr, g_std;
static Text g_text;

int gfx_fonts(const void *kr, uint32_t kr_size, const void *std, uint32_t std_size)
{
    g_text.fonts.clear();
    if (kr && g_kr.open(kr, kr_size)) g_text.fonts.push_back(&g_kr);
    if (std && g_std.open(std, std_size)) g_text.fonts.push_back(&g_std);
    return !g_text.fonts.empty() && g_text.width(20, "\xed\x95\x9c") > 0 && g_text.fonts[0]->glyph(0xD55C) != 0;
}

int gfx_missing(void) { return g_text.missing; }

static void draw_row(uint32_t *px, int w, int h, int pitch, const ui_screen *s, int r, uint64_t now)
{
    const float k = w / WIDTH;
    /* every row draws into its own strip of the picture, so a row can be replaced alone */
    const int y0 = r == 0 ? 0 : (int)((TOP + r * PITCH) * k), y1 = r == UI_ROWS - 1 ? h : (int)((TOP + (r + 1) * PITCH) * k);
    const float y = (TOP + r * PITCH) - y0 / k + 1;
    const int style = s->style[r] < sizeof COLOUR / sizeof *COLOUR ? s->style[r] : 0;
    const uint32_t bg = r < 2 || r >= UI_ROWS - 2 ? BAND : BG;
    static Canvas c;
    c.px = px + y0 * pitch; c.w = w; c.h = y1 - y0; c.pitch = pitch; c.k = k;
    for (int j = 0; j < c.h; j++) for (int i = 0; i < w; i++) c.px[j * pitch + i] = bg;
    if (style == TS_SELECTED) c.box(LEFT - 10, y - 1, WIDTH - 2 * LEFT + 20, PITCH, SELECT, 6);
    if (r > 0 && r == s->bar_row) {
        const float bw = WIDTH - 2 * LEFT, f = s->bar_max ? (float)s->bar_value / s->bar_max : 0;
        c.box(LEFT, y + 4, bw, 16, BAR_BG, 8);
        if (f > 0) c.box(LEFT, y + 4, f * bw < 16 ? 16 : f * bw, 16, BAR, 8);
        return;
    }
    float x = LEFT;
    if (r > 0 && r == s->busy_row) {                /* five dots, the bright one walks */
        const float at = (float)(now / 8 % 100) / 20;
        for (int i = 0; i < 5; i++) {
            float d = fabsf(at - i);
            if (d > 2.5f) d = 5 - d;
            c.box(LEFT + i * 18, y + 7, 11, 11, Canvas::mix(WHITE, BAR_BG, d > 2 ? 1 : d / 2), 5.5f);
        }
        x += 106;
    }
    /* columns */
    static const float TAB[] = {130, 360};
    char part[UI_LINE];
    const char *p = s->line[r];
    for (int col = 0; *p || col == 0; col++) {
        const char *e = strchr(p, '\t');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        memcpy(part, p, n);
        part[n] = 0;
        const float next = e && col < 2 ? LEFT + TAB[col] : WIDTH - LEFT;
        g_text.draw(&c, x, y, style == TS_TITLE ? TITLE_SIZE : SIZE, COLOUR[style], part, next - x - (e ? 10 : 0));
        if (!e) break;
        p = e + 1;
        x = next;
    }
}

void gfx_draw(uint32_t *px, int w, int h, int pitch, const ui_screen *s, const ui_screen *prev, uint64_t now)
{
    if (g_text.fonts.empty()) return;
    for (int r = 0; r < UI_ROWS; r++)
        if (!prev || strcmp(s->line[r], prev->line[r]) || s->style[r] != prev->style[r] || (r && r == s->busy_row) ||
            (r == s->bar_row) != (r == prev->bar_row) || (r == s->busy_row) != (r == prev->busy_row) ||
            (r && r == s->bar_row && (s->bar_value != prev->bar_value || s->bar_max != prev->bar_max)))
            draw_row(px, w, h, pitch, s, r, now);
}
