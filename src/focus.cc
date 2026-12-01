// focus.cc - the Focus interface of the console (focus.h; the design and its prototype are in
// notes/ui). The console's lines are read as entries (an input line and its output lines); the
// edit line is drawn large and centered, entries are stacked above it, the last result is shown
// large right after an evaluation. Cursor moves into the history select an entry (its input or
// its result). All text is drawn with ui_math (STIX Two, 4 shades) and ui_font (Atkinson).
#include <string.h>
#include <stdlib.h>
#ifdef TICE
#include <time.h>              // clock (before console.h: giac's first.h defines a clock macro)
#endif
#include "console.h"           // Line[], Last_Line, Cursor, menus; maps std to ustl
#include "focus.h"
#include "ui_gfx.h"
#include "ui_font.h"
#include "ui_fontdata.h"
#include "ui_math.h"
#ifdef TICE
#include <sys/power.h>
#include <sys/lcd.h>             // (KhiCAS + Flow's thumbnails: the palette)
#include <sys/rtc.h>
#endif

extern "C" int os_get_angle_unit();
extern "C" int os_key_flags();      // k_csdk.c: 1 2nd, 2 alpha, 4 alpha lock, 8 lowercase
bool console_edit2d();              // console.cc: the edit line is math (not Python)
extern "C" bool console_python_mode(); // main.cc: Python syntax (KhiCAS build's status bar)
int console_selection(int * a, int * b); // console.cc: KhiCAS + Flow's selected part of the edit line
int console_caret();                // console.cc: caret index in the edit line, -1 if in the history
extern const char * console_form_name; // main.cc: the form F4 last gave (console_form_of)
bool console_form_check(const char * s); // main.cc: s shows the check of an antiderivative (no + C)
bool console_form_of(const char * s);
const char * console_form_steps(const char * s); // main.cc: F4's form on line s has steps: their input
extern const char * console_approx_for; // main.cc: the decimal value of that printed result
extern bool answer_simplify_on;     // answer.cc: Simplify answers (mode) is on, as last read
const char * console_approx();
int console_answer_row(const char ** lab, signed char * idx); // console.cc: the answer's likeliest actions (the row under it)

// what a result line shows: giac prints the lists of solve as list[a,b], shown [a,b]
#ifdef FLOWCE_KHICAS
static const char * shown(const char * s) { return s; } // (KhiCAS shows giac's print: list[...])
#else
static const char * shown(const char * s) { return s && !strncmp(s, "list[", 5) ? s + 4 : s; }
#endif
const char * console_fkey_label(int layer, int k); // console.cc: F-key label (layer 0, 2nd, alpha)

// timing probe for tools/emu (sampled with peek): the step of the drawing in progress, 0 when done
extern "C" { volatile unsigned char focus_phase; }
static int theme_i; // the theme, of ui_themes (more > Themes: focus_set_theme)
bool focus_hist2d = true; // (KhiCAS's Config: off, inputs and results are text lines)
static int matrix_grid(const char * r, int top, int maxh, int maxw, int lv0, int right, int draw);
#ifdef FLOWCE_KHICAS
static int wrap_h(const char * s);
static int wrap_draw(const char * s, int top, int right, int ink, int bg);
#endif
#ifdef FLOWCE_KHICAS
enum { TOP_KH = 1, GT = 13, NMSG = 6 }; // KhiCAS + Flow: results as giac prints them (no "+ C"); GT: the edit line's text row; NMSG: notes shown
#else
enum { TOP_KH = 0, GT = 0, NMSG = 2 };
#endif
#ifdef FLOWCE_KHICAS
#define HIST2D focus_hist2d
#else
#define HIST2D 1
#endif
#ifdef FLOWCE_KHICAS
bool focus_line1d() { return !focus_hist2d; }
#endif

#ifdef FLOWCE_TILOOK
// the TI-84 look: the OS's status bar (30 rows), quiet F-key labels (13); one text size, the large
// font (MathPrint's scripts and fractions: the small one); the history from TOP rows under the bar
enum { SB = 30, MB = 13, ST = SB, SBOT = UI_H - MB, SH = SBOT - ST, PEEK = 30, MAXE = 64,
       IN_LV = 3, OUT_LV = 3, HERO_LV = 3, W_IN = 310, W_OUT = 311, IN_MAXH = 64, TOP = 5, HX = 2 };
#elif defined(FLOWCE_KHICAS)
// KhiCAS's console in FlowCE's look: the history from the top (inputs left, results right, one
// size), the edit line under it (HX: its left edge)
enum { SB = 16, MB = 22, ST = SB, SBOT = UI_H - MB, SH = SBOT - ST, PEEK = 30, MAXE = 64,
       IN_LV = 4, OUT_LV = 4, HERO_LV = 3, W_IN = 296, W_OUT = 296, IN_MAXH = 64, TOP = 2, HX = 12 };
#else
enum { SB = 16, MB = 22, ST = SB, SBOT = UI_H - MB, SH = SBOT - ST, PEEK = 30, MAXE = 64,
       IN_LV = 5, OUT_LV = 3, HERO_LV = 0, W_IN = 286, W_OUT = 292, IN_MAXH = 34, TOP = 0, HX = 12 };
#endif

static int hero_last;      // the last result is shown large (until edited or cleared)
static int hero_lv = HERO_LV;
static int hscroll;        // history mode: top of the view in the entry column
static char smsg[40];      // status bar message

static unsigned char col(int c) { return ui_col(0, c); }
static const unsigned char * ramp(int fg, int bg) { return ui_ramp(0, fg, bg); }
#ifdef FLOWCE_KHICAS
// KhiCAS's command line (Config, 2D history off, as KhiCAS's plain command-line entry): the text in
// KhiCAS's colors (focus_edit.cc's: keywords in the accent, commands purple, numbers orange, strings
// green), a pixel between the letters (as the text line under the 2D), wrapped at the screen's width
enum { L1X = 12, L1W = UI_W - 2 * L1X, L1H = 16, L1MAX = 12, L1C = 400 };
static unsigned char l1c[L1C]; // the colors of a line's bytes (the first L1C)
static int l1_rows(const char * s, int n, unsigned short * at) { // the rows' first bytes; their number
  int k = 1, x = 0;
  at[0] = 0;
  for (const char * p = s, * e = s + n; p < e;) {
    const char * q = p;
    const int w = ui_glyph_of(&ui_tr12, ui_utf8(&q, e)) ? ui_text_width(&ui_tr12, p, q - p) + 1 : 0;
    if (x + w > L1W && x && k < L1MAX) { at[k++] = (unsigned short)(p - s); x = 0; }
    x += w; p = q;
  }
  return k;
}
static int line1d_h(const char * s) { unsigned short at[L1MAX]; return l1_rows(s, strlen(s), at) * L1H + 8; }
// bytes [a, b) of s from x on baseline base, colored (c: s's colors); the caret before byte caret
// (-1: none); returns x after them
static int l1_draw(const char * s, int a, int b, int x, int base, int bg, int caret) {
  for (const char * p = s + a, * e = s + b; p < e;) {
    const int i = p - s;
    if (i == caret) ui_fill(x - 1, base - 11, 2, 14, col(UC_ACC));
    const unsigned cp = ui_utf8(&p, e);
    x += ui_draw_glyph(&ui_tr12, cp, x, base, ramp(i < L1C ? l1c[i] : UC_INK, bg), 0) + 1;
  }
  if (caret == b) ui_fill(x - 1, base - 11, 2, 14, col(UC_ACC));
  return x;
}
// a history input as text (2D history off): colored as the command line, on one row
static void line1d_text(const char * s, int base, int bg) {
  const int n = strlen(s);
  focus_colorize(s, n < L1C ? n : L1C, l1c, false);
  ui_clip(0, ui_cy0, UI_W - L1X, ui_cy1);
  l1_draw(s, 0, n, L1X, base, bg, -1);
  ui_clip(0, ui_cy0, UI_W, ui_cy1);
}
static int l1_shown = -1; // (compute_model) the command line's height laid out
#endif

// ------------------------------------------------------------------ fitted layouts (cached)
struct fitc { const char * p; unsigned hash; signed char maxlv, lv; short maxw, maxh, flags, w, a, d; };
enum { NFC = 72 }; // history lines + the hero: a miss costs 1-3 mi_build
// heap, allocated on first use: KhiCAS's static data must fit the 8400 bytes of pixelShadow
static fitc * FC;
static int fcn;
static unsigned shash(const char * s) { unsigned h = 5381; while (*s) h = h * 33 + (unsigned char)*s++; return h; }
// built layouts of the last strings drawn: a banded repaint draws an entry once per band
enum { NLC = 16 }; // a screen of entries (input and result) plus the hero
struct lckey { const char * p; unsigned hash; signed char lv; char flags; };
static lckey LCK[NLC];
static mi_layout * LCL; // heap (new[]: no static constructors in KhiCAS)
static int lcn;
static mi_layout & lc_slot(const char * s, unsigned h, int lv, int flags) { // (the oldest one)
  if (!LCL) LCL = new mi_layout[NLC];
  int i = lcn;
  lcn = (lcn + 1) % NLC;
  LCK[i].p = s; LCK[i].hash = h; LCK[i].lv = (signed char)lv; LCK[i].flags = (char)flags;
  return LCL[i];
}
static const mi_layout & layout_of(const char * s, int lv, int flags) {
  unsigned h = shash(s);
  if (LCL)
    for (int i = 0; i < NLC; ++i)
      if (LCK[i].p == s && LCK[i].hash == h && LCK[i].lv == lv && LCK[i].flags == flags) return LCL[i];
  mi_layout & L = lc_slot(s, h, lv, flags);
  mi_build(s, strlen(s), -1, ui_math_metrics(lv, flags), L);
  return L;
}
static fitc fitted(const char * s, int maxlv, int maxw, int maxh, int flags) {
  unsigned h = shash(s);
  if (!FC) FC = (fitc *)calloc(NFC, sizeof(fitc));
  for (int i = 0; i < NFC; ++i) {
    const fitc & c = FC[i];
    if (c.p == s && c.hash == h && c.maxlv == maxlv && c.maxw == maxw && c.maxh == maxh && c.flags == flags)
      return c;
  }
  fitc & c = FC[fcn];
  fcn = (fcn + 1) % NFC;
  mi_layout L;
  c.lv = (signed char)ui_math_fit(s, strlen(s), -1, maxlv, maxw, maxh, flags, L);
  c.p = s; c.hash = h; c.maxlv = (signed char)maxlv; c.maxw = (short)maxw; c.maxh = (short)maxh;
  c.flags = (short)flags; c.w = L.width; c.a = L.asc; c.d = L.desc;
  // the layout kept for drawing it (built again there: one mi_build more per new entry)
  mi_layout & K = lc_slot(s, h, c.lv, flags);
  K.ops.swap(L.ops); K.width = L.width; K.asc = L.asc; K.desc = L.desc; K.cx = L.cx; K.cy = L.cy; K.ch = L.ch;
  return c;
}
static void draw_math(const char * s, const fitc & c, int x, int base, int ink, int bg, int flags) {
  ui_math_draw(layout_of(s, c.lv, flags), s, c.lv, x, base, 0, ink, bg, UC_ACC);
}

// messages ("Done", "f(x) defined", warnings) rather than math
static bool is_text(const char * s) {
  if (!*s) return true;
  if (s[0] == '"' && s[1] == '/' && s[2] == '/') return true; // an error: "// Error: ..."
  if (*s == '"') return false;
  for (const char * p = s; *p; ++p)
    if (*p == ' ' && ((p[1] | 32) >= 'a' && (p[1] | 32) <= 'z') && p > s && p[-1] != ',') return true;
  { // a word, then a space: words too ("converges (p-series)", "diverges (to -infinity)": drawn as math, p - series)
    const char * p = s;
    while (*p >= 'a' && *p <= 'z') ++p;
    if (p - s >= 3 && *p == ' ') return true;
  }
  if (*s >= 'A' && *s <= 'Z') {
    const char * p = s + 1;
    while (*p >= 'a' && *p <= 'z') ++p;
    if (!*p && p - s > 2) return true;
  }
  return false;
}
// an antiderivative: integrate(f,x) or int(f,x) with 2 arguments (or 1: in x): its result gets "+ C"
static bool is_antideriv(const char * s) {
  while (*s == ' ') ++s;
  const char * p = !strncmp(s, "integrate(", 10) ? s + 10 : !strncmp(s, "int(", 4) ? s + 4 : 0;
  if (!p) return false;
  int depth = 0, commas = 0;
  for (; *p; ++p) {
    if (*p == '(' || *p == '[') ++depth;
    else if (*p == ')' || *p == ']') { if (!depth--) break; }
    else if (*p == ',' && !depth) ++commas;
  }
  return commas <= 1;
}

static int ui_text(const ui_face * f, const char * s, int x, int base, int fg, int bg, int align) {
  int w = ui_text_width(f, s, -1);
  if (align == 1) x -= w / 2;
  else if (align == 2) x -= w;
  ui_draw_text(f, s, -1, x, base, ramp(fg, bg), 0);
  return w;
}

// a message (an error, "Out of memory", "no limit...") centered on up to 4 lines of width w
// between top and bot, cut at spaces; giac's "// " prefix dropped
static __attribute__((noinline)) void ui_text_wrapped(const char * s, int top, int bot, int w) {
  if (s[0] == '"') ++s;
  if (s[0] == '/' && s[1] == '/') for (s += 2; *s == ' '; ++s) ;
  const char * ln[4];
  int ll[4], n = 0;
  while (*s && !(s[0] == '"' && !s[1]) && n < 4) {
    int j = 0, last = -1;
    while (s[j] && !(s[j] == '"' && !s[j + 1]) && ui_text_width(&ui_tr12, s, j + 1) <= w) { if (s[j] == ' ') last = j; ++j; }
    if (s[j] && last > 0) j = last;
    if (!j) j = 1;
    ln[n] = s; ll[n++] = j;
    s += j;
    while (*s == ' ') ++s;
  }
  int y = (top + bot) / 2 - (n - 1) * 8 + 4;
  for (int k = 0; k < n; ++k, y += 16)
    ui_draw_text(&ui_tr12, ln[k], ll[k], (UI_W - ui_text_width(&ui_tr12, ln[k], ll[k])) / 2, y, ramp(UC_SUB, UC_BG), 0);
}

