// mathinput.cc - 2D (MathPrint style) display of the 1D console input buffer.
//
// The user edits a plain giac string with a caret index; this module draws that string
// as 2D math with the caret inside the layout, moves the caret in 2D and decides what
// Backspace deletes. Pure functions of (buffer, caret, metrics); output is a display list.
//
// Pipeline: lex+parse (recursive descent) into a static pool of 16-byte nodes, measure
// (bottom up), place (top down). The place pass emits the display ops and the caret
// location of every buffer position 0..len, in increasing position order.
//
// Input language (tolerant giac subset; never fails):
//  tokens: numbers 12 1.5 .5 2e-3, names [A-Za-z_\x80-\xff][A-Za-z0-9_\x80-\xff]*,
//    strings "..." (\x escapes), := => -> == != <= >= **, other single chars. Blanks
//    belong to the following token.
//  grammar, low to high: (1) ; and , (2) := => -> (3) = == != < > <= >= (4) binary + -
//    (5) * / implicit multiplication (6) prefix - + ! ' (7) ^ ** (right assoc)
//    (8) postfix ! ' (9) number name name(args) (..) [..] {..} string.
//  Levels 1-5 are kept as flat rows; a / takes everything of its level-5 term as the
//  numerator. Missing operands are boxes (not after a trailing ;, not in f() [] {}).
//  An unclosed group runs to the end; a closer of an enclosing group closes the inner
//  ones; unknown tokens and stray closers are plain text.
//  Limits: nesting deeper than 24, ~176 nodes or ~384 ops: the rest of the buffer is one
//  plain text op. Layout recursion is capped too (a/b/c/... chains nest without parser
//  recursion): a subtree deeper than RMAX is drawn as plain text.
//
// Layout (y grows down, baseline 0; f = current font; axis = -(f.asc/3)):
//  text: adv per glyph (UTF-8 sequence = 1 glyph); blank = adv/2; pi/infinity = 1 glyph.
//  binary + - = == != < > <= >= := => -> get opgap each side; , and ; are followed by adv/2;
//  * is a dot box adv/2+2 wide at mid-x-height; implicit multiplication is a 1 px gap.
//  a/b: stacked, centered, bar (1px) at the axis, width max+4, 2 px gaps, same font.
//  a^b: b in the small font, its bottom at 45% of the base's ascent above the baseline.
//  Hidden parentheses: an operand of / or the exponent of ^ that is exactly (..).
//  Visible ( [ {: boxes adv/2+1 wide, as tall as the content (at least the font).
//  name(args): name, parens, args separated by ", ". Special calls (exact arg count;
//  their parentheses and commas are hidden structure):
//   sqrt(a) radical; surd(a,n) radical with small index n; abs(a) bars;
//   integrate|int(f,x[,a,b]) sign (content+4 tall, 6 wide), bounds small at the top/bottom
//   right, f, 2 px, "d", x; diff(f,x) d/(d x) then f (in parens if f is a sum/relation);
//   sum(f,k,a,b) sigma (2*asc) with k=a below, b above, then f;
//   limit(f,x,a) "lim" over x ->a (small), then f;  exp(a) "e" with exponent a;
//   log(u,b), log10(u,b), logb(u,b) (not KhiCAS + Flow: its log(u,b) is two logs) "log", b small
//   and lowered, then (u): the TI's logBASE.
//   integrate/diff/sum/limit end with a 2 px gap so "after the construct" and "end of the
//   last slot" are different caret locations.
//
// Caret: position p gets the location (x, top, h=font height) of the deepest row (slot)
// containing it; positions inside hidden structure (function names, hidden ( ) , / ^)
// alias the previous position, so they share the location of the end of the slot they
// follow (or of the construct's left edge). Left/right go to the nearest position with a
// different location (left lands on the first index of the target's run, i.e. inside the
// slot, never between structure chars).
// Up/down: candidates are the positions inside the innermost 2D construct enclosing the
// caret that has any, then the next one outwards. A construct's left/right edge positions
// belong to the parent row. A power's base line counts as inside the power for candidates
// (down from the exponent lands on the base line) but not for the caret (up from the main
// line is -1). Among candidates: entirely below/above the caret's vertical range first,
// else partially lower/higher; then vertically nearest (quantized to half a small line),
// then smallest |dx|, then smallest index. No enclosing construct: -1 (console history).
//
// Backspace: a visible char deletes one glyph; a hidden structure char deletes its whole
// construct (name included; for a power from the ^) when all its slots are empty (the
// default variable x, k for sum, counts as empty), else it acts like LEFT.
//
// Not reentrant: one static node pool (MAXN nodes of 16 bytes) and static state.

#include "mathinput.h"
#include <string.h>

// node pool, parser nesting, display ops budget, layout recursion, construct chain
enum { MAXN = 192, MAXD = 24, MAXOPS = 400, RMAX = 2 * MAXD + 4, MAXC = 64 };

// token types: TK_* or the punctuation char itself
enum { TK_END, TK_NUM, TK_NAME, TK_STR, OP_DEF, OP_IMP, OP_ARR, OP_EQ, OP_NE, OP_LE, OP_GE,
       OP_POW, OP_PM, OP_X, TK_OTHER = 31 }; // (OP_X: the cross product's x, M3)

// node kinds; leaves first
enum { K_TEXT, K_OP, K_OPU, K_SEP, K_DOT, K_BLANK, K_FLAT, K_PI, K_INF, K_THETA,
       K_EMPTY, K_ROW, K_GROUP, K_CALL, K_FRAC, K_POW,
       K_SQRT, K_SURD, K_ABS, K_INT, K_DEFINT, K_DIFF, K_SUM, K_LIM, K_EXP, K_SER, K_LOGB, K_SUBS };
enum { F_IMPL = 1, F_HID = 2, F_CLOSED = 4, F_NOBOX = 8, F_ARGSEP = 16, F_NAME = 32, F_FN = 64, F_LABEL = 128 };

struct mi_node {
  unsigned char k, f;     // kind, flags
  short a, b, c;          // buffer span [a,b); c: core start after leading blanks
  unsigned char kid, nx;  // first child, next sibling (0: none)
  short w, as, ds;        // measured width, ascent, descent
};

static mi_node T[MAXN + 1];  // T[0] = nil, T[MAXN] = overflow sink (never used in practice)
int (*mi_arg_label)(const char * name, int nlen, int i, const char ** label);
enum { MAXLB = 12 };         // MI_F_HINTS: the empty boxes (F_LABEL) and the names they show
static short lbn[MAXLB];
static const char * lbs[MAXLB];
static unsigned char lbl[MAXLB];
static int nlb;
static int nn, nops, dep, broken, rtail, ftail;
static unsigned char nopen[3];   // open ( [ { groups
static const char * S;
static int L;
static const mi_metrics * M;
static int ta, tc, tb, tt;       // current token [ta,tb), core at tc, type tt

#ifdef MI_TEST
int mi_test_errors;              // pool overflow or position emission order errors
#define MI_ERR() (++mi_test_errors)
#else
#define MI_ERR() ((void)0)
#endif