// ------------------------------------------------------------------ entries
struct fent { short in, out, m0; short h, inh, outh, msgs; };
static fent * E; // heap (see FC)
static int NE;
#ifdef FLOWCE_STEPS
// the input of an entry the steps screen explains (a derivative or an integral with a math
// answer), else 0
static const char * steps_input(const fent & e) {
  const char * r = e.out < 0 ? 0 : shown((const char *)Line[e.out].str);
  if (const char * f = e.out < 0 ? 0 : console_form_steps((const char *)Line[e.out].str)) return focus_steps_able(f) ? f : 0; // (DeltaCE: F4's completed square, long division, factored)
  if (e.in < 0 || !r || (is_text(r) && strncmp(r, "does not exist", 14) && strncmp(r, "diverges", 8) && strncmp(r, "converges", 9) && strncmp(r, "no limit", 8) && strncmp(r, "no solution", 11)
#ifdef FLOWCE_VECTORS
                                    && strncmp(r, "only ", 5) && strncmp(r, "the whole curve", 15) && strncmp(r, "the curve does not", 18) && strncmp(r, "not on the curve", 16)
                                    && strncmp(r, "skew", 4) && strncmp(r, "parallel", 8) && strncmp(r, "the same line", 13) && strncmp(r, "intersects", 10)
                                    && strncmp(r, "domain", 6) && strncmp(r, "every t", 7) && strncmp(r, "no ", 3) && strncmp(r, "it meets", 8) && !(r[0] >= 'a' && r[0] <= 'z' && r[1] == ' ' && r[2] == '=')
#endif
                                    )) return 0; // (a limit's "does not exist" or "no limit", a series' "diverges" or "converges (by the ratio test)", an equation's "no solution" too)
  const char * s = (const char *)Line[e.in].str;
  return focus_steps_able(s, r) ? s : 0;
}
#endif
#ifdef FLOWCE_KHICAS
// KhiCAS + Flow: KhiCAS's graph thumbnails in the history: the graph as it was left (rows TH_Y0 on),
// half size (a pixel dark when one of its 4 is), coded as KhiCAS codes them: 0x80|b, 7 pixels (b's
// bits); 7+w (w 0..120), w light pixels then a dark one; c (1..6), c*128 light pixels; 0 ends. The
// last NTH kept beside the history, for the output line just made (its pointer, its input's hash)
enum { TH_W = 160, TH_H = 100, TH_Y0 = 18, NTH = 4 };
static struct { const void * key; unsigned inh; unsigned char * px; } THB[NTH];
static int thn;
static unsigned char th_dark[256];
static const unsigned char * th_row; // the screen rows of thumbnail pixels [th_ry, th_ry + TH_W)
static int th_ry;
static int th_px(int p) {
  while (p >= th_ry + TH_W) { th_ry += TH_W; th_row += 2 * UI_W; }
  while (p < th_ry) { th_ry -= TH_W; th_row -= 2 * UI_W; }
  const unsigned char * r = th_row + 2 * (p - th_ry);
  return th_dark[r[0]] | th_dark[r[1]] | th_dark[r[UI_W]] | th_dark[r[UI_W + 1]];
}
unsigned char * focus_thumb_capture() {
  const unsigned short * pal = (const unsigned short *)lcd_Palette; // (1555: dark under 2/3 of white)
  for (int i = 0; i < 256; ++i) { const int v = pal[i]; th_dark[i] = 2 * ((v >> 10) & 31) + 5 * ((v >> 5) & 31) + (v & 31) < 168; }
  const int n = TH_W * TH_H;
  unsigned char * o = (unsigned char *)malloc(n / 7 + 2);
  if (!o) return 0;
  th_row = (const unsigned char *)lcd_Ram + TH_Y0 * UI_W; th_ry = 0;
  int k = 0;
  for (int p = 0; p < n;) {
    int w = 0;
    while (p + w < n && !th_px(p + w)) ++w;
    if (p + w >= n) break; // (the last light pixels)
    if (w >= 128) { const int c = w / 128 > 6 ? 6 : w / 128; o[k++] = (unsigned char)c; p += c * 128; continue; }
    if (w >= 6 && w <= 120) { o[k++] = (unsigned char)(7 + w); p += w + 1; continue; }
    int v = 0x80;
    for (int j = 0; j < 7; ++j) if (p + j < n && th_px(p + j)) v |= 0x40 >> j;
    o[k++] = (unsigned char)v; p += 7;
  }
  o[k] = 0;
  if (!k) { free(o); return 0; }
  unsigned char * r = (unsigned char *)realloc(o, k + 1); // (the heap back)
  return r ? r : o;
}
void focus_thumb_keep(unsigned char * px) {
  const int l = Last_Line - 1;
  int in = l - 1;
  while (in > 0 && Line[in].type != LINE_TYPE_INPUT) --in;
  if (!px || in < 0 || Line[in].type != LINE_TYPE_INPUT || !Line[l].str || !Line[in].str) { free(px); return; }
  free(THB[thn].px);
  THB[thn].key = Line[l].str; THB[thn].inh = shash((const char *)Line[in].str); THB[thn].px = px;
  thn = (thn + 1) % NTH;
}
static const unsigned char * thumb_of(const fent & e) {
  if (e.out < 0 || e.in < 0) return 0;
  const char * s = (const char *)Line[e.out].str;
  if (strcmp(s, "Graph") && strcmp(s, "Graphic object")) return 0;
  const unsigned h = shash((const char *)Line[e.in].str);
  for (int i = 0; i < NTH; ++i)
    if (THB[i].px && THB[i].key == s && THB[i].inh == h) return THB[i].px;
  return 0;
}
// drawn in ink with its top left corner at (x0, y0), the rows of the band being painted
static void thumb_draw(const unsigned char * u, int x0, int y0, int ink) {
  const unsigned char c = col(ink);
  int x = 0, y = 0;
  for (; *u && y < TH_H; ++u) {
    const int v = *u;
    if (v >= 0x80) {
      for (int j = 0; j < 7; ++j) {
        if ((v & (0x40 >> j)) && y < TH_H && y0 + y >= ui_cy0 && y0 + y < ui_cy1) ui_fb[(y0 + y) * UI_W + x0 + x] = c;
        if (++x == TH_W) { x = 0; ++y; }
      }
      continue;
    }
    for (x += v >= 7 ? v - 7 : v * 128; x >= TH_W; x -= TH_W) ++y;
    if (v >= 7) {
      if (y < TH_H && y0 + y >= ui_cy0 && y0 + y < ui_cy1) ui_fb[(y0 + y) * UI_W + x0 + x] = c;
      if (++x == TH_W) { x = 0; ++y; }
    }
  }
}
#endif
static void scan() {
  NE = 0;
  if (!E) E = (fent *)calloc(MAXE, sizeof(fent));
  for (int l = 0; l < Last_Line; ++l) {
    int t = Line[l].type;
    if (t == LINE_TYPE_CONT || !Line[l].str) continue;
    if (t == LINE_TYPE_INPUT || NE == 0) {
      if (NE == MAXE) break;
      fent & e = E[NE++];
      e.in = t == LINE_TYPE_INPUT ? l : -1; e.out = e.m0 = -1;
      if (t == LINE_TYPE_INPUT) continue;
    }
    fent & e = E[NE - 1];
    if (e.m0 < 0) e.m0 = l;
    e.out = l;
  }
  for (int k = 0; k < NE; ++k) { // geometry
    fent & e = E[k];
    e.inh = 0; e.outh = 0; e.msgs = 0;
    if (e.in >= 0 && !HIST2D) e.inh = 16; // (a text line)
    else if (e.in >= 0) { fitc c = fitted(Line[e.in].str, IN_LV, W_IN, IN_MAXH, MI_F_TIDY); e.inh = c.a + c.d; }
    for (int l = e.m0; l >= 0 && l < e.out; ++l)
      if (Line[l].type != LINE_TYPE_CONT && e.msgs < NMSG) ++e.msgs;
    if (e.out >= 0) {
      const char * s = shown(Line[e.out].str);
      int mh = 0;
      if (!HIST2D) e.outh = 16;
      else if (TOP_KH && (mh = matrix_grid(s, 0, 120, W_OUT, OUT_LV, 0, 0))) e.outh = mh; // (KhiCAS: a matrix as a grid)
#ifdef FLOWCE_KHICAS
      else if (thumb_of(e)) e.outh = TH_H + 4; // (KhiCAS: a graph's thumbnail)
#endif
      else if (is_text(s)) e.outh = SB == 30 ? 16 : 13; // (TI look: the large font)
      else {
        fitc c = fitted(s, OUT_LV, W_OUT, 64, MI_F_IMPLDOT);
        e.outh = c.a + c.d;
#ifdef FLOWCE_KHICAS
        if (c.w > W_OUT && (mh = wrap_h(s))) e.outh = mh; // (too wide even small: on several lines)
#endif
      }
    }
#ifdef FLOWCE_TILOOK
    // as the OS: the input, 4 rows, the answer, 2 rows, its dotted line (2 rows); the next input's
    // own 2 blank rows above its letters part them
    e.h = e.inh + 4 + e.msgs * 12 + e.outh + 4;
#else
    e.h = 7 + e.inh + 5 + e.msgs * 11 + e.outh + 8;
#endif
  }
}
static int entry_of_line(int l) {
  while (l > 0 && Line[l].type == LINE_TYPE_CONT) --l;
  for (int k = NE - 1; k >= 0; --k)
    if (E[k].in == l || (E[k].m0 >= 0 && l >= E[k].m0 && l <= E[k].out)) return k;
  return NE - 1;
}

static __attribute__((noinline)) void draw_result(const fent & e, int right, int base, int ink, int bg) {
  const char * s = shown(Line[e.out].str);
  if (is_text(s)) { // one line, right-aligned, cut with ... when longer than the row
    if (s[0] == '"') ++s;
    if (s[0] == '/' && s[1] == '/') for (s += 2; *s == ' '; ++s) ;
    int n = strlen(s), cut = 0;
    if (n && s[n - 1] == '"') --n;
#ifdef FLOWCE_TILOOK
    const ui_face * tf = &ui_mu20; // (the OS's large font, black: its "Done")
    const int tc = UC_INK;
#else
    const ui_face * tf = &ui_tr10;
    const int tc = UC_SUB;
#endif
    while (n > 1 && ui_text_width(tf, s, n) > 280) { --n; cut = 1; }
    int w = ui_text_width(tf, s, n) + (cut ? ui_text_width(tf, "...", 3) : 0);
    int x = ui_draw_text(tf, s, n, right - w, base, ramp(tc, bg), 0);
    if (cut) ui_draw_text(tf, "...", 3, right - w + x, base, ramp(tc, bg), 0);
    return;
  }
  fitc c = fitted(s, OUT_LV, W_OUT, 64, MI_F_IMPLDOT);
  int cw = 0;
  if (!TOP_KH && e.in >= 0 && is_antideriv(Line[e.in].str) && !console_form_check((const char *)Line[e.out].str)) { // "+ C" in the secondary color (KhiCAS: none)
    const ui_face * f = &ui_mu17;
    cw = ui_text_width(f, "+ ", -1) + ui_text_width(&ui_mi17, "C", -1) + 4;
    int x = right - cw + 4;
    x += ui_draw_text(f, "+ ", -1, x, base, ramp(UC_SUB, bg), 0);
    ui_draw_text(&ui_mi17, "C", -1, x, base, ramp(UC_SUB, bg), 0);
  }
  const int avail = W_OUT - cw;
  if (c.w > avail) { // too long even small: its end, clipped, "..." in front (it ran off the left)
    const int dw = ui_text_width(&ui_tr10, "...", 3) + 4;
    ui_draw_text(&ui_tr10, "...", 3, right - avail, base, ramp(UC_SUB, bg), 0);
    ui_clip(right - avail + dw, 0, right - cw, UI_H);
    draw_math(s, c, right - cw - c.w, base, ink, bg, MI_F_IMPLDOT);
    ui_noclip();
    return;
  }
  draw_math(s, c, right - cw - c.w, base, ink, bg, MI_F_IMPLDOT);
}

#ifdef FLOWCE_TILOOK
// as the OS's home screen: the input at the left, the answer at the right under it, a dotted line
// (2 rows, 2 columns on, 4 off) under them; the history's selection: a gray bar under its rows
static __attribute__((noinline)) void draw_entry(const fent & e, int y, int sel, int selout) {
  int b = y;
  if (e.in >= 0) {
    fitc c = fitted(Line[e.in].str, IN_LV, W_IN, IN_MAXH, MI_F_TIDY);
    int on = sel && !selout;
    if (on) ui_fill(0, b, UI_W, e.inh, col(UC_ACCSOFT));
    draw_math(Line[e.in].str, c, 2, b + c.a, UC_INK, on ? UC_ACCSOFT : UC_BG, MI_F_TIDY);
    b += e.inh;
  }
  b += 4;
  for (int l = e.m0, n = 0; l >= 0 && l < e.out && n < 2; ++l)
    if (Line[l].type != LINE_TYPE_CONT) {
      b += 12;
      ui_text(&ui_tr9, Line[l].str, 2, b, UC_SUB, UC_BG, 0);
      ++n;
    }
  if (e.out >= 0) {
    const char * s = shown(Line[e.out].str);
    int a = is_text(s) ? 16 : fitted(s, OUT_LV, W_OUT, 64, MI_F_IMPLDOT).a, on = sel && selout;
    if (on) ui_fill(0, b, UI_W, e.outh, col(UC_ACCSOFT));
    draw_result(e, 313, b + a, UC_INK, on ? UC_ACCSOFT : UC_BG);
    b += e.outh + 2;
    for (int x = 2; x < 316; x += 6) ui_fill(x, b, 2, 2, col(UC_INK));
  }
}
#else
static __attribute__((noinline)) void draw_entry(const fent & e, int y, int sel, int selout) {
#ifdef FLOWCE_KHICAS
  // as KhiCAS: the inputs in ink as the answers, nothing between the entries; the selected line (the
  // input or the answer) alone on a soft box in the accent's frame (sy, sh)
  const int bg = UC_BG, ibg = sel && !selout ? UC_ACCSOFT : bg, obg = sel && selout ? UC_ACCSOFT : bg, ic = UC_INK, oc = UC_INK;
  const int sy = selout ? y + 7 + e.inh + 5 + e.msgs * 11 - 4 : y + 3, sh = (selout ? e.outh : e.inh) + 8;
  if (sel) ui_rrect(0, 5, sy, UI_W - 10, sh, 7, UC_ACCSOFT, UC_BG);
#else
  const int bg = sel ? UC_ACCSOFT : UC_BG, ibg = bg, obg = bg, ic = sel && !selout ? UC_ACC : UC_SUB, oc = sel && selout ? UC_ACC : UC_INK;
  if (sel) ui_rrect(0, 5, y + 2, UI_W - 10, e.h - 4, 7, UC_ACCSOFT, UC_BG);
#endif
  int b = y + 7;
  if (e.in >= 0 && !HIST2D) { // KhiCAS's text history: the line as typed, in its colors
#ifdef FLOWCE_KHICAS
    line1d_text(Line[e.in].str, b + 12, ibg); (void)ic;
#else
    ui_text(&ui_tr12, Line[e.in].str, 12, b + 12, ic, ibg, 0);
#endif
    b += e.inh;
  } else if (e.in >= 0) {
    fitc c = fitted(Line[e.in].str, IN_LV, W_IN, IN_MAXH, MI_F_TIDY);
    draw_math(Line[e.in].str, c, 12, b + c.a, ic, ibg, MI_F_TIDY);
    b += e.inh;
  }
  b += 5;
  for (int l = e.m0, n = 0; l >= 0 && l < e.out && n < NMSG; ++l)
    if (Line[l].type != LINE_TYPE_CONT) {
      b += 11;
      if (TOP_KH) ui_text(&ui_tr9, Line[l].str, 12, b - 2, UC_SUB, bg, 0); // (KhiCAS: notes from the left, all of them)
      else ui_text(&ui_tr9, Line[l].str, UI_W - 12, b - 2, UC_SUB, bg, 2);
      ++n;
    }
  if (e.out >= 0) {
    const char * s = shown(Line[e.out].str);
    if (!HIST2D) ui_text(&ui_tr12, s, UI_W - 12, b + 12, oc, obg, 2); // (as giac prints it)
    else if (TOP_KH && matrix_grid(s, b, 120, W_OUT, OUT_LV, UI_W - 12, 1)) ;
#ifdef FLOWCE_KHICAS
    else if (const unsigned char * tp = thumb_of(e)) thumb_draw(tp, UI_W - 12 - TH_W, b + 2, oc);
    else if (!is_text(s) && fitted(s, OUT_LV, W_OUT, 64, MI_F_IMPLDOT).w > W_OUT && wrap_draw(s, b, UI_W - 12, oc, obg)) ;
#endif
    else {
      int a = is_text(s) ? 11 : fitted(s, OUT_LV, W_OUT, 64, MI_F_IMPLDOT).a;
      draw_result(e, UI_W - 12, b + a, oc, obg);
    }
  }
#ifdef FLOWCE_KHICAS
  if (sel) ui_rframe(0, 5, sy, UI_W - 10, sh, 7, UC_ACC, UC_BG);
#else
  if (sel) ui_rframe(0, 5, y + 2, UI_W - 10, e.h - 4, 7, UC_ACC, UC_BG);
  else ui_fill(12, y + e.h - 1, UI_W - 24, 1, col(UC_LINE));
#endif
}
#endif


// ------------------------------------------------------------------ hero (the edit line)
// a small up or down triangle centered at x, cy (the arrow keys)
static void arrow(int x, int cy, int up, int c) {
  for (int k = 0; k < 4; ++k) ui_fill(x - k, cy + (up ? k - 2 : 1 - k), 2 * k + 1, 1, col(c));
}
// a keycap (a word, or an arrow: "^" up, "v" down) then its label; returns the x after the label
static int key_hint(int x, int base, const char * k, const char * label) {
  int ar = (k[0] == '^' || k[0] == 'v') && !k[1], w = ar ? 15 : ui_text_width(&ui_tb9, k, -1) + 8;
  ui_rframe(0, x, base - 9, w, 12, 3, UC_SUB, UC_BG);
  if (ar) arrow(x + w / 2, base - 3, k[0] == '^', UC_SUB);
  else ui_text(&ui_tb9, k, x + w / 2, base, UC_SUB, UC_BG, 1);
  return x + w + 4 + ui_text(&ui_tr9, label, x + w + 4, base, UC_SUB, UC_BG, 0);
}

// The hero is prepared (what it shows, the edit line's layout and position) before it is painted:
// a banded repaint paints it once per band from these.
enum { HM_HINT, HM_MATH, HM_TEXT, HM_RESULT };
static int hm = HM_HINT, hy0, hh, hx, hbase, hcaret;
// (DeltaCE) the action row under an answer shown large: the action selected (-1: none, act_n:
// "more"), its actions (their labels and chips' widths, found once a repaint: hero_prepare), its
// baseline (0: no row on screen)
static int act_sel = -1, act_n, act_y;
static const char * act_lab[3];
static short act_w[3];
static mi_layout * HL; // HM_MATH: the edit line's layout (heap)
static int hb_y0, hb_y1; // HM_MATH: the rows it covers (ink overhang included)
static int help_e = -1;  // HM_MATH: the command the caret is in (catalog entry), for the help lines
enum { HELP_H = 32 };    // ... at the bottom of the hero

#ifdef FOCUS_CONSOLE
#ifdef FLOWCE_KHICAS
// KhiCAS's 2D editor, as KhiCAS + Flow shows the edit line while it has text: a panel at the bottom,
// KPT over the expression (its hairline), KPB under it (the line's text); the panel's top for layout
// L (kh_moved: not where it was laid out, the history moves)
enum { KPT = 8, KPB = 26 };
static char kh_moved;
static int kh_top(const mi_layout & L) { const int t = SBOT - (L.asc + L.desc + KPT + KPB); return t < ST ? ST : t; }
#endif
// as the OS's home screen and KhiCAS's console: the edit line at the left, its top on the row
// under the history; empty arguments are boxes; no help lines, no answer shown large (the answers
// stay in the history)
static void hero_prepare(int y0, int h) {
  hy0 = y0; hh = h;
  act_y = 0; act_sel = -1; act_n = 0; help_e = -1;
  const char * s = (const char *)Console_GetEditLine();
  hcaret = console_caret();
  if (s && *s && console_edit2d()) {
    if (!HL) HL = new mi_layout;
    mi_layout & L = *HL;
    focus_phase = 2;
#ifdef FLOWCE_KHICAS
    hero_lv = ui_math_refit(s, strlen(s), hcaret, HERO_LV, hero_lv, W_IN, SH - KPT - KPB, MI_F_CALLBOX, L); // (the panel's room)
#else
    hero_lv = ui_math_refit(s, strlen(s), hcaret, HERO_LV, hero_lv, W_IN, SH, MI_F_CALLBOX, L);
#endif
    focus_phase = 3;
    hx = HX; hbase = y0 + L.asc;
    if (L.width > W_IN) { // caret kept in view
      hx = UI_W / 2 - L.cx;
      if (hx > HX) hx = HX;
      if (hx + L.width < UI_W - 8) hx = UI_W - 8 - L.width;
    }
    hb_y0 = y0; hb_y1 = hbase + L.desc + 2 + GT;
#ifdef FLOWCE_KHICAS
    kh_moved = y0 != kh_top(L); // (KhiCAS's editor: a panel at the bottom, the expression centered)
    if (L.width <= W_IN) hx = (UI_W - L.width) / 2;
    hbase = y0 + KPT + L.asc;
    hb_y1 = SBOT;
#endif
    hm = HM_MATH;
  } else hm = s && *s ? HM_TEXT : HM_HINT;
}
#else
static void hero_prepare(int y0, int h) {
  hy0 = y0; hh = h;
  act_y = 0;
  const char * s = (const char *)Console_GetEditLine();
  hcaret = console_caret();
  help_e = -1;
  if (s && *s && console_edit2d()) {
    if (!HL) HL = new mi_layout;
    mi_layout & L = *HL;
    focus_phase = 2;
    mi_arg_label = focus_arg_label; // empty arguments show their names (focus_catalog.cc)
    hero_lv = ui_math_refit(s, strlen(s), hcaret, HERO_LV, hero_lv, 296, h - 24 > 20 ? h - 24 : 20, MI_F_CALLBOX | MI_F_HINTS, L);
    focus_phase = 3;
    hx = (UI_W - L.width) / 2; hbase = y0 + (h - (L.asc + L.desc)) / 2 + L.asc;
    if (L.width > 296) { // caret kept in view
      hx = UI_W / 2 - L.cx;
      if (hx > 12) hx = 12;
      if (hx + L.width < UI_W - 12) hx = UI_W - 12 - L.width;
    }
    hb_y0 = hbase - L.asc - 4; hb_y1 = hbase + L.desc + 4;
    // in a command of several arguments: what it does and an example, under the line if it fits
    if (hcaret >= 0 && hb_y1 + 4 <= y0 + h - HELP_H && (help_e = focus_call_entry(s, hcaret)) >= 0) hb_y1 = y0 + h;
    hm = HM_MATH;
  } else if (s && *s) hm = HM_TEXT; // Python: plain text
  else if (hero_last && NE && E[NE - 1].out >= 0) hm = HM_RESULT;
  else hm = HM_HINT;
  if (hm != HM_RESULT) act_sel = -1;
  act_n = 0;
#ifdef FLOWCE_STEPS
  if (hm == HM_RESULT && !is_text(shown(Line[E[NE - 1].out].str))) {
    signed char idx[3];
    act_n = console_answer_row(act_lab, idx);
    for (int k = 0; k < act_n; ++k) act_w[k] = (short)(ui_text_width(&ui_tb9, act_lab[k], -1) + 12);
  }
#endif
}
#endif
// rows [y0, y1) meet the band (the clip) being painted: what is outside is not drawn (a full
// repaint paints the hero once per band)
static bool in_band(int y0, int y1) { return y1 > ui_cy0 && y0 < ui_cy1; }

// A result too wide for one line even at the smallest size is wrapped at its top-level + and -
// (between terms) and after its top-level commas (a list of solutions: x=pi/12,x=pi/6,... ran off
// both sides of the card) on up to WL lines of one level: each term is measured once, the lines
// are packed greedily, then measured. The lines are copies (0-terminated) in WB, without a comma
// at their end; wrapped() caches the last result.
enum { WL = 6 };
static char * WB;                    // the lines, one after the other
static const char * wl_src;          // the result wrapped (Line str), its hash
static unsigned wl_hash;
static int wl_n, wl_lv, wl_w, wl_h;  // lines, level, widest line, height of a line
static int wl_a, wl_d;               // the lines' largest ascent and descent (a line's baseline: wl_a down)
static short wl_at[WL];              // line k: WB + wl_at[k]
static mi_layout * WLL;              // (one layout for all the measures: less code)
__attribute__((noinline)) static int mwidth(const char * s, int n, int lv, int & h) {
  if (!WLL) WLL = new mi_layout;
  mi_build(s, n, -1, ui_math_metrics(lv, MI_F_IMPLDOT), *WLL);
  if (WLL->asc + WLL->desc > h) h = WLL->asc + WLL->desc;
  if (WLL->asc > wl_a) wl_a = WLL->asc;
  if (WLL->desc > wl_d) wl_d = WLL->desc;
  return WLL->width;
}
__attribute__((noinline)) static int wrapped(const char * r, int maxw, int maxh, int lvmax, int lvmin = 3) {
  unsigned hs = shash(r);
  if (r == wl_src && hs == wl_hash) return wl_n;
  wl_src = r; wl_hash = hs; wl_n = 0;
  int n = strlen(r), nc = 0, d = 0;
  short cut[48], tw[48];
  cut[nc++] = 0;
  for (int i = 0; i < n && nc < 47; ++i) { // the terms: r[cut[k], cut[k+1]) (from 0: a ( there counts,
    char c = r[i];                            // (13x^14+...)/182 was cut inside its parentheses)
    if (c == '(' || c == '[') ++d;
    else if (c == ')' || c == ']') --d;
    else if (i && !d && (c == '+' || c == '-') && !strchr("^*/(e=,", r[i - 1])) cut[nc++] = (short)i;
    else if (!d && c == ',' && i + 1 < n) cut[nc++] = (short)(i + 1);
  }
  cut[nc] = (short)n;
  if (nc < 2 || n > 600) return 0;
  free(WB);
  if (!(WB = (char *)malloc(n + WL + 1))) return 0;
  for (int lv = lvmin; lv < lvmax; ++lv) { // larger than the single line's level
    int lh = 0, gap = 2 * ui_math_metrics(lv, MI_F_IMPLDOT).opgap + 2, lines = 0, k = 0, w = 0, p = 0;
    wl_a = wl_d = 0;
    for (int j = 0; j < nc; ++j) // each term's width (its sign drawn as binary)
      tw[j] = (short)(mwidth(r + cut[j], cut[j + 1] - cut[j], lv, lh) + (j ? gap : 0));
    while (k < nc && lines < WL) {
      int j = k, lw = 0;
      while (j < nc && (j == k || lw + tw[j] <= maxw)) lw += tw[j++];
      wl_at[lines++] = (short)p;
      memcpy(WB + p, r + cut[k], cut[j] - cut[k]);
      p += cut[j] - cut[k];
      if (WB[p - 1] == ',') --p; // (a trailing comma: an empty box after it)
      WB[p++] = 0;
      k = j;
    }
    if (k < nc || lines * (wl_a + wl_d + 4) > maxh) continue;
    for (k = 0; k < lines; ++k) { // the real widths
      int x = mwidth(WB + wl_at[k], strlen(WB + wl_at[k]), lv, lh);
      if (x > w) w = x;
    }
    if (w <= maxw) { wl_n = lines; wl_lv = lv; wl_w = w; wl_h = wl_a + wl_d + 4; return wl_n; }
  }
  return 0;
}
#ifdef FLOWCE_KHICAS
// KhiCAS + Flow: a result too wide even small, on several lines in the history (KhiCAS opens it in its
// editor): the lines of the last NWC such results kept (wrapped() keeps one)
enum { NWC = 4 };
struct wcache { const char * p; unsigned h; char * b; short n, lv, w, lh, a, at[WL]; };
static wcache * WC;
static int wcn;
static const wcache * wraps(const char * s) {
  if (!WC && !(WC = (wcache *)calloc(NWC, sizeof(wcache)))) return 0;
  const unsigned h = shash(s);
  for (int i = 0; i < NWC; ++i)
    if (WC[i].p == s && WC[i].h == h) return WC[i].n ? WC + i : 0;
  wcache & c = WC[wcn];
  wcn = (wcn + 1) % NWC;
  free(c.b);
  c.b = 0; c.p = s; c.h = h; c.n = 0;
  wl_src = 0;
  if (wrapped(s, W_OUT - 10, 160, UI_NSIZES, OUT_LV)) { // (its lines: this slot's)
    c.n = wl_n; c.lv = wl_lv; c.w = wl_w; c.lh = wl_h; c.a = wl_a;
    memcpy(c.at, wl_at, sizeof c.at);
    c.b = WB; WB = 0;
  }
  return c.n ? &c : 0;
}
static int wrap_h(const char * s) { const wcache * w = wraps(s); return w ? w->n * w->lh : 0; }
// drawn from row top, the block ending at column right, the lines after the first 10 px in
static int wrap_draw(const char * s, int top, int right, int ink, int bg) {
  const wcache * w = wraps(s);
  if (!w) return 0;
  const int x0 = right - w->w - 10;
  for (int k = 0; k < w->n; ++k) {
    const char * t = w->b + w->at[k];
    fitc lc = fitted(t, w->lv, 600, 200, MI_F_IMPLDOT);
    draw_math(t, lc, x0 + (k ? 10 : 0), top + w->a + 2 + k * w->lh, ink, bg, MI_F_IMPLDOT);
  }
  return 1;
}
#endif