static int mx(int a, int b) { return a > b ? a : b; }
static int mn(int a, int b) { return a < b ? a : b; }
static int ch(int i) { return (unsigned char)S[i]; }
static int blank(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static int digit(int c) { return c >= '0' && c <= '9'; }
static int namec(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80; }
static int gstart(int i) { return (ch(i) & 0xC0) != 0x80; }  // not a UTF-8 continuation byte
static int digits(int i) { while (i < L && digit(ch(i))) ++i; return i; }
static const mi_font & fnt(int sm) { return sm ? M->small : M->big; }
// decoration sizes; the classic values when the metrics leave them 0
static int dflt(int v, int d) { return v ? v : d; }
#define BAR dflt(M->bar, 1)
#define GAP dflt(M->gap, 2)
#define RAD dflt(M->rad, 6)
#define ISW dflt(M->isw, 6)
static int tw(int i, int n, int sm, int st) { // width of the buffer glyphs [i, i+n)
  if (M->wf) return n > 0 ? M->wf(S + i, n, sm, st) : 0;
  int w = 0;
  for (int j = i; j < i + n; ++j)
    if (j == i || gstart(j)) w += fnt(sm).adv;
  return w;
}
static int lw(const char * lit, int ng, int sm) { // width of a literal of ng glyphs
  if (!M->wf) return ng * fnt(sm).adv;
  int n = 0;
  while (lit[n]) ++n;
  return M->wf(lit, n, sm, MI_SYM);
}

// ---------------------------------------------------------------- lexer
// a subscript's _ at i (results only): after a letter that starts a name, before a letter, a digit
// or a parenthesis
static int sub_at(int i) {
#ifdef FLOWCE_SERIES // (the series pack: a sequence's subscript typed, a_n with the (-) key, drawn low as in results; 2a_n too)
  if (i < 1 || i + 1 >= L || S[i] != '_') return 0;
  const int b = ch(i - 1), a = i > 1 ? ch(i - 2) : 0, n = ch(i + 1);
  return ((b | 32) >= 'a' && (b | 32) <= 'z') && !namec(a) && (((n | 32) >= 'a' && (n | 32) <= 'z') || digit(n) || n == '(');
#else
  if (!(M->flags & MI_F_IMPLDOT) || i < 1 || i + 1 >= L || S[i] != '_') return 0;
  const int b = ch(i - 1), a = i > 1 ? ch(i - 2) : 0, n = ch(i + 1);
  return ((b | 32) >= 'a' && (b | 32) <= 'z') && !namec(a) && !digit(a) && (((n | 32) >= 'a' && (n | 32) <= 'z') || digit(n) || n == '(');
#endif
}
#if defined FLOWCE_VECTORS || defined HOSTGIAC
// (M3) proj or scal right before i, a word of its own, its _ a subscript: proj_v u, scal_<1,2> u
static int pword(int i) {
  return i >= 4 && i + 1 < L && S[i] == '_' && (!strncmp(S + i - 4, "proj", 4) || !strncmp(S + i - 4, "scal", 4)) &&
         (i == 4 || !namec(ch(i - 5))) && (((ch(i + 1) | 32) >= 'a' && (ch(i + 1) | 32) <= 'z') || digit(ch(i + 1)) || S[i + 1] == '(' || S[i + 1] == '[');
}
#endif
static void lex(int i) {
  ta = i;
  while (i < L && blank(ch(i))) ++i;
  tc = i;
  if (i >= L) { tt = TK_END; tb = L; return; }
  int c = ch(i), d = i + 1 < L ? ch(i + 1) : 0;
  if (c == '.' && d == '.' && i + 2 < L && S[i + 2] == '.' && (M->flags & MI_F_IMPLDOT)) { // (results: ... a term, the steps' series written out)
    tb = i + 3;
    tt = TK_NAME;
    return;
  }
  if (digit(c) || (c == '.' && digit(d))) {
    i = digits(i);
    if (i < L && S[i] == '.') i = digits(i + 1);
    if (i < L && (S[i] | 32) == 'e') { // exponent only if digits follow
      int j = i + 1;
      if (j < L && (S[j] == '+' || S[j] == '-')) ++j;
      if (j < L && digit(ch(j))) i = digits(j);
    }
    tt = TK_NUM;
  } else if (c == 0xc2 && d == 0xb1) { // the plus-minus sign (the steps' quadratic formula)
    i += 2;
    tt = OP_PM;
#if defined FLOWCE_VECTORS || defined HOSTGIAC
  } else if (c == 0xc3 && d == 0x97) { // (M3: the cross product's x, an operator as * is: u x v, <1,2,3> x <0,1,1>)
    i += 2;
    tt = OP_X;
  } else if (c == 0xe2 && d == 0x89 && i + 2 < L && (ch(i + 2) == 0xa0 || ch(i + 2) == 0x88 || ch(i + 2) == 0xa4 || ch(i + 2) == 0xa5)) {
    tt = ch(i + 2) == 0xa4 ? OP_LE : ch(i + 2) == 0xa5 ? OP_GE : OP_NE; // (M3: the steps' 10/3 != 16/3, theta ~ 0.6896: relations, not names)
    i += 3;
#endif
  } else if (sub_at(i)
#if defined FLOWCE_VECTORS || defined HOSTGIAC
             || pword(i)
#endif
             ) { // (results: the subscript of a letter, a_k, s_n, a_(k+1), p_3, as the steps write them)
    ++i;
    tt = '_';
#if defined FLOWCE_VECTORS || defined HOSTGIAC
  } else if ((c == 'p' || c == 's') && pword(i + 4)) { // (proj_v u: the word, then its subscript)
    tb = i + 4;
    tt = TK_NAME;
    return;
#endif
  } else if (namec(c)) {
    if (c != '_' && c < 0x80 && sub_at(i + 1)) { tb = i + 1; tt = TK_NAME; return; } // (the letter alone)
    while (i < L && (namec(ch(i)) || digit(ch(i))) && !(ch(i) == 0xc2 && i + 1 < L && ch(i + 1) == 0xb1)) ++i; // (b+-c: not one name)
    // pi right before a letter (2pir typed with the pi key) is its own token, drawn as the pi
    // glyph, as the input pre-pass reads it (2*pi*r); not before ( : piecewise(...) is a name
    if (i - tc > 2 && S[tc] == 'p' && S[tc + 1] == 'i' && (S[tc + 2] | 32) >= 'a' &&
        (S[tc + 2] | 32) <= 'z' && !(i < L && S[i] == '('))
      i = tc + 2;
    tt = TK_NAME;
  } else if (c == '"') {
    for (++i; i < L && S[i] != '"'; ++i)
      if (S[i] == '\\' && i + 1 < L) ++i;
    if (i < L) ++i;
    tt = TK_STR;
  } else {
    static const char two[] = ":==>->==!=<=>=**";
    tt = c < 32 ? TK_OTHER : c;
    ++i;
    for (int j = 0; j < 16; j += 2)
      if (c == two[j] && d == two[j + 1]) { tt = OP_DEF + j / 2; ++i; break; }
  }
  tb = i;
}

static int binlev(int t) { // binary operator precedence level, 0: none
  switch (t) {
  case ';': case ',': return 1;
  case OP_DEF: case OP_IMP: case OP_ARR: return 2;
  case '=': case OP_EQ: case OP_NE: case '<': case '>': case OP_LE: case OP_GE: return 3;
  case '+': case '-': case OP_PM: return 4;
  case '*': case '/': case OP_X: return 5;
  }
  return 0;
}
static int prim(int t) { return t == TK_NUM || t == TK_NAME || t == TK_STR || t == '(' || t == '[' || t == '{'; }
static int prefix(int t) { return t == '-' || t == '+' || t == '!' || t == '\'' || t == OP_PM; }
static int powop(int t) { return t == '^' || t == OP_POW; }
static int otype(int t) { return t == '(' ? 0 : t == '[' ? 1 : t == '{' ? 2 : -1; }
static int ctype(int t) { return t == ')' ? 0 : t == ']' ? 1 : t == '}' ? 2 : -1; }

// ---------------------------------------------------------------- parser
static int newnode(int k, int a, int b, int ops) {
  int n = nn;
  if (n < MAXN) ++nn; else { n = MAXN; broken = 1; MI_ERR(); }
  mi_node & d = T[n];
  d.k = k; d.f = 0; d.a = a; d.b = b; d.c = a; d.kid = d.nx = 0; d.w = d.as = d.ds = 0;
  nops += ops; // upper bound of the display ops this node will produce
  return n;
}
static int leaf(int k) { int n = newnode(k, ta, tb, 1); T[n].c = tc; return n; }
static int box(int p) { return newnode(K_EMPTY, p, p, 1); }
// the symbol drawn for a name (ui_math maps these literals to glyphs)
static const char * symlit(int k) { return k == K_PI ? "pi" : k == K_INF ? "oo" : "theta"; }
// budget exhausted: keep a reserve for the nodes created while unwinding (<= 2 per level)
static int over() { return nops > MAXOPS - 16 || nn + 2 * dep + 16 > MAXN; }
static int flat() { // the rest of the buffer as plain text
  if (tt == TK_END) return 0;
  int n = newnode(K_FLAT, ta, L, 1);
  ta = tc = tb = L; tt = TK_END;
  return n;
}
static void add(int & h, int & t, int h2, int t2) { if (h) T[t].nx = h2; else h = h2; t = t2; }
static int wrap(int h, int t) { // list -> single node
  if (h == t) return h;
  int r = newnode(K_ROW, T[h].a, T[t].b, 0);
  T[r].kid = h;
  return r;
}
static void hide(int n) { if (T[n].k == K_GROUP && S[T[n].c] == '(') T[n].f |= F_HID; }
// read-only (MI_F_TIDY): the user's group around a whole numerator or denominator is not drawn
// either, 1/(x+1) typed is (1)/((x+1)) (the edit line keeps it: the caret goes in and out)
static void inner(int n) {
  int c = T[n].kid;
  if ((M->flags & MI_F_TIDY) && (T[n].f & F_HID) && c && !T[c].nx && T[c].k == K_GROUP && S[T[c].c] == '(' &&
      (T[c].f & F_CLOSED)) T[c].f |= F_HID;
}
static int namei(int n, const char * w) { // name core == w
  int i = T[n].c;
  for (; *w; ++w, ++i)
    if (i >= T[n].b || S[i] != *w) return 0;
  return i == T[n].b;
}
// the name a function is drawn with, as textbooks and TI write it (asin: arcsin, log10: log), 0:
// its own. The caret steps over it as a whole.
static const char * dname(int n) {
  static const char * const al[] = {"asin", "arcsin", "acos", "arccos", "atan", "arctan", "log10", "log", "ans", "Ans",
    "_", " ", 0}; // (DeltaCE: _(m*s^-1), a compound unit, after a space)
  if (!(T[n].f & F_FN)) return 0;
  for (int i = 0; al[i]; i += 2)
    if (namei(n, al[i])) return al[i + 1];
  return 0;
}
// a built-in function's name before its ( (the caret steps over it as a whole; f( stays editable)
static int kfn(int n) {
  static const char * const fn[] = {"sin", "cos", "tan", "sec", "csc", "cot", "asin", "acos", "atan", "sinh",
    "cosh", "tanh", "ln", "log", "log10", "exp", "abs", "sqrt", "floor", "ceil", "round", "factor", "expand",
    "simplify", "solve", "partfrac", "ans", 0};
  if (!(T[n].f & F_FN)) return 0;
  for (int i = 0; fn[i]; ++i)
    if (namei(n, fn[i])) return 1;
  return 0;
}
// DeltaCE: units as textbooks write them. A name starting with _ is a unit (8.04672_km): drawn
// upright without its _, after a thin space; a physical constant (_c_) italic without its two _.
// The letters of a compound unit (_(m*s^-1), as giac prints them) are upright too. [uc, ue): the
// text shown, ug: the space before it (0: not a unit)
static int inunit(int c) { // position c is inside the parentheses of _( )
  for (int i = c - 1, depth = 0; i >= 0; --i) {
    if (S[i] == ')') ++depth;
    else if (S[i] == '(' && depth-- == 0) return i > 0 && S[i - 1] == '_' && (i < 2 || !namec(S[i - 2]));
  }
  return 0;
}
static void unitspan(int n, int c, int b, int sm, int & uc, int & ue, int & ug) {
  uc = c; ue = b; ug = 0;
  if (!(T[n].f & F_NAME) || (T[n].f & F_FN) || b - c < 2) return;
  if (S[c] != '_') { // a constant inside a compound unit (_(c_*s)): without its _
    if (S[b - 1] == '_' && inunit(c)) --ue;
    return;
  }
  uc = c + 1;
  if (b - c > 2 && S[b - 1] == '_') --ue; // _c_
  ug = (sm ? M->small.adv : M->big.adv) / 4 + 1;
}
static int dw(const char * t, int sm) { // width of a display name, upright
  int n = 0;
  while (t[n]) ++n;
  return M->wf ? M->wf(t, n, sm, MI_UP) : n * fnt(sm).adv;
}

static int pseq(int stopc);
static int pfactor();

static int pgroup() { // ( [ { : content to the matching closer or the end
  int ty = otype(tt), g = newnode(K_GROUP, ta, 0, 2), c;
  T[g].c = tc;
  lex(tb); ++nopen[ty];
  c = pseq(0);
  if (!c) { c = box(ta); if (ty) T[c].f |= F_NOBOX; } // () shows a box, [] {} nothing
  --nopen[ty];
  T[g].kid = c;
  if (ctype(tt) == ty) { T[g].f |= F_CLOSED; T[g].b = tb; lex(tb); }
  else T[g].b = T[c].b;
  return g;
}

static const struct { const char * nm; unsigned char na, k; } spec[] = {
  {"sqrt", 1, K_SQRT}, {"surd", 2, K_SURD}, {"abs", 1, K_ABS}, {"integrate", 2, K_INT},
  {"integrate", 4, K_DEFINT}, {"int", 2, K_INT}, {"int", 4, K_DEFINT}, {"diff", 2, K_DIFF},
  {"sum", 4, K_SUM}, {"limit", 3, K_LIM}, {"exp", 1, K_EXP}, {"series", 4, K_SER},
#ifndef FLOWCE_KHICAS
  {"log", 2, K_LOGB}, {"log10", 2, K_LOGB}, {"logb", 2, K_LOGB}, // (the log key types log10)
#endif
};

int mi_drawn_as_template(const char * name, int nlen, int na) {
  for (unsigned i = 0; i < sizeof(spec) / sizeof(spec[0]); ++i) {
    const char * w = spec[i].nm;
    int k = 0;
    while (k < nlen && w[k] == name[k]) ++k;
    if (spec[i].na == na && k == nlen && !w[k]) return 1;
  }
  return 0;
}

static int pcall(int nm) { // name( args ): normal or special call
  int cl = newnode(K_CALL, T[nm].a, 0, 4), t = nm, na = 0, a, k = 0;
  lex(tb); ++nopen[0];
  for (;;) {
    a = pseq(1);
    if (!a) a = box(ta);
    T[t].nx = a; t = a; ++na;
    if (tt != ',') break;
    a = leaf(K_SEP); T[a].f |= F_ARGSEP;
    T[t].nx = a; t = a; lex(tb);
  }
  --nopen[0];
  if (tt == ')') { T[cl].f |= F_CLOSED; T[cl].b = tb; lex(tb); }
  else T[cl].b = T[t].b;
  for (unsigned i = 0; i < sizeof(spec) / sizeof(spec[0]); ++i)
    if (spec[i].na == na && namei(nm, spec[i].nm)) k = spec[i].k;
  if (!k && na == 4 && (M->flags & MI_F_IMPLDOT) && namei(nm, "limit")) k = K_LIM; // a result: lim x->0+
  // log(8,2 without its ) (typed letter by letter, pasted): as typed until ) closes it (open, the
  // arrows went from the argument back to the base: no way past it)
  if (k == K_LOGB && !(T[cl].f & F_CLOSED)) k = 0;
  if (k) { T[cl].k = k; T[cl].kid = T[nm].nx; T[cl].c = T[nm].c; } // name is structure
  else {
    T[cl].kid = nm;
    T[nm].f |= F_FN; // a function name: upright
    if (na == 1 && T[t].k == K_EMPTY && (!(M->flags & MI_F_CALLBOX) || namei(nm, "ans"))) T[t].f |= F_NOBOX; // f(), ans(): no box
    if (na == 1 && T[t].k == K_EMPTY && namei(nm, "ans") && (T[cl].f & F_CLOSED)) T[cl].f |= F_HID; // ans(): Ans, as on a TI
    if (na == 1 && namei(nm, "_") && (T[cl].f & F_CLOSED) && (M->flags & (MI_F_IMPLDOT | MI_F_TIDY))) T[cl].f |= F_HID; // (DeltaCE) 0.5_(m/s): m/s without parentheses (not while typed)
    if ((M->flags & MI_F_HINTS) && mi_arg_label) { // its empty arguments show their names
      for (int i = 0, q = T[nm].nx; q; q = T[q].nx) {
        if (T[q].k == K_SEP) { ++i; continue; }
        int e = q, in = 0; // the box: the argument, or inside it when it is an empty [ ] (a list)
        if (T[q].k == K_GROUP && S[T[q].c] == '[' && T[T[q].kid].k == K_EMPTY) e = T[q].kid, in = 1;
        if (T[e].k != K_EMPTY || (!in && (T[e].f & F_NOBOX)) || nlb >= MAXLB) continue;
        const char * s;
        int n = mi_arg_label(S + T[nm].c, T[nm].b - T[nm].c, i, &s);
        if (in) { // inside the list's brackets: the name without its own ([x,y,..]: x,y,..)
          if (n < 2 || s[0] != '[' || s[n - 1] != ']') continue;
          ++s; n -= 2;
        }
        if (n > 0 && n < 40) {
          lbn[nlb] = (short)e; lbs[nlb] = s; lbl[nlb++] = (unsigned char)n;
          T[e].f = (unsigned char)((T[e].f | F_LABEL) & ~F_NOBOX);
          ++nops;
        }
      }
    }
  }
  return cl;
}
// the name shown in the empty box n (F_LABEL): its length, *s pointing at it
static int label(int n, const char ** s) {
  for (int i = 0; i < nlb; ++i)
    if (lbn[i] == n) { *s = lbs[i]; return lbl[i]; }
  return 0;
}

// a function name written with a power before its argument (sin^2(x), TI style)
static int fnpow(int n) {
  static const char * const fn[] = {"sin", "cos", "tan", "sec", "csc", "cot", "sinh", "cosh", "tanh", "ln", "log"};
  for (unsigned i = 0; i < sizeof(fn) / sizeof(fn[0]); ++i)
    if (namei(n, fn[i])) return 1;
  return 0;
}
static int primary() {
  int k = tt, n;
  if (k == TK_NUM || k == TK_STR) { n = leaf(K_TEXT); lex(tb); return n; }
  if (k == TK_NAME) {
    n = leaf(K_TEXT); lex(tb);
    if (namei(n, "pi")) T[n].k = K_PI;
    else if (namei(n, "infinity") || namei(n, "oo") || namei(n, "inf")) T[n].k = K_INF;
    else if (namei(n, "theta")) T[n].k = K_THETA;
    else T[n].f |= F_NAME;
    if (tt == '^' && fnpow(n)) T[n].f |= F_FN; // sin^2(x): sin is a function, upright
    return tt == '(' ? pcall(n) : n;
  }
  return otype(k) >= 0 ? pgroup() : 0;
}

// levels 6-9: prefix ops, primary, postfix ops, ^. Returns a list head (tail in ftail).
static int pfactor() {
  if (tt == TK_END) return 0;
  if (dep > MAXD || over()) return ftail = flat(); // nesting deeper than 24: plain text
  ++dep;
  int h = 0, t = 0, b, bt, n;
  while (prefix(tt) && !over()) { n = leaf(K_OPU); add(h, t, n, n); lex(tb); }
  b = over() ? flat() : primary();
  if (!b && (h || powop(tt))) b = box(ta); // missing operand
  if (b) {
    bt = b;
    while ((tt == '!' || tt == '\'') && !over()) { n = leaf(K_OPU); T[bt].nx = n; bt = n; lex(tb); }
    if (tt == '_' && !over()) { // a subscript (results): its name, number or group, small and low
      int base = wrap(b, bt), p = newnode(K_SUBS, T[base].a, 0, 0), e;
      lex(tb);
      e = primary();
      e = e ? wrap(e, e) : box(ta);
      hide(e);
      T[p].kid = base; T[base].nx = e; T[p].b = T[e].b;
      b = bt = p;
    }
    if (powop(tt) && !over()) {
      int base = wrap(b, bt), p = newnode(K_POW, T[base].a, 0, 0), e;
      lex(tb);
      e = pfactor(); // right associative, may start with - (level 6)
      e = e ? wrap(e, ftail) : box(ta);
      hide(e);
      T[p].kid = base; T[base].nx = e; T[p].b = T[e].b;
      b = bt = p;
    }
    add(h, t, b, bt);
  }
  --dep;
  ftail = t;
  return h;
}

// levels 1-5 as one flat row. Returns a list head (tail in rtail).
static int prow(int stopc) {
  int h = 0, t = 0, tp = 0, need = 1, nb = 0, n; // tp: item before the current level-5 term
  for (int pk = 0;;) { // pk: the operator before
    int k = tt, lv = binlev(k);
    if (stopc && k == ',') lv = 0;
    if (over()) { if ((n = flat())) { add(h, t, n, n); need = 0; } break; }
    if (need && pk == OP_IMP && (k == '*' || k == '+')) { // x^4-1=>* (factor), =>+ (partial fractions): the sign as is
      n = leaf(K_TEXT); add(h, t, n, n); lex(tb); need = 0; pk = 0;
      continue;
    }
    if (need ? prim(k) || prefix(k) || powop(k) : prim(k)) { // operand, or implicit *
      if (!(n = pfactor())) break;
      if (!need) T[n].f |= F_IMPL;
      add(h, t, n, ftail); need = 0;
      continue;
    }
    if (!lv) break;
    if (need && (nb || k != ';')) { n = box(ta); add(h, t, n, n); } // missing left operand
    if (k == '/') { // numerator = current term
      int first = tp ? T[tp].nx : h, last = t, num, fr, den;
      if (tp) T[tp].nx = 0; else h = 0;
      t = tp;
      if (M->wf && first != last && T[first].k == K_OPU && S[T[first].c] == '-') { // -a/b: minus before the bar
        int m = first;
        first = T[m].nx; T[m].nx = 0;
        add(h, t, m, m);
      }
      num = wrap(first, last);
      fr = newnode(K_FRAC, T[num].a, 0, 1);
      lex(tb);
      den = pfactor();
      den = den ? wrap(den, ftail) : box(ta);
      hide(num); hide(den);
      inner(num); inner(den);
      T[fr].kid = num; T[num].nx = den; T[fr].b = T[den].b;
      add(h, t, fr, fr); need = nb = 0;
      continue;
    }
    n = leaf(lv == 1 ? K_SEP : k == '*' ? K_DOT : K_OP);
    const int ff = k == '*' && (M->flags & MI_F_IMPLDOT) && t && T[t].k == K_FRAC; // (results: a/b*c/d as two fractions, the dot between)
    if (ff) { int j = T[n].b; while (j < L && blank(ch(j))) ++j; if (j < L && ch(j) == '(') T[n].f |= F_NAME; } // (the dot shown before another (top)/(bottom))
    add(h, t, n, n); lex(tb);
    pk = k;
    if (lv < 5 || ff) tp = n;
    need = 1; nb = k != ';';
  }
  if (need && nb) { n = box(ta); add(h, t, n, n); } // missing right operand
  rtail = t;
  return h;
}

// rows plus stray tokens up to the end, a closer of an open group or (stopc) a comma
static int pseq(int stopc) {
  int h = 0, t = 0, n;
  for (;;) {
    if ((n = prow(stopc))) add(h, t, n, rtail);
    if (tt == TK_END) {
      if (ta < L) { n = newnode(K_BLANK, ta, L, 0); T[n].c = L; add(h, t, n, n); ta = tc = L; }
      break;
    }
    if (stopc && tt == ',') break;
    int ty = ctype(tt);
    if (ty >= 0 && nopen[ty]) break;
    if (over()) n = flat();
    else { n = leaf(K_TEXT); lex(tb); } // stray token: plain text
    add(h, t, n, n);
  }
  return h ? wrap(h, t) : 0;
}

static int parse() {
  nn = 1; nops = dep = broken = nlb = 0;
  nopen[0] = nopen[1] = nopen[2] = 0;
  lex(0);
  int r = pseq(0);
  if (broken) { nn = 1; nops = nlb = 0; r = L ? newnode(K_FLAT, 0, L, 1) : 0; } // cannot happen
  return r;
}

// ---------------------------------------------------------------- measure / geometry
static int style(int n, int k) { // style of the text of leaf n of kind k: names italic, calls upright
  // (a one-letter name stays italic before its bracket: x(x+1), f(x), as textbooks write them)
  if (k == K_TEXT && (T[n].f & F_NAME) && !(T[n].f & F_FN)) { // (DeltaCE) units upright, constants italic
    const int c = T[n].c, b = T[n].b;
    if (S[c] == '_' && b - c > 1) return b - c > 2 && S[b - 1] == '_' ? (int)MI_IT : (int)MI_UP;
    if (inunit(c)) return b - c > 1 && S[b - 1] == '_' ? (int)MI_IT : (int)MI_UP; // (c_ in _(c_*s): a constant)
  }
  return k == K_TEXT && (T[n].f & F_NAME) && (!(T[n].f & F_FN) || T[n].b - T[n].c == 1) ? (int)MI_IT : (int)MI_UP;
}
// a prime (leaf n, at c) after a letter: a gap for the italic letter's lean, an eighth of the font,
// more after f (f' was drawn as f: the f's hook covered the prime; TeX's italic correction); f''
// keeps its primes together
static int pgap(int n, int c, int adv) {
  if (T[n].k != K_OPU || ch(c) != '\'' || c < 1 || !namec(ch(c - 1)) || digit(ch(c - 1))) return 0;
  return ch(c - 1) == 'f' ? adv * 3 / 8 + 1 : adv / 4; // (the f leans furthest: f' was still close)
}
static int hidedot(int n) { // MI_F_IMPLDOT: a * before a letter or ( is implicit multiplication:
  if (!(M->flags & MI_F_IMPLDOT) || (T[n].f & F_NAME)) return 0; // its gap, 1 px; a thin space before a differential
  int j = T[n].b;                           // (2x dx) or a name of letters (x sin(x))
  while (j < L && blank(ch(j))) ++j;
  if (j >= L || (!namec(ch(j)) && ch(j) != '(')) return 0;
  const int c1 = j + 1 < L ? ch(j + 1) : 0, c2 = j + 2 < L ? ch(j + 2) : 0;
  if (!namec(ch(j)) || !namec(c1)) return 1;
  return 1 + M->big.adv / (ch(j) == 'd' && !namec(c2) && !digit(c2) ? 3 : 5); // (as the font grows)
}

static int slot(int n, int i) { // i-th slot content of a 2D construct (hidden parens removed)
  int c = T[n].kid;
  if (T[n].k == K_POW || T[n].k == K_SUBS) c = T[c].nx;
  for (; c; c = T[c].nx)
    if (!(T[c].f & F_ARGSEP) && !i--) return (T[c].k == K_GROUP && (T[c].f & F_HID)) ? T[c].kid : c;
  return 0;
}
static int sfont(int k, int i, int sm) { // font of slot i (must match the sl() calls in cons)
#ifdef FLOWCE_TILOOK
  if (k == K_FRAC || (k == K_DIFF && i == 1)) return 1; // (MathPrint: fractions in the small font)
#endif
  if (k == K_POW || k == K_EXP || k == K_SUBS || ((k == K_SURD || k == K_LOGB) && i == 1) || (k == K_DEFINT && i >= 2) ||
      ((k == K_SUM || k == K_LIM || k == K_SER) && i >= 1)) return 1;
  return sm;
}
static int infslot(int n) { // the slot n is infinity, +infinity or oo
  if (!n) return 0;
  if (T[n].k == K_INF) return 1;
  if (T[n].k != K_ROW) return 0;
  int c = T[n].kid;
  if (c && T[c].k == K_OPU && ch(T[c].c) == '+') c = T[c].nx;
  return c && T[c].k == K_INF && !T[c].nx;
}
static int needp(int n) { // diff(f,x): f needs parentheses (top level + - = , ...; a leading minus: d/dx (-1/(2 sqrt(1-x))))
  if (T[n].k == K_ROW)
    for (int c = T[n].kid; c; c = T[c].nx)
      if (T[c].k == K_OP || T[c].k == K_SEP || (T[c].k == K_OPU && c == T[n].kid && ch(T[c].c) == '-')) return 1;
  return 0;
}

// display ops (only when building)
static mi_layout * OUT;
static void op(int code, int sm, int x, int y, int w, int h, int pos, int len, const char * lit, int st = MI_UP) {
  if (!OUT) return;
  mi_op o;
  o.code = code; o.small = sm; o.x = x; o.y = y; o.w = w; o.h = h; o.pos = pos; o.len = len; o.lit = lit;
  o.style = (unsigned char)st;
  OUT->ops.push_back(o);
}

// cons() describes the geometry of a 2D construct once, for three uses (gm):
// GM_MEASURE: union of the vertical extents (by0,by1) and width cw; GM_DECO: emit its
// decoration ops; i >= 0: origin (gx,gy) and font gs of slot i.
// Coordinates passed to sl/dec/dtext are offsets from the construct origin (ox, oy).
enum { GM_MEASURE = -2, GM_DECO = -1 };
static int gm, gx, gy, gs, cw, by0, by1, ox, oy, sn[4];
static void sl(int i, int x, int y, int sm) { // slot i (node sn[i]) at (x, y)
  if (gm == GM_MEASURE) { by0 = mn(by0, y - T[sn[i]].as); by1 = mx(by1, y + T[sn[i]].ds); }
  else if (gm == i) { gx = ox + x; gy = oy + y; gs = sm; }
}
static void dec(int code, int sm, int x, int y, int w, int h) { // decoration box
  if (gm == GM_MEASURE) { by0 = mn(by0, y); by1 = mx(by1, y + h); }
  else if (gm == GM_DECO) op(code, sm, ox + x, oy + y, w, h, -1, 0, 0);
}
static void dtext(const char * lit, int ng, int sm, int x, int y) { // literal text, ng glyphs
  const mi_font & f = fnt(sm);
  if (gm == GM_MEASURE) { by0 = mn(by0, y - f.asc); by1 = mx(by1, y + f.desc); }
  else if (gm == GM_DECO) op(MI_TEXT, sm, ox + x, oy + y, lw(lit, ng, sm), f.asc + f.desc, -1, ng, lit, MI_SYM);
}

static void cons(int n, int x, int y, int sm) {
  const mi_font & f = fnt(sm), & sf = M->small;
  int k = T[n].k, a = f.adv, h = a / 2, ax = f.asc / 3, t, u, v, i;
  for (i = 0; i < 4; ++i) sn[i] = slot(n, i);
  const mi_node & A = T[sn[0]], & B = T[sn[1]], & C = T[sn[2]], & D = T[sn[3]]; // T[0]: none
  int ca = mx(f.asc, A.as), cd = mx(f.desc, A.ds); // content extent, at least the font
  ox = x; oy = y;
  switch (k) {
  case K_FRAC: { // bar at the axis, parts centered, gaps g (classic: 1 px bar, 2 px gaps)
#ifdef FLOWCE_TILOOK
    { // as MathPrint: both parts in the small font, centered; a 2-row bar at the axis from 2
      // columns before the wider part to its end; the numerator's baseline 2 rows over it, the
      // denominator's cell right under it (the small font's 2 blank rows part them); 4 columns after
      const int mw = mx(A.w, B.w);
      dec(MI_HLINE, sm, 2, -f.ax, mw + 2, 2);
      sl(0, 4 + (mw - A.w) / 2, -f.ax - 2 - A.ds, 1);
      sl(1, 4 + (mw - B.w) / 2, -f.ax + 2 + B.as, 1);
      cw = mw + 8;
      break;
    }
#endif
    int g = GAP, b = BAR;
#ifndef FLOWCE_KHICAS // (KhiCAS + Flow: stacked, as KhiCAS draws it; RIGHT at the end of its denominator
                      // stops after it, still in the exponent, as in KhiCAS)
    if (sm && M->wf) { // proportional fonts: a fraction in an exponent is inline, a/b; a sum in
      const int sw = lw("/", 1, sm), q = lw("(", 1, sm), pa = needp(sn[0]) ? q : 0, pb = needp(sn[1]) ? q : 0;
      if (pa) { dtext("(", 1, sm, 0, 0); dtext(")", 1, sm, pa + A.w, 0); } // parentheses: 1/(N+1), not 1/N+1
      sl(0, pa, 0, sm);
      t = 2 * pa + A.w;
      dtext("/", 1, sm, t, 0);
      t += sw;
      if (pb) { dtext("(", 1, sm, t, 0); dtext(")", 1, sm, t + pb + B.w, 0); }
      sl(1, t + pb, 0, sm);
      cw = t + 2 * pb + B.w;
      break;
    }
#endif
    cw = mx(A.w, B.w) + 2 * g;
    dec(MI_HLINE, sm, 0, -ax, cw, b);
    sl(0, (cw - A.w) / 2, -ax - g - A.ds, sm);
    sl(1, (cw - B.w) / 2, -ax + b + g + B.as, sm);
  } break;
  case K_SUBS: { // a subscript: its baseline under the base's, its top at about half the base's ascent
    const int b = T[n].kid, bw = T[b].w;
    if (gm == GM_MEASURE) { by0 = mn(by0, -T[b].as); by1 = mx(by1, T[b].ds); }
    sl(0, bw + 1, A.as * 45 / 100, 1);
    cw = bw + 1 + A.w;
  } break;
  case K_POW: case K_EXP: { // exponent bottom at 45% of the base ascent
    int b = k == K_POW ? T[n].kid : 0, bw = b ? T[b].w : lw("e", 1, sm), ba = b ? T[b].as : f.asc;
    int eg = M->wf ? mx(1, a / 10) : 0; // proportional fonts: a hair between base and exponent
    if (b) { if (gm == GM_MEASURE) { by0 = mn(by0, -ba); by1 = mx(by1, T[b].ds); } }
    else dtext("e", 1, sm, 0, 0);
    if (!b && (M->flags & MI_F_IMPLDOT) && T[sn[0]].b == T[sn[0]].a + 1 && ch(T[sn[0]].a) == '1') { // a result's e^1: e
      if (gm != GM_MEASURE) sl(0, -30000, 0, 1);
      cw = bw;
      break;
    }
    sl(0, bw + eg, -(ba * 45 / 100) - A.ds, 1);
    cw = bw + eg + A.w;
  } break;
  case K_SQRT: case K_SURD: { // sign r px + 1, overbar g px above the content, index overhang t
#ifdef FLOWCE_TILOOK
    { // as MathPrint: a hook and a 2-column line (6 columns), 4 columns, the content, 2 more; the
      // 2-row bar right over the content's cells, the line down to 2 rows under its baseline; an
      // index (small) over the hook
      t = k == K_SURD ? mx(0, B.w - 4) : 0;
      dec(MI_SQRT, sm, t, -ca - 2, A.w + 10, ca + cd + 4);
      sl(0, t + 10, 0, sm);
      if (k == K_SURD) sl(1, t + 4 - B.w, -7 - B.ds, 1);
      cw = t + A.w + 12;
      break;
    }
#endif
    int r = RAD, g = GAP;
    t = k == K_SURD ? mx(0, B.w - r / 2) : 0;
    cw = t + A.w + r + 2;
    dec(MI_SQRT, sm, t, -ca - g, A.w + r + 2, ca + g + cd);
    sl(0, t + r + 1, 0, sm);
    if (k == K_SURD) sl(1, t + r / 2 - B.w, (cd - ca - g) / 2 - 1 - B.ds, 1);
  } break;
  case K_ABS:
    t = mx(1, h - 1);
    dec(MI_BAR, sm, 0, -ca, t, ca + cd);
    sl(0, t + 1, 0, sm);
    dec(MI_BAR, sm, t + 2 + A.w, -ca, t, ca + cd);
    cw = 2 * t + 2 + A.w;
    break;
  case K_INT: case K_DEFINT: { // sign, [bounds], f (in parens if it is a sum), gap, d, x
    int s = ISW, g = GAP, dw = lw("d", 1, sm);
    i = needp(sn[0]);
    ca = mx(ca, B.as); cd = mx(cd, B.ds);
#ifdef FLOWCE_TILOOK
    // as MathPrint: the bounds (small) at the sign's right, over and under the content's letters
    // (its cells' 2 blank rows above them); the sign from the upper bound's letters to the lower's
    (void)s;
    u = -ca + 2;
    if (k == K_DEFINT) {
      sl(3, 12, u - D.ds, 1);
      sl(2, 12, cd + 4 + C.as, 1);
      dec(MI_INTEGRAL, sm, 1, u - D.as + 2, 8, cd + 4 + C.as - (u - D.as + 2));
      t = 12 + mx(C.w, D.w);
    } else {
      dec(MI_INTEGRAL, sm, 1, u - 3, 8, cd - u + 6);
      t = 11;
    }
#else
    dec(MI_INTEGRAL, sm, 0, -ca - g, s, ca + cd + 2 * g);
    t = s + 1;
    if (k == K_DEFINT) { // a at the bottom right, b at the top right, never overlapping
      u = (cd - ca) / 2;
      sl(2, s + 1, mx(cd + g - C.ds, u + 1 + C.as), 1);
      sl(3, s + 1, mn(-ca - g + D.as, u - 1 - D.ds), 1);
      t += mx(C.w, D.w) + 1;
    }
#endif
    if (i) { dec(MI_LPAREN, sm, t, -ca, h + 1, ca + cd); t += h + 1; }
    sl(0, t, 0, sm);
    if (i) { dec(MI_RPAREN, sm, t + A.w, -ca, h + 1, ca + cd); t += h + 1; }
    t += A.w + g;
    dtext("d", 1, sm, t, 0);
    sl(1, t + dw, 0, sm);
    cw = t + dw + B.w + 2; // trailing gap: "after the construct" differs from "end of x"
  } break;
  case K_DIFF: { // d/(d x) then f, in parens if it is a sum or a factor follows (d/dx(u) v)
    int g = GAP, b = BAR, dw = lw("d", 1, sm);
    i = needp(sn[0]) || (T[n].nx && T[T[n].nx].k == K_DOT);
#ifdef FLOWCE_TILOOK
    { // as MathPrint's d/d: small letters over and under a fraction's bar
      const int d1 = lw("d", 1, 1);
      v = d1 + B.w;
      dec(MI_HLINE, sm, 2, -f.ax, v + 2, 2);
      dtext("d", 1, 1, 4 + (v - d1) / 2, -f.ax - 2);
      dtext("d", 1, 1, 4, -f.ax + 2 + M->small.asc);
      sl(1, 4 + d1, -f.ax + 2 + M->small.asc, 1);
      t = v + 8;
      if (i) { dec(MI_LPAREN, sm, t, -ca, h + 1, ca + cd); t += h + 1; }
      sl(0, t, 0, sm);
      if (i) dec(MI_RPAREN, sm, t + A.w, -ca, h + 1, ca + cd);
      cw = t + A.w + (i ? h + 1 : 2);
      (void)g; (void)b; (void)dw;
      break;
    }
#endif
    u = mx(f.asc, B.as); v = dw + B.w + 2 * g;
    dec(MI_HLINE, sm, 0, -ax, v, b);
    dtext("d", 1, sm, (v - dw) / 2, -ax - g - f.desc);
    dtext("d", 1, sm, g, -ax + b + g + u);
    sl(1, g + dw, -ax + b + g + u, sm);
    t = v + g;
    if (i) { dec(MI_LPAREN, sm, t, -ca, h + 1, ca + cd); t += h + 1; }
    sl(0, t, 0, sm);
    if (i) dec(MI_RPAREN, sm, t + A.w, -ca, h + 1, ca + cd);
    cw = t + A.w + (i ? h + 1 : 2);
  } break;
  case K_SUM: { // column: b, sigma, k=a; then f
#ifdef FLOWCE_TILOOK
    int sh = sm ? 10 : 14, sw = sm ? 8 : 12, st = -f.ax - sh / 2, bx, bb, ew = lw("=", 1, 1); // (the OS's sigma, as is)
#else
    int sh = 2 * f.asc, sw = M->wf ? lw("S", 1, sm) : a + 4, st = -ax - sh / 2, bx, bb, ew = lw("=", 1, 1);
#endif
    u = B.w + ew + C.w; v = mx(sf.asc, mx(B.as, C.as));
    t = mx(sw, mx(u, D.w));
    dec(MI_SIGMA, sm, (t - sw) / 2, st, sw, sh);
    bx = (t - u) / 2; bb = st + sh + 1 + v;
    sl(1, bx, bb, 1);
    dtext("=", 1, 1, bx + B.w, bb);
    sl(2, bx + B.w + ew, bb, 1);
    sl(3, (t - D.w) / 2, st - 1 - D.ds, 1);
    i = needp(sn[0]); // a sum in parentheses: the sum of (1-(-1)^n), not of 1, minus (-1)^n
    t += 2;
    if (i) { dec(MI_LPAREN, sm, t, -ca, h + 1, ca + cd); t += h + 1; }
    sl(0, t, 0, sm);
    if (i) { dec(MI_RPAREN, sm, t + A.w, -ca, h + 1, ca + cd); t += h + 1; }
    cw = t + 2 + A.w;
  } break;
  case K_SER: { // series(f,x,a,n), as lim: column "taylor" over "x->a deg n" (small); then f
#ifdef FLOWCE_KHICAS
    static const char ser[] = "series"; // (KhiCAS + Flow: as KhiCAS labels it)
#else
    static const char ser[] = "taylor";
#endif
    static const char sert[] = "Taylor"; // (results: of infinite degree, "Taylor" over x->a: the series; 6 glyphs at most)
    const int ts = (M->flags & MI_F_IMPLDOT) && infslot(sn[3]), ng = 6;
    const char * lab = ts ? sert : ser;
    int bx, bb, tw = lw(lab, ng, sm), aw = lw("", 1, 1), dw = ts ? 0 : lw(" deg ", 5, 1);
    u = B.w + aw + C.w + dw + (ts ? 0 : D.w); v = mx(sf.asc, mx(B.as, mx(C.as, ts ? 0 : D.as)));
    t = mx(tw, u);
    dtext(lab, ng, sm, (t - tw) / 2, 0);
    bx = (t - u) / 2; bb = f.desc + 1 + v;
    sl(1, bx, bb, 1);
    dtext("", 1, 1, bx + B.w, bb);
    sl(2, bx + B.w + aw, bb, 1);
    if (ts) { if (gm != GM_MEASURE) sl(3, -30000, 0, 1); }
    else {
    dtext(" deg ", 5, 1, bx + B.w + aw + C.w, bb);
    sl(3, bx + B.w + aw + C.w + dw, bb, 1);
    }
    sl(0, t + h, 0, sm);
    cw = t + h + A.w + 2;
  } break;
  case K_LIM: { // column: lim over x->a (results: x->a+ or a-, its 4th argument 1 or -1); then f
    int bx, bb, lmw = lw("lim", 3, sm), aw = lw("\x1e", 1, 1);
    const char * sg = sn[3] ? (ch(T[sn[3]].a) == '-' ? "-" : "+") : "";
    const int sw = *sg ? lw(sg, 1, 1) : 0;
    u = B.w + aw + C.w + sw; v = mx(sf.asc, mx(B.as, C.as));
    t = mx(lmw, u);
    dtext("lim", 3, sm, (t - lmw) / 2, 0);
    bx = (t - u) / 2; bb = f.desc + 1 + v;
    sl(1, bx, bb, 1);
    dtext("\x1e", 1, 1, bx + B.w, bb);
    sl(2, bx + B.w + aw, bb, 1);
    if (sw) { // (- as a bar: the small font's hyphen was a dot; the 1 or -1 itself off the screen)
      const int sx = bx + B.w + aw + C.w, sy = bb - sf.asc / 2;
      if (*sg == '-') dec(MI_HLINE, 1, sx + 1, sy - sf.asc / 3, sw - 1, BAR); else dtext(sg, 1, 1, sx, sy);
      if (gm != GM_MEASURE) sl(3, -30000, 0, 1);
    }
    i = needp(sn[0]); // the limit of (1-(-1)^n), not of 1, minus (-1)^n
    t += h;
    if (i) { dec(MI_LPAREN, sm, t, -ca, h + 1, ca + cd); t += h + 1; }
    sl(0, t, 0, sm);
    if (i) { dec(MI_RPAREN, sm, t + A.w, -ca, h + 1, ca + cd); t += h + 1; }
    cw = t + A.w + 2;
  } break;
  case K_LOGB: { // "log", the base small and lowered (a tall one lower still: its top near mid-letter), then (u)
    const int lg = lw("log", 3, sm);
    dtext("log", 3, sm, 0, 0);
    sl(1, lg + 1, mx((f.asc + 2) / 4, B.as - f.asc * 2 / 5), 1);
    t = lg + 2 + B.w;
    dec(MI_LPAREN, sm, t, -ca, h + 1, ca + cd);
    t += h + 1;
    sl(0, t, 0, sm);
    dec(MI_RPAREN, sm, t + A.w, -ca, h + 1, ca + cd);
    cw = t + A.w + h + 1;
  } break;
  }
}

// Layout recursion depth (measure and place recurse identically). A subtree deeper than
// RMAX (e.g. a long a/b/c/d/... chain, which nests without parser recursion) is drawn as
// plain text, like K_FLAT.
static int rd;
static int kindof(int n) { return rd > RMAX ? (int)K_FLAT : (int)T[n].k; }
static int corec(int n, int k) { return k == K_FLAT ? T[n].a : T[n].c; }

#if defined FLOWCE_KHICAS || defined FLOWCE_VECTORS || defined HOSTGIAC
static int grid_measure(int n, int sm);
#endif
static void measure(int n, int sm) {
  mi_node & d = T[n];
  const mi_font & f = fnt(sm);
  int k, h = f.adv / 2, w, c, first;
  ++rd;
  k = kindof(n); c = corec(n, k); w = (c - d.a) * h;
  d.as = f.asc; d.ds = f.desc;
  if (k < K_EMPTY) { // leaf: leading blanks, glyphs, gaps
    if (k == K_DOT) { const int g = hidedot(n); w += g ? g : h + 2; }
    else if (k == K_PI || k == K_INF || k == K_THETA) w += lw(symlit(k), 1, sm);
    else if (k != K_BLANK) {
      const char * dn = dname(n);
      int uc, ue, ug;
      unitspan(n, c, d.b, sm, uc, ue, ug);
      w += dn ? dw(dn, sm) : ug + tw(uc, ue - uc, sm, style(n, k));
      w += pgap(n, c, f.adv);
      if (k == K_OP) w += 2 * M->opgap;
      if (k == K_SEP) w += h;
    }
    d.w = w;
  } else if (k == K_EMPTY) {
    const char * s;
    int l = (d.f & F_LABEL) && !sm ? label(n, &s) : 0; // a name: in the small font, 3 px in
    d.w = (d.f & F_NOBOX) ? (d.a > 0 && (ch(d.a - 1) == '[' || ch(d.a - 1) == '{') ? f.adv / 3 : 0) // ([]: a gap, not a box)
          : l ? (M->wf ? M->wf(s, l, 1, MI_IT) : l * M->small.adv) + 8 : f.adv;
  }
#if defined FLOWCE_KHICAS || defined FLOWCE_VECTORS || defined HOSTGIAC
  else if (k == K_GROUP && grid_measure(n, sm)) ; // (KhiCAS + Flow: a matrix as a grid)
#endif
  else if (k <= K_CALL) { // row, group, call: items side by side, delimiters as tall as the content
    c = d.kid; w = 0;
    if (k == K_CALL) { measure(c, sm); w = T[c].w; c = T[c].nx; }
    for (first = c; c; c = T[c].nx) {
      measure(c, sm);
      w += T[c].w + (T[c].f & F_IMPL ? 1 : 0);
      d.as = mx(d.as, T[c].as); d.ds = mx(d.ds, T[c].ds);
      if (k != K_ROW && !(d.f & F_HID)) {
        if (c == first) w += (T[c].a - 1 - (k == K_CALL ? T[d.kid].b : d.a)) * h + h + 1;
        if (!T[c].nx && (d.f & F_CLOSED)) w += (d.b - 1 - T[c].b) * h + h + 1;
      }
    }
    d.w = w;
  } else { // 2D construct
    if (k == K_POW || k == K_SUBS) measure(d.kid, sm);
    for (int i = 0, s; (s = slot(n, i)); ++i) measure(s, sfont(k, i, sm));
    gm = GM_MEASURE; by0 = -f.asc; by1 = f.desc;
    cons(n, 0, 0, sm);
    d.w = cw; d.as = -by0; d.ds = by1;
  }
  --rd;
}

// ---------------------------------------------------------------- caret positions
// emit() receives every position 0..len in increasing order; for the same position the
// deepest claim wins (a slot edge beats the row boundary at the same index). The previous
// position is kept pending and handed to deliver() once it is final.
// Each position also records which 2D constructs it was emitted inside (ck: stack of
// construct nodes being placed). A construct's own edges belong to the parent row. A
// power's base line (edges included) is "weakly" inside the power: as a candidate it is
// inside (down from the exponent reaches it), as the caret it is not (up from the main
// line still returns -1). Structure positions inherit everything from the position they
// alias.
enum { MD_LOC, MD_LEFT, MD_RIGHT, MD_UP, MD_DOWN };
static int md, tgt, pp, pd, pc, px, py, ph, lx, ly, lh, rs, rx, ry, rh, res, ckn, tkn, cp, bl, bk[5];
static unsigned char ck[MAXC], tk[MAXC]; // constructs enclosing the current / target position
// cp: length of the common prefix of ck and tk (target chain), maintained by push/pop
// bl: stack depth while emitting the base line of the innermost power, else -1

static void push(int n) {
  if (ckn < MAXC) ck[ckn] = n;
  if (cp == ckn && ckn < tkn && tk[ckn] == n) cp = ckn + 1;
  ++ckn;
}
static void pop() { if (cp >= ckn) cp = ckn - 1; --ckn; }

static void cand(int p, int x, int y, int h, int c) { // up/down candidate
  int t = y, b = y + h, ct = ly, cb = ly + lh, q = mx(1, (M->small.asc + M->small.desc) / 2), key[5], i;
  if (!c) return; // only positions inside the target's 2D constructs (top level: -1)
  if (md == MD_UP) { t = -b; b = -y; ct = -cb; cb = -ly; } // mirror: up becomes down
  // tier 0: entirely below (gap); tier 1: partially lower (center distance, doubled).
  // Distances are quantized (half a small line) so that rows a pixel or two apart tie
  // and the smallest |dx| decides.
  if (t >= cb) { key[1] = 0; key[2] = (t - cb) / q; }
  else if ((t >= ct && b > cb) || (t > ct && b >= cb)) { key[1] = 1; key[2] = (t + b - ct - cb) / (2 * q); }
  else return;
  key[0] = tkn - c; // innermost shared construct first
  key[3] = x > lx ? x - lx : lx - x;
  key[4] = p;
  for (i = 0; i < 5 && key[i] == bk[i]; ++i) {}
  if (bk[4] < 0 || (i < 5 && key[i] < bk[i]))
    for (i = 0; i < 5; ++i) bk[i] = key[i];
}

static void deliver(int p, int x, int y, int h, int c) {
  int same = x == lx && y == ly && h == lh;
  if (md == MD_LOC) { if (p == tgt) { lx = x; ly = y; lh = h; } }
  else if (md == MD_LEFT) {
    if (p >= tgt) return;
    if (x != rx || y != ry || h != rh) { rs = p; rx = x; ry = y; rh = h; } // run of equal locations
    if (!same) res = rs;
  } else if (md == MD_RIGHT) { if (p > tgt && res < 0 && !same) res = p; }
  else if (p != tgt) cand(p, x, y, h, c);
}

static void emit(int p, int x, int y, int h, int d, int c) {
  if (p == pp) { if (d < pd) return; }
  else {
    if (p < pp || (pp >= 0 && p != pp + 1)) MI_ERR();
    if (p < pp) return;
    if (pp >= 0) deliver(pp, px, py, ph, pc);
  }
  pp = p; px = x; py = y; ph = h; pd = d; pc = c;
  if (p == tgt && md == MD_LOC) {
    tkn = mn(ckn - (ckn == bl), MAXC); // on a power's base line: not inside that power
    for (int i = 0; i < tkn; ++i) tk[i] = ck[i];
  }
}
static void alias(int p, int e) { for (; p < e; ++p) emit(p, px, py, ph, pd, pc); } // structure
static void P(int p, int x, int y, int sm, int d) {
  const mi_font & f = fnt(sm);
  emit(p, x, y - f.asc, f.asc + f.desc, d, cp);
}

// ---------------------------------------------------------------- place
// Draws node n at (x, baseline y); emits positions (a,b] (a itself belongs to the caller,
// a construct may re-claim it from a deeper slot). dp: slot depth.
#if defined FLOWCE_KHICAS || defined FLOWCE_VECTORS || defined HOSTGIAC
// KhiCAS + Flow: a matrix typed [[a,b],[c,d]] (2 to GMAX rows of the same 1 to GMAX cells, all its
// brackets closed) drawn as KhiCAS's editor draws it, a grid in tall brackets, the cells centered in
// their columns; a cell: the nodes between two separators of its row. Its brackets and commas are
// not drawn: their positions are the cell's edge before them (the caret steps cell to cell).
// mgrid: its rows (0: not a matrix), rw: their groups, nc: the cells of a row
enum { GMAX = 8, GPAD = 2, GGAP = 3 };
static int is_comma(int e) { return T[e].k == K_SEP && S[T[e].c] == ','; }
static int row_first(int g) { return T[T[g].kid].k == K_ROW ? T[T[g].kid].kid : T[g].kid; }
static int mgrid(int n, int * rw, int * nc) {
  const mi_node & d = T[n];
  if (S[d.c] != '[' || !(d.f & F_CLOSED) || (d.f & F_HID)) return 0;
  int r = 0, c0 = 0, want = 1; // want: a row next, else a separator
  for (int q = row_first(n); q; q = T[q].nx, want = !want) {
    if (!want) { if (!is_comma(q)) return 0; continue; }
    const mi_node & g = T[q];
    if (g.k != K_GROUP || S[g.c] != '[' || !(g.f & F_CLOSED) || r == GMAX || (T[g.kid].f & F_NOBOX)) return 0;
    int c = 1;
    for (int e = row_first(q); e; e = T[e].nx) c += is_comma(e);
    if (c > GMAX || (r && c != c0)) return 0;
    c0 = c; rw[r++] = q;
  }
  if (want || r < 2) return 0; // (it ends with a separator; one row: a list)
  *nc = c0;
  return r;
}
// the columns' widths, the rows' ascents and descents, from the measured cells
static void grid_geo(const int * rw, int nr, int nc, short * cw, short * ra, short * rds) {
  for (int j = 0; j < nc; ++j) cw[j] = 0;
  for (int i = 0; i < nr; ++i) {
    int j = 0, w = 0;
    ra[i] = rds[i] = 0;
    for (int e = row_first(rw[i]); ; e = T[e].nx) {
      if (!e || is_comma(e)) { if (w > cw[j]) cw[j] = (short)w; w = 0; ++j; if (!e) break; continue; }
      w += T[e].w + (T[e].f & F_IMPL ? 1 : 0);
      if (T[e].as > ra[i]) ra[i] = T[e].as;
      if (T[e].ds > rds[i]) rds[i] = T[e].ds;
    }
  }
}
static int grid_measure(int n, int sm) {
  int rw[GMAX], nc, nr = mgrid(n, rw, &nc);
  if (!nr) return 0;
  for (int i = 0; i < nr; ++i)
    for (int e = row_first(rw[i]); e; e = T[e].nx)
      if (!is_comma(e)) measure(e, sm);
  short cw[GMAX], ra[GMAX], rds[GMAX];
  grid_geo(rw, nr, nc, cw, ra, rds);
  const mi_font & f = fnt(sm);
  int w = 2 * (f.adv / 2 + 1 + GPAD), h = 0;
  for (int j = 0; j < nc; ++j) w += cw[j] + (j ? f.adv : 0);
  for (int i = 0; i < nr; ++i) h += ra[i] + rds[i] + (i ? GGAP : 0);
  mi_node & d = T[n];
  d.w = (short)w; d.as = (short)(h / 2 + f.asc / 3); d.ds = (short)mx(h - d.as, f.desc); // (centered on the axis)
  return 1;
}
static void place(int n, int x, int y, int dp, int sm);
static int grid_place(int n, int x, int y, int dp, int sm) {
  int rw[GMAX], nc, nr = mgrid(n, rw, &nc);
  if (!nr) return 0;
  const mi_node & d = T[n];
  const mi_font & f = fnt(sm);
  short cw[GMAX], ra[GMAX], rds[GMAX];
  grid_geo(rw, nr, nc, cw, ra, rds);
  const int bw = f.adv / 2 + 1, top = y - d.as, h = d.as + d.ds;
  op(MI_LBRACKET, sm, x, top, bw, h, d.c, 1, 0);
  op(MI_RBRACKET, sm, x + d.w - bw, top, bw, h, d.b - 1, 1, 0);
  push(n);
  int p = d.a, yy = top; // p: the last position emitted (d.a: the caller's)
  for (int i = 0; i < nr; ++i) {
    yy += (i ? GGAP : 0) + ra[i]; // row i's baseline
    int xx = x + bw + GPAD;
    for (int e = row_first(rw[i]), j = 0; ; ++j) {
      int w = 0, q;
      for (q = e; q && !is_comma(q); q = T[q].nx) w += T[q].w + (T[q].f & F_IMPL ? 1 : 0);
      int cx = xx + (cw[j] - w) / 2;
      alias(p + 1, T[e].a); // (brackets, commas: as the edge before them)
      P(T[e].a, cx, yy, sm, dp + 1);
      for (q = e; q && !is_comma(q); q = T[q].nx) {
        if (T[q].f & F_IMPL) ++cx;
        place(q, cx, yy, dp + 1, sm);
        cx += T[q].w; p = T[q].b;
      }
      xx += cw[j] + f.adv;
      if (!q) break;
      e = T[q].nx;
    }
    yy += rds[i];
  }
  alias(p + 1, d.b);
  pop();
  P(d.b, x + d.w, y, sm, dp);
  return 1;
}
#endif
static void place(int n, int x, int y, int dp, int sm) {
  const mi_node & d = T[n];
  const mi_font & f = fnt(sm);
  int k, c, h = f.adv / 2, p, xx = x;
  ++rd;
  k = kindof(n); c = corec(n, k);
  if (k < K_EMPTY) { // leaf
    for (p = d.a + 1; p <= c; ++p) { xx += h; P(p, xx, y, sm, dp); } // leading blanks
    if (c < d.b) {
      int gx = xx + (k == K_OP ? M->opgap : 0) + pgap(n, c, f.adv);
      // (the product's dot on the math axis, as high as the middle of +: lower, it read as a decimal point)
      if (k == K_DOT) { if (!hidedot(n)) op(MI_DOT, sm, gx, y - f.ax - 1, h + 2, 3, c, 1, 0); }
      else {
        int st = style(n, k), sy = k == K_PI || k == K_INF || k == K_THETA;
        const char * dn = sy ? 0 : dname(n);
        int uc, ue, ug;
        unitspan(n, c, d.b, sm, uc, ue, ug);
        if ((uc != c || ue != d.b) && !sy && !dn) { // (DeltaCE) a unit: its text without the _, after a thin space
          op(MI_TEXT, sm, gx + ug, y, tw(uc, ue - uc, sm, st), f.asc + f.desc, uc, ue - uc, 0, st);
          for (p = c + 1; p < d.b; ++p)
            if (p > uc && p < ue && gstart(p)) P(p, gx + ug + tw(uc, p - uc, sm, st), y, sm, dp);
            else if (p == uc) P(p, gx + ug, y, sm, dp);
            else alias(p, p + 1);
        } else {
        op(MI_TEXT, sm, gx, y, sy ? lw(symlit(k), 1, sm) : dn ? dw(dn, sm) : tw(c, d.b - c, sm, st),
           f.asc + f.desc, c, d.b - c, sy ? symlit(k) : dn, sy ? (int)MI_SYM : st);
        for (p = c + 1; p < d.b; ++p) // inside a glyph or a built-in function's name (sin is one
          if (k < K_PI && k != K_OP && !kfn(n) && gstart(p)) P(p, gx + tw(c, p - c, sm, st), y, sm, dp);
          else alias(p, p + 1);         // unit: the arrows stepped into it, s0in(x) was typed; <= is one glyph)
        }
      }
    }
    P(d.b, x + d.w, y, sm, dp);
  } else if (k == K_EMPTY) {
    const char * s;
    int l = (d.f & F_LABEL) && !sm ? label(n, &s) : 0;
    if (l) { // a box down to the descent, the argument's name centered in it
      const mi_font & g = fnt(1);
      int top = y - f.asc + 2, bh = f.asc + f.desc - 3;
      op(MI_BOX, sm, x + 1, top, d.w - 2, bh, d.a, 0, 0);
      op(MI_HINT, 1, x + 4, top + (bh - g.asc - g.desc) / 2 + g.asc, d.w - 8, g.asc + g.desc, d.a, l, s, MI_IT);
    } else if (!(d.f & F_NOBOX)) op(MI_BOX, sm, x + 1, y - f.asc + 2, f.adv - 2, f.asc - 2, d.a, 0, 0);
#if defined FLOWCE_KHICAS || defined FLOWCE_VECTORS || defined HOSTGIAC
  } else if (k == K_GROUP && grid_place(n, x, y, dp, sm)) { // (KhiCAS + Flow: a matrix as a grid)
#endif
  } else if (k <= K_CALL) { // row, visible group, call
    int vis = k != K_ROW && !(d.f & F_HID), code = MI_LPAREN, last;
    c = d.kid; p = d.a;
    if (k == K_CALL) { place(c, x, y, dp, sm); xx += T[c].w; p = T[c].b; c = T[c].nx; }
    if (vis) {
      code += 2 * otype(ch(T[c].a - 1));
#if defined FLOWCE_VECTORS || defined HOSTGIAC
      if (code == MI_LBRACKET) code = MI_LANGLE; // (M3: a vector as the course writes it, <1,-1,0>; a matrix stays a grid in [ ])
#endif
      for (++p; p < T[c].a; ++p) { xx += h; P(p, xx, y, sm, dp); }
      op(code, sm, xx, y - d.as, h + 1, d.as + d.ds, T[c].a - 1, 1, 0);
      xx += h + 1;
      P(T[c].a, xx, y, sm, dp);
    }
    for (last = c; c; c = T[c].nx) {
      if (T[c].f & F_IMPL) ++xx;
      place(c, xx, y, dp, sm);
      xx += T[c].w; last = c;
    }
    if (vis && (d.f & F_CLOSED)) {
      for (p = T[last].b + 1; p < d.b; ++p) { xx += h; P(p, xx, y, sm, dp); }
      op(code + 1, sm, xx, y - d.as, h + 1, d.as + d.ds, d.b - 1, 1, 0);
      P(d.b, xx + h + 1, y, sm, dp);
    }
  } else { // 2D construct: decorations, [base], slots in buffer order, structure between
    int obl = bl;
    gm = GM_DECO; cons(n, x, y, sm);
    push(n);
    p = d.a;
    if (k == K_POW || k == K_SUBS) { // the base line, edges included, is weakly inside the power
      bl = ckn;
      P(p, x, y, sm, dp);
      place(d.kid, x, y, dp, sm);
      p = T[d.kid].b;
    }
    for (int i = 0, s; (s = slot(n, i)); ++i) {
      gm = i; cons(n, x, y, sm);
      int sx = gx, sy = gy, ss = gs;
      alias(p + 1, T[s].a);
      bl = -1;
      P(T[s].a, sx, sy, ss, dp + 1);
      place(s, sx, sy, dp + 1, ss);
      p = T[s].b;
    }
    bl = k == K_POW || k == K_SUBS ? ckn : obl;
    alias(p + 1, d.b);
    if (k != K_POW && k != K_SUBS) pop();
    P(d.b, x + d.w, y, sm, dp);
    if (k == K_POW || k == K_SUBS) pop();
    bl = obl;
  }
  --rd;
}

// ---------------------------------------------------------------- API
static int prep(const char * s, int len, const mi_metrics & m) {
  S = s; L = s && len > 0 ? mn(len, 30000) : 0; M = &m;
  int r = parse();
  rd = 0;
  if (r) measure(r, 0);
  return r;
}

#ifdef FLOWCE_KHICAS
// KhiCAS + Flow's selection (its 2D editor's): the parts of s as laid out. sel_find: the deepest node
// whose span holds [a,b), the nodes from the root to it in path; its depth
static int sel_find(int n, int a, int b, int * path, int d) {
  path[d] = n;
  for (int c = T[n].kid; c; c = T[c].nx)
    if (T[c].a <= a && b <= T[c].b && T[c].b > T[c].c && d < 31) return sel_find(c, a, b, path, d + 1);
  return d;
}
// the matrix grid whose cell holds the caret (the innermost): its rows, *row and *col the caret's,
// at[i] the end of row i's cell *col (a new column's comma goes there), *rend the position after the
// caret's row's ']'
int mi_grid_cell(const char * s, int len, int caret, int * row, int * col, int * nr, int * nc, int * at, int * rend, const mi_metrics & m) {
  if (!prep(s, len, m)) return 0;
  int best = 0, rw[GMAX], n, r = 0, c = 0;
  for (n = 1; n < nn; ++n)
    if (T[n].k == K_GROUP && T[n].a < caret && caret < T[n].b && (!best || T[n].b - T[n].a < T[best].b - T[best].a) && mgrid(n, rw, &c)) best = n;
  if (!best || !(r = mgrid(best, rw, &c))) return 0;
  *row = -1;
  for (int i = 0; i < r; ++i)
    if (T[rw[i]].a < caret && caret < T[rw[i]].b) {
      *row = i; *col = 0; *rend = T[rw[i]].b;
      for (int e = row_first(rw[i]); e; e = T[e].nx)
        if (is_comma(e) && T[e].a < caret) ++*col;
    }
  if (*row < 0) return 0;
  for (n = 1; n < nn; ++n) // (in a call, a group or a construct inside the cell: its own comma)
    if (T[n].k >= K_GROUP && T[rw[*row]].a < T[n].a && T[n].a < caret && caret < T[n].b) return 0;
  for (int i = 0; i < r; ++i) {
    int j = 0;
    at[i] = T[rw[i]].b - 1; // (its ']': after its last cell)
    for (int e = row_first(rw[i]); e; e = T[e].nx)
      if (is_comma(e) && j++ == *col) { at[i] = T[e].a; break; }
  }
  *nr = r; *nc = c;
  return 1;
}
int mi_select(const char * s, int len, int * a, int * b, int dir, const mi_metrics & m) {
  const int r = prep(s, len, m);
  if (!r) return 0;
  int path[32], d = sel_find(r, *a, *b, path, 0), n = path[d];
  if (dir < 0) { if (T[n].b <= T[n].c) return 0; *a = T[n].c; *b = T[n].b; return 1; } // the part at the caret
  if (dir == 0) { // up: the first part around it (not hidden parentheses: they look the same)
    for (int i = d - 1; i >= 0; --i)
      if ((T[path[i]].c < *a || T[path[i]].b > *b) && !(T[path[i]].k == K_GROUP && (T[path[i]].f & F_HID))) { *a = T[path[i]].c; *b = T[path[i]].b; return 1; }
    return 0;
  }
  if (dir == 1) { // down: its first part
    for (int c = T[n].kid; c; c = T[c].nx)
      if (T[c].b > T[c].c && (T[c].c > *a || T[c].b < *b)) { *a = T[c].c; *b = T[c].b; return 1; }
    return 0;
  }
  for (int i = d; i > 0; --i) { // left, right: the part before or after it, at the first level that has one
    int p = path[i - 1], prev = 0;
    for (int c = T[p].kid; c; prev = c, c = T[c].nx)
      if (c == path[i]) {
        int t = dir == 2 ? prev : T[c].nx;
        while (t && T[t].b <= T[t].c) t = dir == 2 ? 0 : T[t].nx;
        if (t) { *a = T[t].c; *b = T[t].b; return 1; }
        break;
      }
  }
  return 0;
}
#endif
static void run(int r, int mode, int target) { // one place pass
  md = mode; tgt = target; pp = -1; ckn = rd = cp = 0; bl = -1;
  P(0, 0, 0, 0, 0);
  if (r) place(r, 0, 0, 0, 0);
  if (pp >= 0) deliver(pp, px, py, ph, pc);
}
static int clampc(int c) { return c < 0 ? 0 : c > L ? L : c; }

bool mi_size_only;
void mi_build(const char * s, int len, int caret, const mi_metrics & m, mi_layout & out) {
  int r = prep(s, len, m);
  out.ops.clear();
  lx = ly = lh = 0;
  if (!mi_size_only) {
    out.ops.reserve(nops + 1);
    OUT = &out;
    run(r, MD_LOC, caret < 0 ? -1 : clampc(caret));
    OUT = 0;
  }
  out.width = r ? T[r].w : 0;
  out.asc = mx(m.big.asc, r ? T[r].as : 0);
  out.desc = mx(m.big.desc, r ? T[r].ds : 0);
  out.cx = lx; out.cy = ly; out.ch = lh;
}

// LEFT/RIGHT walk what is drawn: in the constructs whose slots are not drawn in buffer order
// (bounds, index, variable left of the body), the arrows visit the slots in drawn order: right
// from beside a construct enters its first drawn slot, out of a slot to the next drawn one, out
// of the last one beside the construct; left the same, mirrored. vorder: the drawn order.
static int vorder(int k, int * o) {
  static const signed char t[][5] = {{K_DEFINT, 2, 3, 0, 1}, {K_SUM, 1, 2, 3, 0}, {K_LIM, 1, 2, 0, -1},
                                     {K_DIFF, 1, 0, -1, -1}, {K_SURD, 1, 0, -1, -1}, {K_SER, 1, 2, 3, 0},
                                     {K_LOGB, 1, 0, -1, -1}};
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); ++i)
    if (t[i][0] == k) {
      int n = 0;
      while (n < 4 && t[i][n + 1] >= 0) { o[n] = t[i][n + 1]; ++n; }
      return n;
    }
  return 0;
}
static int vmove(int c, int right) { // the caret's new position, -1: buffer order applies
  int o[4], m, best = -1, bs = 0, bi = 0, n, i, s;
  for (n = 1; n < nn; ++n) // in the text of such a construct (name, commas, parens): where it is drawn
    if (vorder(T[n].k, o) && T[n].a < c && c < T[n].b && (best < 0 || T[n].b - T[n].a < bs)) {
      for (i = 0; (s = slot(n, i)) && !(T[s].a <= c && c <= T[s].b); ++i) {}
      if (!s) { best = n; bs = T[n].b - T[n].a; }
    }
  if (best >= 0) { // before its first slot: beside it; else the end of the slot before
    int e = T[best].a;
    for (i = 0; (s = slot(best, i)); ++i)
      if (T[s].b < c) e = T[s].b;
    c = e;
    best = -1;
  }
  for (n = 1; n < nn; ++n) // beside a construct (the outermost one there): enter it (after it:
    if (vorder(T[n].k, o) && (right ? T[n].a == c : T[n].b == c && (T[n].f & F_CLOSED)) // closed)
        && (best < 0 || T[n].b - T[n].a > bs)) {
      best = n; bs = T[n].b - T[n].a;
    }
  if (best >= 0) {
    m = vorder(T[best].k, o);
    s = slot(best, o[right ? 0 : m - 1]);
    return s ? (right ? T[s].a : T[s].b) : -1;
  }
  for (n = 1; n < nn; ++n) // the innermost slot of such a construct around the caret (a power or a
    if (vorder(T[n].k, o))  // fraction ending a body ends with it: the body's end leaves the body)
      for (i = 0; (s = slot(n, i)); ++i)
        if (T[s].a <= c && c <= T[s].b && (best < 0 || T[s].b - T[s].a < bs)) { best = n; bi = i; bs = T[s].b - T[s].a; }
  if (best < 0) return -1;
  m = vorder(T[best].k, o);
  s = slot(best, bi);
  if (c != (right ? T[s].b : T[s].a)) return -1; // inside the slot: as usual
  for (i = 0; i < m && o[i] != bi; ++i) {}
  i += right ? 1 : -1;
  if (i < 0) return T[best].a;
  if (i >= m) return T[best].b;
  s = slot(best, o[i]);
  return right ? T[s].a : T[s].b;
}