// a line of help under the edit line: pre (gray) then t in color fg, centered, cut with an
// ellipsis when wider than the screen (one pass over t)
static void help_line(const ui_face * f, const char * t, int base, int fg, const char * pre) {
  static const char ell[] = "\xe2\x80\xa6";
  const int maxw = UI_W - 20, pw = pre ? ui_text_width(f, pre, -1) : 0;
  int n = strlen(t), tw = ui_text_width(f, t, n), cut = tw + pw > maxw;
  if (cut) { // the chars that fit with the ellipsis after them
    const int ew = ui_text_width(f, ell, -1);
    int k = 0, w = 0;
    for (int cw; k < n && w + (cw = ui_text_width(f, t + k, 1)) <= maxw - pw - ew; ++k) w += cw;
    n = k; tw = w + ew;
  }
  int x = (UI_W - pw - tw) / 2;
  if (pre) x += ui_draw_text(f, pre, -1, x, base, ramp(UC_SUB, UC_BG), 0);
  x += ui_draw_text(f, t, n, x, base, ramp(fg, UC_BG), 0);
  if (cut) ui_draw_text(f, ell, -1, x, base, ramp(fg, UC_BG), 0);
}


// A matrix answer ([[1,0],[0,1]]: rref, an inverse...): its rows one under the other, the columns
// aligned, in brackets, as large as fits in maxw by [top, bot) (one line, it was a small row of
// lists across an empty screen: the user). 0 if r is not one: rows of the same length, 6 by 6 at
// most, at least 14 px.
// a matrix [[a,b],[c,d]] (2 to 6 rows of 1 to 6 cells) as a grid: at the largest level from lv0 it
// fits maxw x maxh at, drawn (draw) centered (right < 0) or ending at column right, from row top; its
// height (0: not a matrix, or too large)
static __attribute__((noinline)) int matrix_grid(const char * r, int top, int maxh, int maxw, int lv0, int right, int draw) {
  const int n = strlen(r);
  if (n < 5 || n > 400 || r[0] != '[' || r[1] != '[' || r[n - 1] != ']') return 0;
  char * b = (char *)malloc(n + 1);
  if (!b) return 0;
  memcpy(b, r, n + 1);
  const char * cell[36];
  int nr = 0, nc = -1, k = 0, d = 1, ok = 1;
  for (int i = 1; i < n - 1 && ok; ++i) { // depth 1: rows; 2: a row's cells; deeper: inside a cell
    const char c = b[i];
    if (d == 1) {
      if (c == '[') { if (k == 36) ok = 0; else { d = 2; cell[k++] = b + i + 1; } }
      else if (c != ',' && c != ' ') ok = 0;
    } else if (d == 2 && (c == ',' || c == ']')) {
      b[i] = 0;
      if (c == ']') {
        d = 1;
        const int m = k - nr * (nc < 0 ? 0 : nc); // cells of this row
        if (nc < 0) nc = m;
        else if (m != nc) ok = 0;
        ++nr;
      } else if (k == 36) ok = 0;
      else cell[k++] = b + i + 1;
    }
    else if (c == '(' || c == '[') ++d;
    else if (c == ')' || c == ']') --d;
  }
  if (!ok || d != 1 || nr < 2 || nc < 1 || nr > 6 || nc > 6) { free(b); return 0; }
  for (int i = 0; i < k; ++i) while (*cell[i] == ' ') ++cell[i];
  short cw[6], ra[6], rd[6];
  int lv = lv0, w = 0, h = 0;
  const int gx = 14, gy = 6;
  for (; lv < UI_NSIZES - 2; ++lv) { // the largest level the matrix fits at
    memset(cw, 0, sizeof cw); memset(ra, 0, sizeof ra); memset(rd, 0, sizeof rd);
    for (int i = 0; i < nr; ++i)
      for (int j = 0; j < nc; ++j) {
        const fitc c = fitted(cell[i * nc + j], lv, 600, 200, MI_F_IMPLDOT);
        if (c.w > cw[j]) cw[j] = (short)c.w;
        if (c.a > ra[i]) ra[i] = (short)c.a;
        if (c.d > rd[i]) rd[i] = (short)c.d;
      }
    w = 16 + gx * (nc - 1); h = gy * (nr - 1);
    for (int j = 0; j < nc; ++j) w += cw[j];
    for (int i = 0; i < nr; ++i) h += ra[i] + rd[i];
    if (w <= maxw && h <= maxh) break;
  }
  if (lv >= UI_NSIZES - 2 || !draw) { free(b); return lv >= UI_NSIZES - 2 ? 0 : h + 6; }
  const int x0 = right < 0 ? (UI_W - w) / 2 : right - w, y = right < 0 ? top + (maxh - h) / 2 : top + 3, ink = col(UC_INK);
  for (int s = 0; s < 2; ++s) { // the brackets: a bar and its two ends
    const int bx = s ? x0 + w - 2 : x0;
    ui_fill(bx, y - 3, 2, h + 6, ink);
    ui_fill(s ? bx - 4 : bx, y - 3, 6, 2, ink);
    ui_fill(s ? bx - 4 : bx, y + h + 1, 6, 2, ink);
  }
  int yy = y;
  for (int i = 0; i < nr; ++i) {
    int xx = x0 + 8;
    for (int j = 0; j < nc; ++j) {
      const char * t = cell[i * nc + j];
      const fitc c = fitted(t, lv, 600, 200, MI_F_IMPLDOT);
      draw_math(t, c, xx + (cw[j] - c.w) / 2, yy + ra[i], UC_INK, UC_BG, MI_F_IMPLDOT);
      xx += cw[j] + gx;
    }
    yy += ra[i] + rd[i] + gy;
  }
  free(b);
  return 1;
}
static int hero_matrix(const char * r, int top, int bot, int maxw) { return matrix_grid(r, top, bot - top - 6, maxw, 2, -1, 1) != 0; }

#ifdef FLOWCE_TILOOK
static int cur_on = 1;      // the cursor's blink phase (focus_blink); on after each key
static int cur_y0, cur_y1;  // its rows on the screen
// the OS's cursor: its block glyph (2nd: an arrow in it, alpha: A or a) over the cell at x, on the
// caret's rows [top, top + h) (a script's: a small block)
static void ti_cursor(int x, int top, int h) {
  cur_y0 = top; cur_y1 = top + h;
  if (!cur_on) return;
  if (h < 16) { ui_fill(x, top + 2, 8, h - 2, col(UC_INK)); return; }
  int fl = os_key_flags() & 15;
  unsigned cp = 0xE000 + ((fl & 1) ? 0xE1 : (fl & 2) ? ((fl & 8) ? 0xE3 : 0xE2) : 0xE0);
  ui_draw_glyph(&ui_mu20, cp, x, top + h, ramp(UC_INK, UC_BG), 1);
}
#endif
#ifdef FLOWCE_KHICAS
// the edit line on KhiCAS's command line (2D history off): its rows from y0, the caret in its row
static void line1d_paint(const char * s, int y0) {
  const int n = strlen(s);
  unsigned short at[L1MAX];
  const int nr = l1_rows(s, n, at);
  focus_colorize(s, n < L1C ? n : L1C, l1c, false);
  for (int r = 0; r < nr; ++r) {
    const int base = y0 + 16 + r * L1H, e = r + 1 < nr ? at[r + 1] : n;
    if (in_band(base - 14, base + 5)) l1_draw(s, at[r], e, L1X, base, UC_BG, hcaret >= at[r] && (hcaret < e || r == nr - 1) ? hcaret : -1);
  }
}
#endif
__attribute__((noinline)) static void hero_paint() { // in the current clip
  const char * s = (const char *)Console_GetEditLine();
  int y0 = hy0, h = hh;
  if (hm == HM_MATH) {
    focus_phase = 4;
#ifdef FLOWCE_KHICAS
    { // Bernard's selection: a soft box round the selected part's pieces
      int sa, sb;
      if (console_selection(&sa, &sb)) {
        int x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999;
        for (unsigned k = 0; k < HL->ops.size(); ++k) {
          const mi_op & o = HL->ops[k];
          if (o.pos < sa || o.pos >= sb) continue;
          // (a text's y is its baseline, h its ascent and descent: the faces' descent is about a quarter)
          const int t = o.code == MI_TEXT ? o.y - (o.h * 3 + 2) / 4 : o.y, b = o.code == MI_TEXT ? o.y + o.h / 4 : o.y + o.h;
          if (o.x < x0) x0 = o.x;
          if (t < y0) y0 = t;
          if (o.x + o.w > x1) x1 = o.x + o.w;
          if (b > y1) y1 = b;
        }
        if (x0 < x1) ui_rrect(0, hx + x0 - 2, hbase + y0 - 2, x1 - x0 + 4, y1 - y0 + 4, 4, UC_ACCSOFT, UC_BG);
      }
    }
#endif
    ui_math_draw(*HL, s, hero_lv, hx, hbase, 0, UC_INK, UC_BG, UC_ACC);
    focus_phase = 5;
#ifdef FLOWCE_TILOOK
    if (hcaret >= 0) ti_cursor(hx + HL->cx, hbase + HL->cy, HL->ch);
#else
    if (hcaret >= 0) ui_math_caret(*HL, hx, hbase, 0, UC_ACC);
#ifdef FLOWCE_KHICAS
    { // KhiCAS's 2D editor's panel: a hairline over it (as between the history's entries), the line's
      // text along its bottom as typed, with its parentheses, the caret and the selection: either one
      // can be read to edit. 12 px, a pixel between the letters (smaller, they touched); a long line
      // scrolled to keep the caret in view
      ui_fill(12, y0, UI_W - 24, 1, col(UC_LINE));
      const int n = strlen(s), w = ui_text_width(&ui_tr12, s, n) + n, b = SBOT - 8;
      const int c = hcaret >= 0 && hcaret <= n ? hcaret : n, cx = ui_text_width(&ui_tr12, s, c) + c;
      int x = HX, sa, sb;
      if (w > UI_W - 2 * HX) {
        x = UI_W / 2 - cx;
        if (x > HX) x = HX;
        if (x + w < UI_W - HX) x = UI_W - HX - w;
      }
      if (!console_selection(&sa, &sb) || sb > n) sa = sb = -1;
      if (sa < sb) {
        const int xa = x + ui_text_width(&ui_tr12, s, sa) + sa, xb = x + ui_text_width(&ui_tr12, s, sb) + sb;
        ui_rrect(0, xa - 2, b - 12, xb - xa + 3, 16, 3, UC_ACCSOFT, UC_BG);
      }
      for (int k = 0, xx = x; k < n; ++k)
        xx += ui_draw_glyph(&ui_tr12, (unsigned char)s[k], xx, b, ramp(UC_INK, k >= sa && k < sb ? UC_ACCSOFT : UC_BG), 0) + 1;
      if (hcaret >= 0) ui_fill(x + cx - 1, b - 11, 1, 14, col(UC_ACC));
    }
#else
    if (GT) { // as KhiCAS's 2D editor: the line's giac text under it, small (its end when too long)
      const int n = strlen(s), w = ui_text_width(&ui_tr9, s, n);
      ui_draw_text(&ui_tr9, s, n, w > UI_W - 2 * HX ? UI_W - HX - w : HX, hbase + HL->desc + GT - 2, ramp(UC_SUB, UC_BG), 0);
    }
#endif
#endif
    if (help_e >= 0) { // the command's description (it names the arguments as the boxes do), an example
      char d[72], ex[72];
      focus_entry_help(help_e, d, sizeof(d), ex, sizeof(ex));
      int b = y0 + h - 22;
      if (*d) help_line(&ui_tr10, d, b, UC_SUB, 0);
      if (*ex) help_line(&ui_tr10, ex, b + 14, UC_INK, "e.g.  ");
    }
  } else if (hm == HM_TEXT) {
#ifdef FLOWCE_KHICAS
    line1d_paint(s, y0);
#else
    ui_text(&ui_tr12, s, 12, y0 + h / 2 + 4, UC_INK, UC_BG, 0);
#endif
#ifndef FOCUS_CONSOLE // (the console's layout shows no answer large)
  } else if (hm == HM_RESULT) {
    const fent & e = E[NE - 1];
    const char * r = shown(Line[e.out].str);
    // the input over the answer, small and gray; under the answer its decimal value and forms, then
    // (the steps build) what to do with it next. (DeltaCE's card around it all, a frame and a rule
    // at its left, is gone: the user found the screen crowded.)
    const int RW = UI_W - 28, x0 = (UI_W - RW) / 2;
    int top = y0 + 8;
    if (e.in >= 0) {
      fitc c = fitted(Line[e.in].str, 4, RW, 36, MI_F_TIDY);
      if (!in_band(top - 2, top + c.a + c.d + 3)) ;
      else if (c.w > RW) { // too long even small: its start, clipped, "..." after it (it ran off the screen)
        const int dw = ui_text_width(&ui_tr10, "...", 3) + 4;
        ui_clip(x0, 0, x0 + RW - dw, UI_H);
        draw_math(Line[e.in].str, c, x0, top + c.a, UC_SUB, UC_BG, MI_F_TIDY);
        ui_noclip();
        ui_draw_text(&ui_tr10, "...", 3, x0 + RW - dw + 4, top + c.a, ramp(UC_SUB, UC_BG), 0);
      }
      else draw_math(Line[e.in].str, c, (UI_W - c.w) / 2, top + c.a, UC_SUB, UC_BG, MI_F_TIDY);
      top += c.a + c.d + 6;
    }
    const int na = act_n;
    const int ab = y0 + h - 7, cy = na ? ab - 21 : ab - 6; // the baselines of the action row and of the footer
    int bot = cy - 12; // above the forms chip (tall fractions ran into it)
    if (!in_band(top - 4, bot + 4)) ;
    else if (is_text(r)) ui_text_wrapped(r, top, bot, RW);
    else if (hero_matrix(r, top, bot, RW)) ;
    else {
      int anti = e.in >= 0 && is_antideriv(Line[e.in].str) && !console_form_check((const char *)Line[e.out].str);
      fitc c = fitted(r, HERO_LV, anti ? RW - 36 : RW, bot - top > 18 ? bot - top : 18, MI_F_IMPLDOT);
      int cw = anti ? ui_text_width(&ui_mu24, "+ ", -1) + ui_text_width(&ui_mi24, "C", -1) + 6 : 0;
      int x = (UI_W - c.w - cw) / 2, base = top + (bot - top - (c.a + c.d)) / 2 + c.a;
      if ((c.w > (anti ? RW - 36 : RW) || c.lv >= 5) && wrapped(r, anti ? RW - 36 : RW, bot - top, c.w > (anti ? RW - 36 : RW) ? UI_NSIZES : c.lv)) { // on several lines
        int bx = (UI_W - wl_w) / 2, b0 = top + (bot - top - wl_n * wl_h) / 2 + wl_a + 2; // (deep fractions of the last line reached the chips)
        for (int k = 0; k < wl_n; ++k) {
          const char * t = WB + wl_at[k];
          fitc lc = fitted(t, wl_lv, 600, 200, MI_F_IMPLDOT);
          draw_math(t, lc, bx + (k ? 10 : 0), b0 + k * wl_h, UC_INK, UC_BG, MI_F_IMPLDOT);
          if (k == wl_n - 1) { c = lc; x = bx + (k ? 10 : 0); base = b0 + k * wl_h; }
        }
      } else draw_math(r, c, x, base, UC_INK, UC_BG, MI_F_IMPLDOT);
      if (anti) {
        int cx = x + c.w + 6;
        cx += ui_draw_text(&ui_mu24, "+ ", -1, cx, base, ramp(UC_SUB, UC_BG), 0);
        ui_draw_text(&ui_mi24, "C", -1, cx, base, ramp(UC_SUB, UC_BG), 0);
      }
    }
    // the footer: the decimal value of an exact result, then the forms chip (the form shown;
    // F4 cycles them, main.cc console_cycle_form), centered together as in the prototype
    if (!in_band(cy - 12, cy + 5)) ;
    else if (!is_text(r)) {
      const char * fn = console_form_of((const char *)Line[e.out].str) ? console_form_name : "exact";
      if (fn[0] == 'e' && strchr(r, '.') && !r[strspn(r, "0123456789.-+e")]) fn = "decimal"; // 2.00927
      const char * ap = !strcmp((const char *)Line[e.out].str, console_approx_for) ? console_approx() : "";
      char abuf[40] = "";
      if (*ap) { strcpy(abuf, "\xe2\x89\x88 "); strncat(abuf, ap, sizeof(abuf) - 5); } // ≈ value
      int aw = *abuf ? ui_text_width(&ui_tr10, abuf, -1) + 12 : 0;
      const int cw2 = focus_chip(0, -1, cy, fn, "F4", 0, UC_BG);
#ifdef FLOWCE_STEPS
      // the steps of a derivative or an integral: a filled chip, the action of Enter (console.cc)
      const int sw = steps_input(e) ? focus_chip(0, -1, cy, "steps", "enter", 1, UC_BG) + 8 : 0;
      if (aw + cw2 + sw > UI_W - 16) { aw = 0; *abuf = 0; }
#else
      const int sw = 0;
#endif
      int x0 = (UI_W - aw - cw2 - sw) / 2, cx = x0 + aw;
      if (*abuf) ui_draw_text(&ui_tr10, abuf, -1, x0, cy, ramp(UC_SUB, UC_BG), 0);
      focus_chip(0, cx, cy, fn, "F4", 0, UC_BG);
      if (sw) focus_chip(0, cx + cw2 + 8, cy, "steps", "enter", act_sel < 0, UC_BG); // (soft while the action row has the keys: enter does the action selected)
    }
#ifdef FLOWCE_STEPS
    else if (steps_input(e)) { // a text answer with steps (no solution, does not exist): their chip alone
      const int sw = focus_chip(0, -1, cy, "steps", "enter", 1, UC_BG);
      focus_chip(0, (UI_W - sw) / 2, cy, "steps", "enter", 1, UC_BG);
    }
    // (DeltaCE) the action row: what the right arrow offers on this answer (console.cc), the
    // likeliest first, then "more" (the whole list). The right arrow selects the first (console.cc
    // Console_GetKey), left and right move, enter does it. Soft gray buttons as the menus' tiles,
    // the selected one blue, after a small right arrow (DeltaCE's outlined chips, the key in a box
    // and a line over them crowded the screen)
    act_y = na ? ab : 0;
    if (na && in_band(ab - 12, ab + 5)) {
      const short * ws = act_w;
      const char * const * act = act_lab;
      const int mw = ui_text_width(&ui_tb9, "more", -1) + 12;
      int w = 11 + mw;
      for (int k = 0; k < na; ++k) w += ws[k] + 6;
      int x = (UI_W - w) / 2;
      for (int k = 0; k < 4; ++k) ui_fill(x + k, ab - 7 + k, 1, 7 - 2 * k, col(UC_SUB)); // the right arrow
      x += 11;
      for (int k = 0; k <= na; ++k) {
        const int on = act_sel == k, bg = on ? UC_ACC : UC_TILE, bw = k < na ? ws[k] : mw;
        ui_rrect(0, x, ab - 11, bw, 15, 7, bg, UC_BG);
        ui_text(&ui_tb9, k < na ? act[k] : "more", x + 6, ab, on ? UC_ONACC : k < na ? UC_INK : UC_SUB, bg, 0);
        x += bw + 6;
      }
    }
#endif
#endif
  } else {
#ifdef FLOWCE_TILOOK
    ti_cursor(2, y0, 16); // as the OS's empty home screen: the cursor alone
    return;
#elif defined(FLOWCE_KHICAS)
    ui_fill(HX, y0 + 3, 2, 20, col(UC_ACC)); // KhiCAS's empty edit line: the caret alone
    (void)h;
    return;
#endif
    int m = y0 + h / 2 - 2, b = m + 20;
    // the prompt on the empty console only: not under the history, nor when a calculation starts
    // (its entry is in the history: painting it there cost 70 ms a calculation). (DeltaCE's tip
    // under it is gone: "2nd then down, on the steps: jump to the answer" puzzled the user.)
    if (NE) return;
    ui_text(&ui_tr12, "Type a calculation", UI_W / 2, m, UC_SUB, UC_BG, 1);
    int x = UI_W / 2 - 110; // the prototype's three hints: math templates, up history, down search
    x = key_hint(x, b, "math", "templates") + 12;
    x = key_hint(x, b, "^", "history") + 12;
    key_hint(x, b, "v", "search");
  }
}

static void hero_peek_paint(int y) { // history mode: the edit line, small, at the bottom
#ifdef FOCUS_CONSOLE
  { // (under the history, no key hints)
    const char * s = (const char *)Console_GetEditLine();
    if (s && *s && console_edit2d()) { fitc c = fitted(s, HERO_LV, W_IN, 40, MI_F_CALLBOX); draw_math(s, c, HX, y + 6 + c.a, UC_INK, UC_BG, MI_F_CALLBOX); }
    return;
  }
#endif
  ui_fill(10, y + 2, UI_W - 20, 1, col(UC_LINE));
  const char * s = (const char *)Console_GetEditLine();
  int b = y + 20;
  if (s && *s && console_edit2d()) { fitc c = fitted(s, 5, 230, 22, MI_F_CALLBOX); draw_math(s, c, 14, b, UC_SUB, UC_BG, MI_F_CALLBOX); }
  else { // how to reuse a calculation (B. Parisse looked for the way to paste an entry)
    int x = key_hint(14, b, "enter", "paste") + 12;
    x = key_hint(x, b, "<", "entry") + 10;
    key_hint(x, b, ">", "answer");
  }
  int w = ui_text(&ui_tb9, "back", UI_W - 12, b, UC_SUB, UC_BG, 2);
  arrow(UI_W - 12 - w - 9, b - 4, 0, UC_SUB);
}

// ------------------------------------------------------------------ status bar and F-key bar
// Both bars are redrawn only when what they show changes (each key would otherwise redraw them
// up to three times); full redraws pass force.
static int hist_sel = -1; // entry selected in the history, -1 in edit mode
// the status bar in 3 zones redrawn separately: mode label | message | 2nd/alpha chip, battery
enum { SZ_L = 112, SZ_R = 226 };
static char stat_l[32], stat_m[sizeof(smsg)];
static int stat_r = -1;
static const char * stat_view; // a full-screen view's label (focus_status_label), 0: the console's
static int stat_chip;          // the view shows the 2nd/alpha chip (the program editor types with them)

// text with extra letter spacing (the status label)
static void spaced_text(const ui_face * f, const char * s, int x, int base, const unsigned char * rp, int sp) {
  for (; *s; ++s) x += ui_draw_glyph(f, (unsigned char)*s, x, base, rp, 0) + sp;
}

// battery level 0-4: boot_GetBatteryStatus takes about 150 ms, during which a key is not seen, so it
// is read at startup, then when the calculator has been idle for a few seconds (focus_idle) at most
// once a minute (every few seconds, a quick key pressed then was lost), never while keys are handled
static int battery_lv = 4, battery_min = -1;
static void read_battery() {
#ifdef TICE
  const int m = rtc_Minutes;
  if (m == battery_min) return;
  battery_min = m;
  battery_lv = boot_GetBatteryStatus();
#endif
}

#ifdef FLOWCE_TILOOK
// the OS's battery icon (x 303-316, rows 2-23), green from the bottom, red when low
static void ti_battery(int lv) {
  ui_fill(307, 2, 6, 2, col(UC_HEADSUB)); ui_fill(304, 4, 12, 1, col(UC_HEADSUB));
  ui_fill(303, 5, 14, 19, col(UC_HEADSUB)); ui_fill(305, 6, 10, 16, col(UC_WHITE));
  int h = lv >= 4 ? 15 : lv > 0 ? lv * 15 / 4 : 2;
  ui_fill(307, 22 - h, 6, h, col(lv <= 1 ? UC_RED : UC_GREEN));
}
// words of s in the small font from x = 2 on baseline b, gap columns apart (its space is 2 wide)
static void ti_words(const char * s, int b, int gap, const unsigned char * rp) {
  int x = 2;
  for (const char * p = s, * q; *p; p = q) {
    while (*p == ' ') ++p;
    for (q = p; *q && *q != ' '; ++q) ;
    if (q > p) x += ui_draw_text(&ui_tr9, p, q - p, x, b, rp, 0) + gap;
  }
}
// as the OS's: its words in the small font, white on gray, 8 columns apart; a message on the
// second row; the battery (the 2nd/alpha state shows in the cursor, as on the OS)
static void ti_status(const char * buf, const char * mid, int lv) {
  ui_clip(0, 0, UI_W, SB);
  ui_fill(0, 0, UI_W, SB, col(UC_HEAD));
  ti_words(buf, 12, 8, ramp(UC_HEADINK, UC_HEAD));
  if (mid[0]) ti_words(mid + (mid[0] == 1), 26, 5, ramp(mid[0] == 1 ? UC_HEADSUB : UC_HEADINK, UC_HEAD));
  ti_battery(lv);
  ui_noclip();
}
#endif
static int fresh();
static void status_draw(int force) {
  if (!focus_on || focus_hold) return; // (the start screen: no status line over it, the idle redraw included)
  unsigned char ph = focus_phase;
  focus_phase = 12;
  char buf[sizeof(stat_l)];
  if (stat_view) { strncpy(buf, stat_view, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0; }
  else if (hist_sel >= 0) {
    strcpy(buf, "HISTORY  ");
    int n = hist_sel + 1, t = NE, k = strlen(buf);
    if (n >= 10) buf[k++] = '0' + n / 10;
    buf[k++] = '0' + n % 10; buf[k++] = ' '; buf[k++] = '/'; buf[k++] = ' ';
    if (t >= 10) buf[k++] = '0' + t / 10;
    buf[k++] = '0' + t % 10; buf[k] = 0;
#ifdef FLOWCE_TILOOK
  } else strcpy(buf, os_get_angle_unit() ? "NORMAL EXACT RADIAN MP" : "NORMAL EXACT DEGREE MP");
#elif defined(FLOWCE_KHICAS)
  } else { // KhiCAS's: the session's name, the angle, the syntax
    strncpy(buf, session_filename, 9); buf[9] = 0;
    strcat(buf, os_get_angle_unit() ? "  RAD  " : "  DEG  ");
    strcat(buf, console_python_mode() ? "PY" : "CAS");
  }
#else
  } else strcpy(buf, os_get_angle_unit() ? "RAD    EXACT" : "DEG    EXACT");
#endif
  // a view types letters directly (the command search locks alpha): no 2nd/alpha chip there
  int fl = stat_view && !stat_chip ? 0 : os_key_flags() & 15, lv = battery_lv, r = fl | lv << 4;
  // the middle: a message, else the modes go on as on a TI ("SIMPLIFY OFF", mode's setting)
  const char * mid = smsg[0] || stat_view || answer_simplify_on ? smsg : "\1SIMPLIFY OFF";
#ifdef FLOWCE_KHICAS
  char clk[8]; // KhiCAS's clock (14h05), when nothing else is said there
  if (!mid[0]) {
    const int h = rtc_Hours, m = rtc_Minutes;
    clk[0] = 2; clk[1] = '0' + h / 10; clk[2] = '0' + h % 10; clk[3] = 'h'; clk[4] = '0' + m / 10; clk[5] = '0' + m % 10; clk[6] = 0;
    mid = clk;
  }
#endif
#if defined(FLOWCE_TILOOK) && defined(FLOWCE_STEPS)
  // the answer has steps: said on the bar's second row, as the OS's hints ("PRESS + FOR ...")
  if (!mid[0] && !stat_view && hist_sel < 0 && fresh() && steps_input(E[NE - 1])) mid = "\1PRESS ENTER FOR STEPS";
#endif
  int dl = force || strcmp(buf, stat_l), dm = force || strcmp(mid, stat_m), dr = force || r != stat_r;
  if (!dl && !dm && !dr) { focus_phase = ph; return; }
#ifdef FLOWCE_TILOOK
  strcpy(stat_l, buf); strcpy(stat_m, mid); stat_r = r;
  ti_status(buf, mid, lv);
  focus_phase = ph;
  return;