int mi_move(const char * s, int len, int caret, int dir, const mi_metrics & m) {
  int r = prep(s, len, m), c = clampc(caret);
  if (r && (dir == 0 || dir == 1)) {
    int v = vmove(c, dir);
    if (v >= 0) return v;
  }
  lx = ly = lh = tkn = 0;
  run(r, MD_LOC, c); // location (and enclosing constructs) of the caret
  if (dir < 0 || dir > 3) return c;
  res = bk[4] = -1; rx = -30000;
  run(r, MD_LEFT + dir, c);
  if (dir < 2) return res < 0 ? c : res;
  return bk[4];
}

int mi_backspace(const char * s, int len, int caret, int & from, int & to, const mi_metrics & m) {
  int r = prep(s, len, m), c = clampc(caret), i = c - 1, n = r, k, nx, j, q, lv = 0;
  from = to = c;
  if (c <= 0 || !r) return c;
  for (;;) { // innermost node owning char i
    k = ++lv > RMAX ? (int)K_FLAT : (int)T[n].k; nx = 0; // same depth rule as measure/place
    if (k < K_EMPTY) break;
    if (k <= K_CALL) {
      for (q = T[n].kid; q; q = T[q].nx)
        if (T[q].a <= i && i < T[q].b) nx = q;
    } else {
      if ((k == K_POW || k == K_SUBS) && i < T[T[n].kid].b) nx = T[n].kid;
      for (j = 0; (q = slot(n, j)); ++j)
        if (T[q].a <= i && i < T[q].b) nx = q;
      if (!nx) { // hidden structure char of construct n
        for (j = 0; (q = slot(n, j)); ++j) // the default variable x (k for sum) counts as empty
          if (T[q].k != K_EMPTY && !(j == 1 && k >= K_INT && k <= K_LIM && T[q].k == K_TEXT &&
                                       namei(q, k == K_SUM ? "k" : "x")))
            return mi_move(s, len, c, 0, m); // a slot is not empty: act like LEFT
        j = k == K_POW || k == K_SUBS ? T[T[n].kid].b : T[n].a; // empty template: delete it whole
        while (j < L && blank(ch(j))) ++j;
        from = j; to = T[n].b;
        return j;
      }
    }
    if (!nx) break; // delimiter or blank of a visible group/call
    n = nx;
  }
  // visible char: delete one glyph
  from = i; to = c;
  if (k == K_PI || k == K_INF || k == K_THETA || k == K_OP) { if (i >= T[n].c) { from = T[n].c; to = T[n].b; } } // (<= => as a whole)
  else {
    while (from > T[n].a && !gstart(from)) --from;
    while (to < T[n].b && !gstart(to)) ++to;
  }
  return from;
}

static const mi_template tpl[MI_T_COUNT] = {
  {"()/()", 1}, {"/()", 2}, {"^()", 2}, {"^2", 2}, {"sqrt()", 5}, {"surd(,)", 5}, {"abs()", 4},
  {"integrate(,x)", 10}, {"integrate(,x,,)", 10}, {"diff(,x)", 5}, {"sum(,k,,)", 4},
  {"limit(,x,)", 6}, {"e^()", 3}};

const mi_template & mi_get_template(int kind) {
  return tpl[kind >= 0 && kind < MI_T_COUNT ? kind : 0];
}

const mi_metrics mi_default_metrics = {{8, 14, 4, 0}, {6, 9, 3, 0}, 2, 0, 0, 0, 0, 0, 0}; // (ax 0: the bars at the baseline, as before the axis came)