#endif
  focus_phase = 13;
  if (dl) {
    strcpy(stat_l, buf);
    ui_clip(0, 0, SZ_L, SB);
    ui_fill(0, 0, SZ_L, SB, col(UC_HEAD));
    spaced_text(&ui_tb9, buf, 8, 12, ramp(UC_HEADSUB, UC_HEAD), 1);
  }
  if (dm) {
    strcpy(stat_m, mid);
    ui_clip(SZ_L, 0, SZ_R, SB);
    ui_fill(SZ_L, 0, SZ_R - SZ_L, SB, col(UC_HEAD));
    if (mid[0] == 1) spaced_text(&ui_tb9, mid + 1, SZ_L + 4, 12, ramp(UC_HEADSUB, UC_HEAD), 1);
    else if (mid[0] == 2) ui_text(&ui_tb9, mid + 1, (SZ_L + SZ_R) / 2, 12, UC_HEADSUB, UC_HEAD, 1); // (the clock)
    else if (mid[0]) ui_text(&ui_tb9, mid, (SZ_L + SZ_R) / 2, 12, UC_HEADINK, UC_HEAD, 1);
  }
  if (dr) {
    stat_r = r;
    ui_clip(SZ_R, 0, UI_W, SB);
    ui_fill(SZ_R, 0, UI_W - SZ_R, SB, col(UC_HEAD));
    if (fl & 3) { // 2nd / alpha chip
      const char * t = (fl & 1) ? "2nd" : (fl & 4) ? ((fl & 8) ? "a-lock" : "A-LOCK") : ((fl & 8) ? "a" : "A");
      int w = ui_text_width(&ui_tb9, t, -1) + 10, c = (fl & 1) ? UC_BLUE : UC_GREEN, x = UI_W - 34 - w;
      ui_rrect(0, x, 2, w, 12, 4, c, UC_HEAD);
      ui_text(&ui_tb9, t, x + w / 2, 11, UC_WHITE, c, 1);
    }
    else { // the app's name and version by the battery (the 2nd/alpha chip takes its place)
#ifdef FLOWCE_KHICAS // (KhiCAS + Flow: the name alone, its version on the start screen)
      int x = UI_W - 30 - ui_text_width(&ui_tb9, "KhiCAS+Flow", -1);
      x += ui_text(&ui_tb9, "KhiCAS+", x, 12, UC_HEADSUB, UC_HEAD, 0);
      ui_text(&ui_tb9, "Flow", x, 12, UC_HEADINK, UC_HEAD, 0);
#else
      const int vw = ui_text_width(&ui_tr9, "v" FLOWCE_VERSION, -1) + 3;
      int x = UI_W - 30 - vw - ui_text_width(&ui_tb9, "FlowCE", -1);
      x += ui_text(&ui_tb9, "Flow", x, 12, UC_HEADSUB, UC_HEAD, 0);
      x += ui_text(&ui_tb9, "CE", x, 12, UC_HEADINK, UC_HEAD, 0);
      ui_text(&ui_tr9, "v" FLOWCE_VERSION, x + 3, 12, UC_HEADSUB, UC_HEAD, 0);
#endif
    }
    int bx = UI_W - 24; // battery
    ui_rframe(0, bx, 4, 15, 8, 2, UC_HEADSUB, UC_HEAD);
    ui_fill(bx + 15, 6, 1, 4, col(UC_HEADSUB));
    ui_fill(bx + 2, 6, lv > 0 ? (lv * 11 + 3) / 4 : 1, 4, col(lv <= 1 ? UC_ACC : UC_HEADSUB));
  }
  ui_noclip();
  focus_phase = ph;
}
extern "C" void focus_status(void) { status_draw(0); }
void focus_status_label(const char * s) { stat_view = s; stat_chip = 0; status_draw(0); }
void focus_status_view(const char * s, int chip) { stat_view = s; stat_chip = chip; status_draw(0); }

// a TI-83 Premium CE's trig key (it has no cos or tan keys): the six functions on a strip over the key
// bar, a digit picks one, enter sin, as KhiCAS's 83 build (k_csdk.c getkey; 0: none); the bar's
// pixels put back after, whatever screen is under it
extern "C" int focus_trig(void) {
  static const char * const fn[6] = {"sin", "cos", "tan", "asin", "acos", "atan"};
  static const int keys[6] = {KEY_CHAR_SIN, KEY_CHAR_COS, KEY_CHAR_TAN, KEY_CHAR_ASIN, KEY_CHAR_ACOS, KEY_CHAR_ATAN};
  unsigned char * fb = ui_fb + SBOT * UI_W, * keep = (unsigned char *)malloc(UI_W * MB);
  if (keep) memcpy(keep, fb, UI_W * MB);
  ui_clip(0, SBOT, UI_W, UI_H);
  ui_fill(0, SBOT, UI_W, MB, col(UC_BAR));
  for (int i = 0; i < 6; ++i) { // "1 sin" centered in each sixth
    const char d[2] = {(char)('1' + i), 0};
    const int dw = ui_text_width(&ui_tb10, d, 1), fw = ui_text_width(&ui_tr10, fn[i], -1), x = 27 + 53 * i - (dw + 4 + fw) / 2;
    ui_draw_text(&ui_tb10, d, 1, x, SBOT + 15, ramp(UC_ACC, UC_BAR), 0);
    ui_draw_text(&ui_tr10, fn[i], -1, x + dw + 4, SBOT + 15, ramp(UC_BARINK, UC_BAR), 0);
  }
  ui_noclip();
  int k;
  for (;;) {
    GetKey(&k);
    if (k == KEY_CTRL_EXIT || k == KEY_CTRL_AC || k == KEY_CTRL_QUIT) { k = 0; break; }
    if (k == KEY_CTRL_EXE) { k = KEY_CHAR_SIN; break; }
    if (k >= KEY_CHAR_1 && k < KEY_CHAR_1 + 6) { k = keys[k - KEY_CHAR_1]; break; }
  }
  if (keep) { memcpy(fb, keep, UI_W * MB); free(keep); }
  return k;
}

extern "C" void focus_status_msg(const char * msg) {
  char m[sizeof(smsg)];
  if (!msg || !strcmp(msg, session_filename)) m[0] = 0;
  else { strncpy(m, msg, sizeof(m) - 1); m[sizeof(m) - 1] = 0; }
  if (!strcmp(m, smsg)) return;
  strcpy(smsg, m);
  status_draw(0);
}

// The standard layer is the prototype's: an icon and a word per key (algebra, calculus, trig,
// symbols or forms, more), the menus being Focus popovers (focus_menu.cc); 2nd and alpha show
// KhiCAS's own menus, as text. (The IC_* icons are listed in focus.h.)
#define P16(a, b) X + (int)((a) * 16), Y + (int)((b) * 16)
// the prototype's icons, strokes in a 16 x 16 box centered at x, cy
void focus_icon(int ic, int x, int cy, int bank, int c, int bg) {
  const unsigned char * r = ui_ramp(bank, c, bg);
  int X = (x - 8) * 16, Y = (cy - 8) * 16, th = 22;
  switch (ic) {
  case IC_X2: {
    mi_layout L;
    mi_build("x^2", 3, -1, ui_math_metrics(6, 0), L);
    ui_math_draw(L, "x^2", 6, x - L.width / 2, cy + 4, bank, c, bg, c);
  } break;
  case IC_INT: {
    int q[] = {P16(10, 2.5), P16(8.6, 1.3), P16(7.1, 2.1), P16(6.8, 4), P16(6.2, 12), P16(5.9, 14.1), P16(4.4, 14.9), P16(3, 13.5)};
    ui_poly16(q, 8, th, r);
  } break;
  case IC_WAVE: { // a period of sine: 8 - 4.5 sin(2 pi i / 14), 1/16 px
    static const unsigned char sy[15] = {128, 97, 72, 58, 58, 72, 97, 128, 159, 184, 198, 198, 184, 159, 128};
    int q[30];
    for (int k = 0; k < 15; ++k) { q[2 * k] = X + (1 + k) * 16; q[2 * k + 1] = Y + sy[k]; }
    ui_poly16(q, 15, th, r);
  } break;
  case IC_PI: { // the math font's pi
    const ui_glyph * g = ui_glyph_of(&ui_mu17, 0x3c0);
    if (g) ui_draw_glyph(&ui_mu17, 0x3c0, x - g->adv / 2, cy + 5, r, 0);
  } break;
  case IC_FORMS: {
    int a[] = {P16(2, 5.5), P16(13, 5.5), P16(10.5, 3)}, b[] = {P16(14, 10.5), P16(3, 10.5), P16(5.5, 13)};
    ui_poly16(a, 3, th, r); ui_poly16(b, 3, th, r);
  } break;
  case IC_MORE:
    for (int k = 0; k < 3; ++k) ui_rrect(bank, x - 7 + 5 * k, cy - 1, 3, 3, 1, c, bg);
    break;
  case IC_SEARCH: { // a circle of radius 4.2 around (7, 7) and a handle
    static const signed char cx[13] = {67, 61, 45, 22, -2, -27, -48, -63, -67, -59, -42, -19, 67}, cy2[13] = {0, 25, 47, 63, 67, 62, 45, 23, -2, -31, -52, -64, 0};
    int q[26];
    for (int k = 0; k < 13; ++k) { q[2 * k] = X + 112 + cx[k]; q[2 * k + 1] = Y + 112 + cy2[k]; }
    ui_poly16(q, 13, th, r);
    int h[] = {P16(10.2, 10.2), P16(14, 14)};
    ui_poly16(h, 2, th + 4, r);
  } break;
  }
}
#undef P16

// a chip (exact F4, steps enter): a word and its key in a soft pill, or a filled one (on: what
// enter does); its left edge at x (x < 0: its width only), the text's baseline at cy; its width
int focus_chip(int bank, int x, int cy, const char * w, const char * k, int on, int bg) {
  const int c = on ? UC_ACC : UC_ACCSOFT, wd = ui_text_width(&ui_tb9, w, -1) + ui_text_width(&ui_tb9, k, -1) + 20;
  if (x >= 0) {
    ui_rrect(bank, x, cy - 10, wd, 13, 6, c, bg);
    const int w1 = ui_draw_text(&ui_tb9, w, -1, x + 6, cy, ui_ramp(bank, on ? UC_ONACC : UC_ACC, c), 0);
    ui_draw_text(&ui_tb9, k, -1, x + 12 + w1, cy, ui_ramp(bank, on ? UC_ACCSOFT : UC_SUB, c), 0);
  }
  return wd;
}
static int forms_key(); // F4 shows forms (a result is selected, or shown large)
static const char * const tab_word[5] = {"algebra", "calculus", "trig", "symbols", "more"};
enum { LB = SB == 30 ? 12 : 15 }; // the labels' baseline under SBOT (TI look: the small font's)
static const unsigned char tab_icon[5] = {IC_X2, IC_INT, IC_WAVE, IC_PI, IC_MORE};

// (DeltaCE) an open tab: the card above it (focus_tab_card) and the tab are one shape, their rim
// and hairline going around both, rounded inward where they meet; at the card's side the card's
// corner is square and its side runs down into the tab. Without a card, a box on the bar.
static int tab_c0, tab_c1; // the card's columns [c0, c1); c1 <= c0: none
void focus_tab_card(int c0, int c1) { tab_c0 = c0; tab_c1 = c1; }
void focus_tab_open_box(int i) {
  enum { RF = 4 }; // the inner corners' radius
  const int cx = 32 + 64 * i, y1 = UI_H - 1; // the tab: rows [SBOT, y1)
  const unsigned char W = ui_col(1, UC_CARD), L = ui_col(1, UC_LINE);
  int x0 = cx - 32, x1 = cx + 32;
  ui_clip(0, SBOT + 1, UI_W, UI_H);
  ui_fill(cx - 32, SBOT + 1, 64, MB - 1, ui_col(0, UC_BAR)); // its key's place, dimmed as the bar
  if (tab_c1 <= tab_c0) {
    ui_rrect(1, x0 + 1, SBOT + 2, 62, y1 - SBOT - 2, 6, UC_CARD, UC_DIMBAR);
    ui_rframe(1, x0 + 2, SBOT + 3, 60, y1 - SBOT - 4, 5, UC_LINE, UC_CARD);
    ui_clip(cx - 32, SBOT + 1, cx + 32, UI_H);
    return;
  }
  const int fl = x0 < tab_c0 + 8 + RF, fr = x1 > tab_c1 - 8 - RF; // at the card's side
  if (fl) x0 = tab_c0;
  if (fr) x1 = tab_c1;
  ui_clip(0, SBOT, UI_W, UI_H);
  ui_rrect(1, x0, SBOT - 12, x1 - x0, y1 - SBOT + 12, 6, UC_CARD, UC_DIMBAR);
  ui_clip(0, SBOT + RF, UI_W, UI_H);
  ui_rframe(1, x0 + 1, SBOT - 12, x1 - x0 - 2, y1 - SBOT + 11, 5, UC_LINE, UC_CARD);
  ui_clip(0, SBOT - 8, UI_W, UI_H);
  const int a = fl ? x0 + 2 : x0 - RF, b = fr ? x1 - 2 : x1 + RF;
  ui_fill(a, SBOT - 2, b - a, 2, W); // the card's hairline over the opening
  for (int s = 0; s < 2; ++s) { // its left side, its right side
    const int e = s ? x1 : x0;
    if (s ? fr : fl) { // the card's corner made square, its rim and hairline going on down
      const int c = s ? e - 5 : e, d = s ? e - 8 : e;
      ui_fill(c, SBOT - 8, 5, 8, W); ui_fill(d, SBOT - 5, 8, 5, W);
      ui_fill(s ? e - 2 : e + 1, SBOT - 8, 1, 8 + RF, L);
    } else { // the inner corner: the bar's corner rounded, the hairline's arc around it
      ui_fillet(1, s ? e : e - RF, SBOT, RF, s ? 3 : 2, UC_CARD, UC_DIMBAR);
      const int fx = s ? e - 2 : e + 2 - 2 * (RF + 2); // the arc: a frame's corner, the rest clipped away
      ui_clip(s ? e - 2 : e - RF, SBOT - 2, s ? e + RF : e + 2, SBOT + RF);
      ui_rframe(1, fx, SBOT - 2, 2 * (RF + 2), 2 * (RF + 2), RF + 2, UC_LINE, UC_CARD);
      ui_clip(0, SBOT - 8, UI_W, UI_H);
    }
  }
  ui_clip(cx - 32, SBOT + 1, cx + 32, UI_H);
}
// the tab of F-key i in the standard layer; on: its popover is open (drawn bright, bank 1)
void focus_tab(int i, int on, int bank) {
#ifdef FLOWCE_TILOOK
  { // the label in small gray letters; its menu open: white on black
    const char * w = i == 3 && forms_key() ? "forms" : tab_word[i];
    int cx = 32 + 64 * i, lw = ui_text_width(&ui_tr9, w, -1);
    ui_clip(cx - 32, SBOT, cx + 32, UI_H);
    ui_fill(cx - 32, SBOT, 64, MB, ui_col(bank, UC_BAR));
    if (on) ui_fill(cx - lw / 2 - 3, SBOT, lw + 6, MB, ui_col(bank, UC_INK));
    ui_draw_text(&ui_tr9, w, -1, cx - lw / 2, SBOT + LB, ui_ramp(bank, on ? UC_WHITE : UC_BARINK, on ? UC_INK : UC_BAR), 0);
    ui_noclip();
    return;
  }
#endif
  int cx = 32 + 64 * i, by = SBOT + 15, fm = i == 3 && forms_key();
  const char * w = fm ? "forms" : tab_word[i];
  if (on) focus_tab_open_box(i);
  else {
    ui_clip(cx - 32, SBOT + 1, cx + 32, UI_H);
    ui_fill(cx - 32, SBOT + 1, 64, MB - 1, ui_col(bank, UC_BAR));
  }
  const ui_face * f = on ? &ui_tb10 : &ui_tr10;
  int bg = on ? UC_CARD : UC_BAR, lw = ui_text_width(f, w, -1), x0 = cx - (16 + lw) / 2 - on; // (on: the ink centered in the tab)
  focus_icon(fm ? IC_FORMS : tab_icon[i], x0 + 7, by - 4, bank, UC_ACC, bg);
  ui_draw_text(f, w, -1, x0 + 16, by, ui_ramp(bank, on ? UC_ACC : UC_BARINK, bg), 0);
  ui_noclip();
}

static int bar_keyflag;
static char bar_sig[100];
static void bar_draw(int keyflag, int force) {
  unsigned char ph = focus_phase;
  focus_phase = 10;
  bar_keyflag = keyflag;
  int layer = keyflag == 1 ? 1 : (keyflag & 0xc) ? 2 : 0;
  char lab[5][20], sig[sizeof(bar_sig)];
  int k = 0;
  sig[k++] = '0' + layer;
#ifdef FLOWCE_KHICAS
  const int words = 1; // KhiCAS: every layer's labels are its menus' names
#else
  const int words = layer;
#endif
  if (!words) sig[k++] = '0' + forms_key();
  else for (int i = 0; i < 5; ++i) { // labels without the padding of the classic bar
    const char * p = console_fkey_label(layer, i);
    while (*p == ' ') ++p;
    int n = strlen(p);
    while (n && p[n - 1] == ' ') --n;
    if (n > 19) n = 19;
    memcpy(lab[i], p, n); lab[i][n] = 0;
    if (k + n + 2 < (int)sizeof(sig)) { memcpy(sig + k, lab[i], n); k += n; sig[k++] = '|'; }
  }
  sig[k] = 0;
  if (!force && !strcmp(sig, bar_sig)) { focus_phase = ph; return; }
  // the plain layer where only the forms tab changed (an answer came or went): that tab alone, over
  // the bar as it is (the five tabs and their icons were a tenth of an enter)
  const int one = !force && !layer && bar_sig[0] == '0' && bar_sig[1] && !bar_sig[2];
  strcpy(bar_sig, sig);
  focus_phase = 11;
  int band = ui_band_open(MB) >= MB; // no blank frame when the labels change
  if (band) { ui_band_begin(SBOT, UI_H); if (one) ui_band_load(); }
  ui_clip(0, SBOT, UI_W, UI_H);
  if (one) focus_tab(3, 0, 0);
  else if (!words) {
    ui_fill(0, SBOT, UI_W, MB, col(UC_BAR));
    ui_fill(0, SBOT, UI_W, 1, col(UC_BARLINE));
    for (int i = 0; i < 5; ++i) focus_tab(i, 0, 0);
  } else {
    ui_fill(0, SBOT, UI_W, MB, col(UC_BAR));
    ui_fill(0, SBOT, UI_W, 1, col(UC_BARLINE));
    int fg = layer == 1 ? UC_BLUE : layer ? UC_GREEN : UC_BARINK;
    for (int i = 0; i < 5; ++i) {
      if (i == 2 && focus_revealing()) focus_wave_landed(); // (the start screen's wave: it fades into the word)
      ui_text(&ui_tr10, lab[i], 32 + 64 * i, SBOT + LB, fg, UC_BAR, 1);
    }
  }
  ui_noclip();
  if (band) {
#ifdef FLOWCE_TILOOK
    if (focus_revealing()) focus_reveal_bar(0);
#else
    if (focus_revealing()) focus_reveal_bar(!words); // (after the start screen: the bar comes in from the trig tab)
#endif
    ui_band_end();
  }
  ui_band_close();
  focus_phase = ph;
}
void focus_bar(int keyflag) { bar_draw(keyflag, 0); }
// where the start screen's wave lands (focus_splash_exit): the trig tab's icon; words on the bar (KhiCAS
// + Flow, the TI look): the middle
void focus_wave_spot(int & x, int & y) {
#if defined FLOWCE_KHICAS || defined FLOWCE_TILOOK
  x = 160; y = SBOT + LB - 4;
#else
  x = 160 - (16 + ui_text_width(&ui_tr10, tab_word[2], -1)) / 2 + 7; y = SBOT + 11; // (focus_tab's icon)
#endif
}

// the bar as 5 text tabs (the command search's categories), tab on drawn as an open menu's tab
void focus_bar_tabs(const char * const * labels, int on) {
  int band = ui_band_open(MB) >= MB;
  if (band) ui_band_begin(SBOT, UI_H);
  ui_clip(0, SBOT, UI_W, UI_H);
  ui_fill(0, SBOT, UI_W, MB, col(UC_BAR));
  ui_fill(0, SBOT, UI_W, 1, col(UC_BARLINE));
  for (int i = 0; i < 5; ++i) {
#ifdef FLOWCE_TILOOK
    int cx = 32 + 64 * i, bg = i == on ? UC_INK : UC_BAR;
    if (i == on) ui_fill(cx - ui_text_width(&ui_tr9, labels[i], -1) / 2 - 3, SBOT, ui_text_width(&ui_tr9, labels[i], -1) + 6, MB, col(UC_INK));
    ui_text(&ui_tr9, labels[i], cx, SBOT + LB, i == on ? UC_WHITE : UC_BARINK, bg, 1);
#else
    int cx = 32 + 64 * i, bg = i == on ? UC_ACCSOFT : UC_BAR;
    if (i == on) ui_rrect(0, cx - 30, SBOT + 3, 60, MB - 5, 6, UC_ACCSOFT, UC_BAR);
    ui_text(i == on ? &ui_tb10 : &ui_tr10, labels[i], cx, SBOT + 15, i == on ? UC_ACC : UC_BARINK, bg, 1);
#endif
  }
  ui_noclip();
  if (band) ui_band_end();
  ui_band_close();
  bar_sig[0] = 0; // the console's own bar is drawn again by the next bar_draw
}

// the program editor's bar (focus_edit.cc): its own words in the plain layer; 2nd and alpha show
// KhiCAS's menus, as on the console
void focus_bar_editor(const char * const * labels, int keyflag) {
  if (keyflag == 1 || (keyflag & 0xc)) bar_draw(keyflag, 0);
  else focus_bar_tabs(labels, -1);
}

// ------------------------------------------------------------------ the stage
// A model (what the stage shows) is computed first; painting rows draws whatever intersects them.
// Repaints go through the RAM strip (ui_band_*), so the screen never shows a blank frame:
// typing repaints the expression's rows, a move in the history the entries whose selection
// changed, and a scroll moves the pixels (memmove, gliding in steps) and paints the rows uncovered.
struct model { int hist, sel, selout, col_n, col_h, scroll, hero_y, ll; };
static model M, PM = {0, -1, 0, 0, 0, 0, 0, -1}; // the model, the one on screen (ll = -1: none)

static void stage_paint(int y0, int y1) { // rows [y0, y1) of the stage, in the current band
  ui_clip(0, y0, UI_W, y1);
  ui_fill(0, y0, UI_W, y1 - y0, col(UC_BG));
  int bot = M.hist ? SBOT : M.hero_y, yy = ST + TOP - M.scroll;
  for (int k = 0; k < M.col_n; ++k) {
    const fent & e = E[k];
    if (yy + e.h > y0 && yy < y1 && yy < bot) {
      ui_clip(0, y0 > ST ? y0 : ST, UI_W, y1 < bot ? y1 : bot);
      draw_entry(e, yy, k == M.sel, M.selout);
    }
    yy += e.h;
  }
  if (M.hist) {
    if (yy < y1) { ui_clip(0, y0 > yy ? y0 : yy, UI_W, y1); hero_peek_paint(yy); }
  } else if (M.hero_y < y1) {
    ui_clip(0, y0 > M.hero_y ? y0 : M.hero_y, UI_W, y1);
    hero_paint();
  }
  ui_noclip();
}

static void (*stage_over)(int, int); // (focus_repaint_over) a card drawn over each band
static void stage_rows(int y0, int y1) { // repaints rows [y0, y1) through the strip
  if (y0 < ST) y0 = ST;
  if (y1 > SBOT) y1 = SBOT;
  if (y0 >= y1) return;
  int rows = ui_band_open(64);
  if (!rows) { stage_paint(y0, y1); if (stage_over) stage_over(y0, y1); return; } // no memory: directly
  for (int b = y0; b < y1; b += rows) {
    int e = b + rows < y1 ? b + rows : y1;
    ui_band_begin(b, e);
    unsigned char ph = focus_phase;
    focus_phase = 30;
    stage_paint(b, e);
    if (stage_over) stage_over(b, e);
    focus_phase = 31;
    ui_band_end();
    focus_phase = ph;
    key_latch(); // (a key typed during a repaint of the stage, 0.3 s after a menu, is kept)
  }
}

static int entry_top(int k) { int y = ST + TOP - M.scroll; for (int i = 0; i < k; ++i) y += E[i].h; return y; }

// The screen still shows the Focus stage: it only uses palette entries >= 128, every other
// KhiCAS screen (menus, graphs, the editor) only < 128.
static int screen_is_ours() { // a grid of 6 x 6 points: a message box over the stage hits some
  for (int y = 3; y < UI_H; y += 46)
    for (int x = 3; x < UI_W; x += 62)
      if (ui_fb[y * UI_W + x] < 128) return 0;
  return 1;
}
#ifdef FLOWCE_TILOOK
// getkey, about twice a second at the console: the cursor blinks, as on the OS (its rows only)
extern "C" void focus_blink(void) {
  if (focus_hold || cur_y1 <= cur_y0 || M.hist || PM.ll != Last_Line || !screen_is_ours()) return;
  cur_on = !cur_on;
  stage_rows(cur_y0, cur_y1);
}
#endif

// Calculating: enter on a long calculation left the prompt ("Type a calculation") on screen for
// seconds, no sign of work (the user, 2026-10-07). While giac works, its control_c checks call
// focus_busy_tick (main.cc sets giac::control_c_hook): after 0.4 s the prompt becomes
// "Calculating" over three dots lit in turn, 4 a second. A quick answer shows nothing. The steps'
// waiting screen (focus_steps.cc) has the dots at once, at its row.
// The time of the next frame, not the frame of the elapsed time: (t >> 13) % 3 in 32 bits was a
// remainder loop in the OS at every 8th check (0.3% of a calculation).
static long busy_next = -1; // clock() (32768 Hz) when the dots change next; -1: no calculation
static signed char busy_fr;
static int busy_y; // the dots' top row, 0 under the prompt
void focus_busy(int on) { // on > 1: the dots' top row
#ifdef TICE
  busy_next = on ? (long)(clock)() + (on > 1 ? 0 : 13107) : -1; // 0.4 s ((clock): giac's first.h makes clock() 0)
  busy_fr = on > 1 ? 2 : -1;
  busy_y = on > 1 ? on : 0;
#endif
}
bool focus_busy_tick() {
#ifdef TICE
  static unsigned char calls;
  if (busy_next < 0 || (++calls & 7)) return false; // the clock every 8 checks (it cost 3% of a sum)
  long t = (long)(clock)();
  if (t < busy_next) return false;
  busy_next = t + 8192; // 4 frames a second
  int fr = busy_fr < 0 || busy_fr == 2 ? 0 : busy_fr + 1;
#ifdef FOCUS_CONSOLE
  // the console's layout: the three dots on the edit line, under the history (the bar untouched)
  const int b = (busy_y ? busy_y + 9 : hy0 + 21) < SBOT ? (busy_y ? busy_y + 9 : hy0 + 21) : SBOT - 2, x0 = busy_y ? UI_W / 2 - 15 : HX + 2;
#else
  int m = hy0 + hh / 2 - 2, b = busy_y ? busy_y + 9 : m + 20; // where hero_paint wrote the prompt
  const int x0 = UI_W / 2 - 15;
#endif
  if (!screen_is_ours() || (busy_fr < 0 && (hm != HM_HINT || M.hist))) { busy_next = -1; return false; } // (a program draws)
#ifdef FOCUS_CONSOLE
  ui_clip(0, ST, UI_W, SBOT);
#else
  if (busy_fr < 0) {
    ui_noclip();
    ui_fill(0, m - 18, UI_W, b + 10 - (m - 18), col(UC_BG)); // the prompt and its key hints
    ui_text(&ui_tr12, "Calculating", UI_W / 2, m, UC_SUB, UC_BG, 1);
  }
#endif
  for (int k = 0; k < 3; ++k) ui_rrect(0, x0 + 12 * k, b - 9, 6, 6, 3, k == fr ? UC_ACC : UC_LINE, UC_BG);
#ifdef FOCUS_CONSOLE
  ui_noclip();
#endif
  busy_fr = (signed char)fr;
#endif
  return false;
}

#ifdef FLOWCE_KHICAS
static int kh_y; // (compute_model) the editor panel's top, 0: no panel (an empty line)
#endif
static __attribute__((noinline)) void compute_model() {
  focus_phase = 20;
  scan();
  focus_phase = 6;
  int cl = console_caret() < 0 ? Start_Line + Cursor.y : -1; // a history line, or -1
  M.hist = cl >= 0 && cl < Last_Line && NE > 0;
  const char * s = (const char *)Console_GetEditLine();
  if (s && *s) hero_last = 0;
  int show_last = !TOP && !M.hist && hero_last && NE && (!s || !*s); // (TI look: never)
  M.col_n = show_last ? NE - 1 : NE;
  int y = 0;
  for (int k = 0; k < M.col_n; ++k) y += E[k].h;
  M.col_h = y;
  M.sel = M.hist ? entry_of_line(cl) : -1; M.selout = 0;
  if (M.hist) { act_y = 0; act_sel = -1; } // (the answer shown large went into the history)
  if (M.sel >= 0) M.selout = cl != E[M.sel].in;
  hist_sel = M.sel;
  if (M.hist) {
    int top = 0;
    for (int k = 0; k < M.sel; ++k) top += E[k].h;
    int bot = top + E[M.sel].h, view = SH - PEEK;
#ifdef FOCUS_CONSOLE
    // as the OS and KhiCAS: the screen stays as it was; it scrolls only to show the entry selected
    if (!PM.hist) hscroll = PM.scroll;
    if (top < hscroll) hscroll = top;
    if (TOP + bot > hscroll + SH) hscroll = TOP + bot - SH;
    (void)view;
#else
    if (!PM.hist) hscroll = M.col_h + PEEK - SH;
    if (top < hscroll + 4) hscroll = top - 4;
    if (bot > hscroll + view) hscroll = bot - view;
    int lo = M.col_h + PEEK - SH < -4 ? M.col_h + PEEK - SH : -4, hi = M.col_h + PEEK - SH;
    if (hscroll > hi) hscroll = hi;
    if (hscroll < lo) hscroll = lo;
#endif
    M.scroll = hscroll;
  } else {
#ifdef FOCUS_CONSOLE
    // as the OS and KhiCAS: the history, the edit line under it, scrolled up when they do not fit
    int eh = SB == 30 ? 16 : 26;
    if (s && *s && console_edit2d()) { fitc c = fitted(s, HERO_LV, W_IN, SH, MI_F_CALLBOX); eh = c.a + c.d + GT; }
#ifdef FLOWCE_KHICAS
    else if (s && *s && focus_line1d()) eh = line1d_h(s);
    l1_shown = s && *s && focus_line1d() ? eh : -1;
#endif
    M.scroll = TOP + M.col_h + eh + 2 > SH ? TOP + M.col_h + eh + 2 - SH : 0;
#ifdef FLOWCE_KHICAS
    if (s && *s && console_edit2d()) { // KhiCAS's 2D editor: a panel at the bottom, the history above it
      if (!HL) HL = new mi_layout;
      hero_lv = ui_math_refit(s, strlen(s), console_caret(), HERO_LV, hero_lv, W_IN, SH - KPT - KPB, MI_F_CALLBOX, *HL);
      kh_y = kh_top(*HL);
      M.scroll = TOP + M.col_h > kh_y - ST ? TOP + M.col_h - (kh_y - ST) : 0;
    } else kh_y = 0;
#endif
#else
    M.scroll = M.col_n ? M.col_h - (E[M.col_n - 1].outh + 12) : 0;
    if (M.col_n && E[M.col_n - 1].out < 0) M.scroll = M.col_h - (E[M.col_n - 1].inh + 12);
#endif
  }
  M.hero_y = ST + TOP + M.col_h - M.scroll;
  if (!M.hist && M.hero_y < ST) M.hero_y = ST;
#ifdef FLOWCE_KHICAS
  if (!M.hist && kh_y) M.hero_y = kh_y;
#endif
  M.ll = Last_Line;
}

// the stage content moves up by d rows (down if d < 0): the pixels are moved, the rows uncovered
// painted; a long scroll glides in 2 steps
static void scroll_stage(int from, int to) {
  int d = to - from;
  int steps = d > 40 || d < -40 ? 2 : 1;
  static const unsigned char pct[2] = {60, 100};
  int cur = from;
  for (int i = 0; i < steps; ++i) {
    int nxt = steps == 1 ? to : from + d * pct[i] / 100, dd = nxt - cur;
    M.scroll = nxt;
    if (dd >= SH / 2 || dd <= -SH / 2) stage_rows(ST, SBOT);
    else if (dd > 0) {
      memmove(ui_fb + ST * UI_W, ui_fb + (ST + dd) * UI_W, (SH - dd) * UI_W);
      stage_rows(SBOT - dd, SBOT);
    } else if (dd < 0) {
      memmove(ui_fb + (ST - dd) * UI_W, ui_fb + ST * UI_W, (SH + dd) * UI_W);
      stage_rows(ST, ST - dd);
    }
    cur = nxt;
  }
}

bool focus_hold; // the start screen stays while the session loads (it painted half a console)
void focus_disp(int mode) {
  if (focus_hold) return;
#ifdef FLOWCE_TILOOK
  cur_on = 1; // (a key: the cursor shows at once)
#endif
  focus_phase = 1;
  const char * es = (const char *)Console_GetEditLine();
  int nonempty = es && *es;
  (void)mode; // KhiCAS asks for full redraws on most cursor moves: what changed is computed here
  ui_set_theme(ui_themes[theme_i]); // cheap; repairs entries 128-255 if anything reset the palette
  int ours = PM.ll == Last_Line && screen_is_ours();
  if (ours && !PM.hist && hm != HM_RESULT && console_caret() >= 0 && nonempty && console_edit2d()) {
    // typing: only the expression changed (the entries above did not move; after a result shown
    // large, the first key takes the full path: that entry goes back into the column)
    int was_math = hm == HM_MATH, oy0 = hb_y0, oy1 = hb_y1;
    hero_prepare(M.hero_y, SBOT - M.hero_y);
#ifdef FOCUS_CONSOLE
#ifdef FLOWCE_KHICAS
    if (was_math && !kh_moved) // (KhiCAS's panel: it appeared, or grew: the history moves, below)
#else
    if (hb_y1 <= SBOT || M.hero_y <= ST) // (taller than the room left: the history scrolls up, below)
#endif
#endif
    {
      if (was_math) stage_rows(oy0 < hb_y0 ? oy0 : hb_y0, oy1 > hb_y1 ? oy1 : hb_y1);
      else stage_rows(M.hero_y, SBOT);
      ui_band_close();
      focus_phase = 0;
      return;
    }
  }
#ifdef FLOWCE_KHICAS
  if (ours && !PM.hist && hm == HM_TEXT && console_caret() >= 0 && nonempty && focus_line1d() && line1d_h(es) == l1_shown) {
    // typing on KhiCAS's command line, its rows as many: only its rows painted again
    hero_prepare(M.hero_y, SBOT - M.hero_y);
    stage_rows(M.hero_y, SBOT);
    ui_band_close();
    focus_phase = 0;
    return;
  }
#endif
  if (!nonempty) hero_lv = HERO_LV; // a new expression starts large
  compute_model();
  if (ours && M.hist != PM.hist && !nonempty && M.col_n == PM.col_n && M.col_h == PM.col_h && M.scroll == PM.scroll) {
    // into the history or out of it, the edit line empty, the screen staying as it was: the entry
    // selected (or no longer) and the rows under the entries (the edit line, or its peek)
    focus_phase = 24;
    if (!M.hist) hero_prepare(M.hero_y, SBOT - M.hero_y);
    const int k = M.hist ? M.sel : PM.sel;
    if (k >= 0 && k < M.col_n) { const int t = entry_top(k); stage_rows(t, t + E[k].h); }
    stage_rows(entry_top(M.col_n), SBOT);
    ui_band_close();
    status_draw(0);
    bar_draw(bar_keyflag, 0);
    PM = M;
    focus_phase = 0;
    return;
  }
  if (ours && M.hist && PM.hist && M.col_n == PM.col_n && M.col_h == PM.col_h) {
    // a move in the history: scroll if needed, then the entries whose selection changed
    focus_phase = 21;
    if (M.scroll != PM.scroll) {
      int to = M.scroll;
      scroll_stage(PM.scroll, to);
    }
    focus_phase = 22;
    if (M.sel != PM.sel || M.selout != PM.selout) {
      if (PM.sel >= 0 && PM.sel < M.col_n && PM.sel != M.sel) { int t = entry_top(PM.sel); stage_rows(t, t + E[PM.sel].h); }
      if (M.sel >= 0) { int t = entry_top(M.sel); stage_rows(t, t + E[M.sel].h); }
    }
    focus_phase = 23;
    ui_band_close();
    status_draw(0);
    PM = M;
    focus_phase = 0;
    return;
  }
  // the status line drawn again where it changed, unless a page covered the screen (they
  // invalidate it) or KhiCAS drew there (11 ms twice for each answer: the line before the
  // calculation and after)
  status_draw(PM.ll < 0 || !screen_is_ours());
  if (!M.hist) hero_prepare(M.hero_y, SBOT - M.hero_y);
  focus_phase = 7;
  stage_rows(ST, SBOT);
  ui_band_close();
  focus_phase = 8;
  // the bar drawn again where it changed, unless a page covered the screen (they invalidate it) or
  // KhiCAS drew there (a new answer only: the forms tab)
  bar_draw(bar_keyflag, PM.ll < 0 || !screen_is_ours());
  PM = M;
  focus_phase = 0;
  if (ui_fading()) focus_fade_in(); // (after the start screen: drawn at the background's color)
}

// the last answer is the current one: shown large (TI look: just computed, the edit line empty,
// as the OS keeps it in the history), enter opens its steps, F4 cycles its forms
static int fresh() {
#ifdef FOCUS_CONSOLE
  const char * s = (const char *)Console_GetEditLine();
  return hero_last && NE && E[NE - 1].out >= 0 && (!s || !*s) && console_caret() >= 0;
#else
  return hm == HM_RESULT;
#endif
}
// F4 cycles the forms of a result: one selected in the history, or the last one shown large
int focus_result_line() {
  int cl = console_caret() < 0 ? Start_Line + Cursor.y : -1; // the history line of the cursor
  if (cl >= 0 && cl < Last_Line && Line[cl].type == LINE_TYPE_OUTPUT) return cl;
  return fresh() && NE ? E[NE - 1].out : -1;
}
static int forms_key() { return focus_result_line() >= 0; }
#ifdef FLOWCE_STEPS
extern const char * steps_ans; // steps.cc
const char * focus_steps_input(const char ** ans) {
  const char * s = fresh() && NE ? steps_input(E[NE - 1]) : 0;
  if (s) { // (fast-steps) the answer, for the steps to check against: not another form (F4)
    const char * o = (const char *)Line[E[NE - 1].out].str;
    *ans = shown(o);
    steps_ans = console_form_of(o) && strcmp(console_form_name, "exact") ? 0 : *ans;
  }
  // (DeltaCE) Ans in it (solve(Ans=0,x) from the answer actions): the answer before, in parentheses
  static char * sub;
  const char * p = s ? strstr(s, "ans()") : 0;
  if (p && NE > 1 && E[NE - 2].out >= 0 && Line[E[NE - 2].out].str) {
    const char * a = (const char *)Line[E[NE - 2].out].str;
    free(sub);
    if (!(sub = (char *)malloc(strlen(s) + strlen(a) * 3 + 8))) return 0;
    char * q = sub;
    for (const char * r = s; *r;) {
      if (!strncmp(r, "ans()", 5)) { *q++ = '('; strcpy(q, a); q += strlen(a); *q++ = ')'; r += 5; }
      else *q++ = *r++;
    }
    *q = 0;
    return sub;
  }
  return p ? 0 : s; // (Ans and no answer before: no steps)
}
#endif
// History by calculations, as the prototype: the console line to select for dir 0 up, 1 down,
// 2 left (the input), 3 right (the result); Last_Line for the edit line. Up and down keep the
// part (input or result) that is selected.
int focus_hist_line(int dir) {
  focus_status_msg(0); // clears "Oldest calculation"
  scan();
  if (!NE) return Last_Line;
  int cl = console_caret() < 0 ? Start_Line + Cursor.y : Last_Line, k = cl < Last_Line ? entry_of_line(cl) : NE;
  int in = k < NE && cl == E[k].in;
  if (dir == 2 || dir == 3) {
    if (k >= NE) return cl;
    int l = dir == 2 ? E[k].in : E[k].out;
    return l >= 0 ? l : cl;
  }
  int k2 = dir == 0 ? (k > 0 ? k - 1 : -1) : k + 1;
  if (k2 < 0) { focus_status_msg("Oldest calculation"); return cl; }
  if (k2 >= NE) return Last_Line;
  int l = in ? E[k2].in : E[k2].out;
  return l >= 0 ? l : (E[k2].out >= 0 ? E[k2].out : E[k2].in);
}

void focus_repaint(int y0, int y1) { stage_rows(y0, y1); ui_band_close(); }
void focus_repaint_over(int y0, int y1, void (*over)(int, int)) { stage_over = over; focus_repaint(y0, y1); stage_over = 0; }
void focus_bar_redraw() { bar_draw(bar_keyflag, 1); }
void focus_bar_reset() { bar_draw(0, 1); }
int focus_screen() { return screen_is_ours(); }
int focus_view;
// a full-screen view (the command search) drew over everything with entries >= 128, so
// screen_is_ours() cannot tell: forget what is on screen
void focus_invalidate() { PM.ll = -1; }

#ifdef FLOWCE_KHICAS
bool focus_text_arrows; // Config: left and right by character in the text line (off: through the 2D, as KhiCAS)
#endif
void focus_init() {
  const char * t = read_file("FocusUI"); // the theme chosen last: its digit (P or N before 2.0); KhiCAS + Flow: then T, arrows by character
  theme_i = !t ? 0 : t[0] == 'N' ? 1 : t[0] > '0' && t[0] < '0' + UI_NTHEMES ? t[0] - '0' : 0;
#ifdef FLOWCE_KHICAS
  focus_text_arrows = t && t[0] && t[1] == 'T';
  focus_hist2d = !(t && t[0] && t[1] && t[2] == 'L'); // (L: 2D history off, KhiCAS's command line)
#endif
  ui_set_theme(ui_themes[theme_i]);
  read_battery();
}
static void save_ui() {
#ifdef FLOWCE_KHICAS
  const char d[4] = {(char)('0' + theme_i), focus_text_arrows ? 'T' : '-', focus_hist2d ? '-' : 'L', 0};
  write_file("FocusUI", d, 4);
#else
  const char d[2] = {(char)('0' + theme_i), 0};
  write_file("FocusUI", d, 2);
#endif
}
// every Focus pixel is a palette entry: the new theme shows at once, without a redraw
int focus_theme() { return theme_i; }
void focus_set_theme(int i) {
  theme_i = i;
  ui_set_theme(ui_themes[i]);
  save_ui();
}
#ifdef FLOWCE_KHICAS
void focus_set_text_arrows(bool on) {
  focus_text_arrows = on;
  save_ui();
}
void focus_set_hist2d(bool on) {
  focus_hist2d = on;
  save_ui();
}
#endif
extern "C" void focus_idle(void) { // getkey, after a few idle seconds
  if (!focus_on) return;
  read_battery();
  status_draw(0);
}
// turned on after 2nd ON at the console's key wait (getkey; not after the idle power-off, nor in a
// menu or a view): the start screen played again, then the console drawn whole
extern "C" void focus_wake(void) {
  if (!focus_on) return;
  focus_splash(2);
  focus_splash_exit();
  focus_invalidate();
  bar_keyflag = GetSetupSetting(0x14); // (2nd ON left the 2nd layer up: the keys as they are now)
  focus_disp(0);
}
void focus_evaluated() { hero_last = 1; act_sel = -1; }
// (DeltaCE) the action row's selection: the action selected (-1: none, the row's count: "more"),
// -1 without a row; select k (-1: none) and repaint the row and the steps chip; 0: no row shown
int focus_act() { return act_y ? act_sel : -1; }
int focus_act_select(int k) {
  if (!act_y || k < -1 || k > act_n) return 0;
  if (k != act_sel) { act_sel = k; focus_repaint(act_y - 33, act_y + 4); }
  return 1;
}
int focus_clear_hero() {
  if (!hero_last) return 0;
  hero_last = 0;
#ifdef FLOWCE_KHICAS
  return 0; // (KhiCAS + Flow: no answer shown large: CLEAR goes on at once, as in KhiCAS)
#endif
  focus_disp(1);
  return 1;
}
const mi_metrics & focus_metrics() { return ui_math_metrics(hero_lv, MI_F_CALLBOX | MI_F_HINTS); } // as drawn
