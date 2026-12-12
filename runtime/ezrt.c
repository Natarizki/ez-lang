#define _POSIX_C_SOURCE 200809L
#include "ezrt.h"

#include <errno.h>
#include <locale.h>
#include <strings.h>
#include <ctype.h>

int ez_line = 0;

void ez_boot(void) { setlocale(LC_NUMERIC, "C"); }

static EzTryFrame *ez_try_top = NULL;
static char ez_try_buf[1024];

void ez_try_push(EzTryFrame *f) {
  f->prev = ez_try_top;
  ez_try_top = f;
}

void ez_try_pop(void) {
  if (ez_try_top) ez_try_top = ez_try_top->prev;
}

EzStr *ez_try_message(void) {
  return ez_str_new(ez_try_buf);
}

void ez_panic(const char *msg) {
  fflush(stdout);
  if (ez_try_top) {
    if (ez_line > 0)
      snprintf(ez_try_buf, sizeof ez_try_buf, "line %d: %s", ez_line, msg);
    else
      snprintf(ez_try_buf, sizeof ez_try_buf, "%s", msg);
    longjmp(ez_try_top->jb, 1);
  }
  if (ez_line > 0) fprintf(stderr, "error: line %d: %s\n", ez_line, msg);
  else fprintf(stderr, "error: %s\n", msg);
  exit(1);
}

void *ez_alloc(size_t n) {
  void *p = malloc(n ? n : 1);
  if (!p) {
    fputs("error: out of memory\n", stderr);
    exit(1);
  }
  memset(p, 0, n ? n : 1);
  return p;
}

static void *ez_malloc(size_t n) {
  void *p = malloc(n ? n : 1);
  if (!p) {
    fputs("error: out of memory\n", stderr);
    exit(1);
  }
  return p;
}

static void *ez_realloc(void *p, size_t n) {
  void *q = realloc(p, n ? n : 1);
  if (!q) {
    fputs("error: out of memory\n", stderr);
    exit(1);
  }
  return q;
}

#define EZ_IMMORTAL_REFS ((size_t)-1)

EzStr *ez_str_from(const char *s, size_t len) {
  EzStr *r = (EzStr *)ez_alloc(sizeof(EzStr) + len + 1);
  r->refs = 1;
  r->len = len;
  if (len) memcpy(r->data, s, len);
  r->data[len] = '\0';
  return r;
}

EzStr *ez_str_new(const char *s) { return ez_str_from(s, strlen(s)); }

EzStr *ez_str_permanent(const char *s, size_t len) {
  EzStr *r = ez_str_from(s, len);
  r->refs = EZ_IMMORTAL_REFS;
  return r;
}

EzStr *ez_str_retain(EzStr *s) {
  if (s && s->refs != EZ_IMMORTAL_REFS) s->refs++;
  return s;
}

void ez_str_release(EzStr *s) {
  if (!s || s->refs == EZ_IMMORTAL_REFS) return;
  if (--s->refs == 0) free(s);
}

EzStr *ez_str_clone(EzStr *s) { return s ? ez_str_from(s->data, s->len) : NULL; }

void ez_value_retain(EzValue v) {
  if (v.tag == EZ_TEXT) (void)ez_str_retain(v.as.s);
  else if (v.tag == EZ_LIST) (void)ez_list_retain(v.as.l);
}

void ez_value_release(EzValue v) {
  if (v.tag == EZ_TEXT) ez_str_release(v.as.s);
  else if (v.tag == EZ_LIST) ez_list_release(v.as.l);
}

EzList *ez_list_new(void) {
  EzList *l = (EzList *)ez_malloc(sizeof(EzList));
  l->refs = 1;
  l->len = 0;
  l->cap = 0;
  l->items = NULL;
  return l;
}

EzList *ez_list_retain(EzList *l) {
  if (l && l->refs != EZ_IMMORTAL_REFS) l->refs++;
  return l;
}

void ez_list_release(EzList *l) {
  if (!l || l->refs == EZ_IMMORTAL_REFS) return;
  if (--l->refs != 0) return;
  for (size_t i = 0; i < l->len; i++) ez_value_release(l->items[i]);
  free(l->items);
  free(l);
}

EzList *ez_list_from(int64_t n, EzValue *items) {
  EzList *l = ez_list_new();
  if (n > 0) {
    l->items = (EzValue *)ez_malloc(sizeof(EzValue) * (size_t)n);
    memcpy(l->items, items, sizeof(EzValue) * (size_t)n);
    l->len = l->cap = (size_t)n;
    for (int64_t i = 0; i < n; i++) {
      EzTag tag = l->items[i].tag;
      if (tag == EZ_TEXT || tag == EZ_LIST) ez_value_retain(l->items[i]);
    }
  }
  return l;
}

EzList *ez_list_append(EzList *l, EzValue v) {
  ez_list_push(l, v);
  return l;
}

EzList *ez_list_range(int64_t start, int64_t end, bool inclusive) {
  EzList *l = ez_list_new();
  if (inclusive) {
    for (int64_t i = start;; i++) {
      ez_list_push(l, ez_val_int(i));
      if (i >= end) break;
    }
  } else {
    for (int64_t i = start; i < end; i++) ez_list_push(l, ez_val_int(i));
  }
  return l;
}

void ez_list_push(EzList *l, EzValue v) {
  if (l->len == l->cap) {
    size_t nc = l->cap ? l->cap * 2 : 8;
    l->items = (EzValue *)ez_realloc(l->items, sizeof(EzValue) * nc);
    l->cap = nc;
  }
  if (v.tag == EZ_TEXT || v.tag == EZ_LIST) ez_value_retain(v);
  l->items[l->len++] = v;
}

EzValue ez_list_get(EzList *l, int64_t i) {
  if (!l || i < 0 || (size_t)i >= l->len) ez_panic("list index out of range");
  return l->items[i];
}

void ez_list_set(EzList *l, int64_t i, EzValue v) {
  if (!l || i < 0 || (size_t)i >= l->len) ez_panic("list index out of range");
  if (v.tag == EZ_TEXT || v.tag == EZ_LIST) ez_value_retain(v);
  EzValue old = l->items[i];
  l->items[i] = v;
  if (old.tag == EZ_TEXT || old.tag == EZ_LIST) ez_value_release(old);
}

int64_t ez_list_len(EzList *l) { return l ? (int64_t)l->len : 0; }

EzTable *ez_table_new(int64_t ncols) {
  EzTable *t = (EzTable *)ez_malloc(sizeof(EzTable));
  t->ncols = ncols > 0 ? ncols : 0;
  t->len = 0;
  t->cap = 0;
  t->cells = NULL;
  return t;
}

int64_t ez_table_len(EzTable *t) { return t ? (int64_t)t->len : 0; }

void ez_table_push(EzTable *t, EzValue *row) {
  if (t->len == t->cap) {
    size_t nc = t->cap ? t->cap * 2 : 8;
    t->cells = (EzValue *)ez_realloc(t->cells, sizeof(EzValue) * nc * (size_t)t->ncols);
    t->cap = nc;
  }
  for (int64_t c = 0; c < t->ncols; c++) {
    EzTag tag = row[c].tag;
    if (tag == EZ_TEXT || tag == EZ_LIST) ez_value_retain(row[c]);
  }
  memcpy(&t->cells[t->len * (size_t)t->ncols], row,
         sizeof(EzValue) * (size_t)t->ncols);
  t->len++;
}

void ez_table_free(EzTable *t) {
  if (!t) return;
  for (size_t i = 0; i < t->len * (size_t)t->ncols; i++) ez_value_release(t->cells[i]);
  free(t->cells);
  free(t);
}

EzValue ez_table_get(EzTable *t, int64_t row, int64_t col) {
  if (!t || row < 0 || (size_t)row >= t->len || col < 0 || col >= t->ncols)
    ez_panic("table access out of range");
  return t->cells[(size_t)row * (size_t)t->ncols + (size_t)col];
}

static int ez_value_cmp(EzValue a, EzValue b) {
  if (a.tag == EZ_INT && b.tag == EZ_INT)
    return (a.as.i > b.as.i) - (a.as.i < b.as.i);
  if (a.tag == EZ_DEC && b.tag == EZ_DEC)
    return (a.as.d > b.as.d) - (a.as.d < b.as.d);
  if (a.tag == EZ_INT && b.tag == EZ_DEC) {
    double x = (double)a.as.i;
    return (x > b.as.d) - (x < b.as.d);
  }
  if (a.tag == EZ_DEC && b.tag == EZ_INT) {
    double y = (double)b.as.i;
    return (a.as.d > y) - (a.as.d < y);
  }
  if (a.tag == EZ_TEXT && b.tag == EZ_TEXT) return ez_str_cmp(a.as.s, b.as.s);
  if (a.tag == EZ_BOOL && b.tag == EZ_BOOL) return (int)a.as.b - (int)b.as.b;
  return 0;
}

void ez_table_sort_indices(EzTable *t, EzList *idx, int64_t col, bool desc) {
  size_t n = idx->len;
  if (n < 2) return;
  EzValue *tmp = (EzValue *)ez_malloc(sizeof(EzValue) * n);
  for (size_t width = 1; width < n; width *= 2) {
    for (size_t lo = 0; lo < n; lo += 2 * width) {
      size_t mid = lo + width < n ? lo + width : n;
      size_t hi = lo + 2 * width < n ? lo + 2 * width : n;
      size_t i = lo, j = mid, k = lo;
      while (i < mid && j < hi) {
        int c = ez_value_cmp(ez_table_get(t, idx->items[i].as.i, col),
                             ez_table_get(t, idx->items[j].as.i, col));
        if (desc) c = -c;
        if (c <= 0) {
          tmp[k++] = idx->items[i++];
        } else {
          tmp[k++] = idx->items[j++];
        }
      }
      while (i < mid) tmp[k++] = idx->items[i++];
      while (j < hi) tmp[k++] = idx->items[j++];
    }
    memcpy(idx->items, tmp, sizeof(EzValue) * n);
  }
  free(tmp);
}

void ez_put(const char *s) { fputs(s, stdout); }

/* ---------- string builtins ---------- */

int64_t ez_str_len(EzStr *s) { return (int64_t)s->len; }

EzStr *ez_str_upper(EzStr *s) {
  EzStr *r = ez_str_from(s->data, s->len);
  for (size_t i = 0; i < r->len; i++)
    r->data[i] = (char)toupper((unsigned char)r->data[i]);
  return r;
}

EzStr *ez_str_lower(EzStr *s) {
  EzStr *r = ez_str_from(s->data, s->len);
  for (size_t i = 0; i < r->len; i++)
    r->data[i] = (char)tolower((unsigned char)r->data[i]);
  return r;
}

EzStr *ez_str_trim(EzStr *s) {
  size_t a = 0, b = s->len;
  while (a < b && isspace((unsigned char)s->data[a])) a++;
  while (b > a && isspace((unsigned char)s->data[b - 1])) b--;
  return ez_str_from(s->data + a, b - a);
}

EzStr *ez_str_substr(EzStr *s, int64_t start, int64_t len) {
  if (start < 0) start = 0;
  if (len < 0) len = 0;
  if ((uint64_t)start > s->len) start = (int64_t)s->len;
  int64_t avail = (int64_t)s->len - start;
  if (len > avail) len = avail;
  return ez_str_from(s->data + start, (size_t)len);
}

bool ez_str_contains(EzStr *s, EzStr *needle) {
  if (needle->len == 0) return true;
  if (needle->len > s->len) return false;
  for (size_t i = 0; i + needle->len <= s->len; i++)
    if (memcmp(s->data + i, needle->data, needle->len) == 0) return true;
  return false;
}

EzStr *ez_str_replace(EzStr *s, EzStr *old, EzStr *repl) {
  if (old->len == 0) return ez_str_from(s->data, s->len);
  size_t cap = s->len + 1, len = 0, i = 0;
  char *buf = (char *)ez_malloc(cap);
  while (i < s->len) {
    if (i + old->len <= s->len && memcmp(s->data + i, old->data, old->len) == 0) {
      size_t need = len + repl->len + 1;
      if (need > cap) {
        while (cap < need) cap *= 2;
        buf = (char *)ez_realloc(buf, cap);
      }
      memcpy(buf + len, repl->data, repl->len);
      len += repl->len;
      i += old->len;
    } else {
      if (len + 2 > cap) {
        cap *= 2;
        buf = (char *)ez_realloc(buf, cap);
      }
      buf[len++] = s->data[i++];
    }
  }
  EzStr *r = ez_str_from(buf, len);
  free(buf);
  return r;
}

/* ---------- math builtins ---------- */

int64_t ez_abs_int(int64_t x) {
  return x < 0 ? (int64_t)(0 - (uint64_t)x) : x;
}
double ez_abs_dec(double x) { return fabs(x); }
int64_t ez_min_int(int64_t a, int64_t b) { return a < b ? a : b; }
int64_t ez_max_int(int64_t a, int64_t b) { return a > b ? a : b; }
double ez_min_dec(double a, double b) { return a < b ? a : b; }
double ez_max_dec(double a, double b) { return a > b ? a : b; }

/* ---------- random builtins ---------- */

static uint64_t ez_rand_state = 0x9e3779b97f4a7c15ULL;

static uint64_t ez_rand64(void) {
  ez_rand_state ^= ez_rand_state >> 12;
  ez_rand_state ^= ez_rand_state << 25;
  ez_rand_state ^= ez_rand_state >> 27;
  return ez_rand_state * 0x2545F4914F6CDD1DULL;
}

double ez_random_dec(void) {
  return (double)ez_rand64() * (1.0 / 18446744073709551616.0);
}

int64_t ez_random_int(int64_t bound) {
  if (bound <= 1) return 0;
  uint64_t u = (uint64_t)bound;
  uint64_t max = 18446744073709551615ULL;
  uint64_t limit = max - (max % u);
  uint64_t r;
  do {
    r = ez_rand64();
  } while (r >= limit);
  return (int64_t)(r % u);
}

/* ---------- file builtins ---------- */

EzStr *ez_read_file(EzStr *path) {
  FILE *f = fopen(path->data, "rb");
  if (!f) {
    char msg[512];
    snprintf(msg, sizeof msg, "cannot open '%s': %s", path->data, strerror(errno));
    ez_panic(msg);
  }
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    char msg[512];
    snprintf(msg, sizeof msg, "cannot read '%s'", path->data);
    ez_panic(msg);
  }
  long n = ftell(f);
  if (n < 0) {
    fclose(f);
    char msg[512];
    snprintf(msg, sizeof msg, "cannot read '%s'", path->data);
    ez_panic(msg);
  }
  rewind(f);
  char *buf = (char *)ez_malloc((size_t)n);
  size_t got = fread(buf, 1, (size_t)n, f);
  fclose(f);
  if (got != (size_t)n) {
    free(buf);
    char msg[512];
    snprintf(msg, sizeof msg, "cannot read '%s'", path->data);
    ez_panic(msg);
  }
  EzStr *r = ez_str_from(buf, (size_t)n);
  free(buf);
  return r;
}

static void ez_write_common(EzStr *path, EzStr *text, const char *mode) {
  FILE *f = fopen(path->data, mode);
  if (!f) {
    char msg[512];
    snprintf(msg, sizeof msg, "cannot open '%s' for writing: %s", path->data,
             strerror(errno));
    ez_panic(msg);
  }
  if (text->len && fwrite(text->data, 1, text->len, f) != text->len) {
    fclose(f);
    char msg[512];
    snprintf(msg, sizeof msg, "cannot write '%s'", path->data);
    ez_panic(msg);
  }
  if (fclose(f) != 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "cannot write '%s'", path->data);
    ez_panic(msg);
  }
}

void ez_write_file(EzStr *path, EzStr *text) { ez_write_common(path, text, "wb"); }
void ez_append_file(EzStr *path, EzStr *text) { ez_write_common(path, text, "ab"); }

void ez_write_bytes(EzStr *path, EzStr *header, EzList *bytes) {
  FILE *f = fopen(path->data, "wb");
  if (!f) {
    char msg[512];
    snprintf(msg, sizeof msg, "cannot open '%s' for writing: %s", path->data,
             strerror(errno));
    ez_panic(msg);
  }
  if (header->len && fwrite(header->data, 1, header->len, f) != header->len) {
    fclose(f);
    char msg[512];
    snprintf(msg, sizeof msg, "cannot write '%s'", path->data);
    ez_panic(msg);
  }
  size_t n = bytes ? bytes->len : 0;
  unsigned char *buf = (unsigned char *)ez_malloc(n ? n : 1);
  for (size_t i = 0; i < n; i++) {
    EzValue v = bytes->items[i];
    int64_t b = 0;
    if (v.tag == EZ_INT)
      b = v.as.i;
    else if (v.tag == EZ_DEC)
      b = (int64_t)v.as.d;
    else if (v.tag == EZ_BOOL)
      b = v.as.b ? 1 : 0;
    buf[i] = (unsigned char)(b & 0xff);
  }
  if (n && fwrite(buf, 1, n, f) != n) {
    free(buf);
    fclose(f);
    char msg[512];
    snprintf(msg, sizeof msg, "cannot write '%s'", path->data);
    ez_panic(msg);
  }
  free(buf);
  if (fclose(f) != 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "cannot write '%s'", path->data);
    ez_panic(msg);
  }
}

EzStr *ez_str_concat(EzStr *a, EzStr *b) {
  EzStr *r = (EzStr *)ez_alloc(sizeof(EzStr) + a->len + b->len + 1);
  r->refs = 1;
  r->len = a->len + b->len;
  memcpy(r->data, a->data, a->len);
  memcpy(r->data + a->len, b->data, b->len);
  r->data[r->len] = '\0';
  return r;
}

int ez_str_cmp(EzStr *a, EzStr *b) {
  size_t n = a->len < b->len ? a->len : b->len;
  int c = n ? memcmp(a->data, b->data, n) : 0;
  if (c) return c;
  if (a->len < b->len) return -1;
  if (a->len > b->len) return 1;
  return 0;
}

bool ez_str_eq(EzStr *a, EzStr *b) {
  return a->len == b->len && (a->len == 0 || memcmp(a->data, b->data, a->len) == 0);
}

EzStr *ez_text_of_int(int64_t x) {
  char buf[32];
  int n = snprintf(buf, sizeof buf, "%lld", (long long)x);
  return ez_str_from(buf, (size_t)n);
}

EzStr *ez_text_of_dec(double x) {
  char buf[64];
  int n = snprintf(buf, sizeof buf, "%.15g", x);
  return ez_str_from(buf, (size_t)n);
}

EzStr *ez_text_of_bool(bool x) {
  return ez_str_new(x ? "YES" : "NO");
}

static EzStr *ez_text_of_list(EzList *l) {
  size_t cap = 32, len = 0;
  char *buf = (char *)ez_malloc(cap);
  buf[len++] = '[';
  for (size_t i = 0; l && i < l->len; i++) {
    if (i) {
      while (len + 2 > cap) {
        cap *= 2;
        buf = (char *)ez_realloc(buf, cap);
      }
      buf[len++] = ',';
      buf[len++] = ' ';
    }
    EzValue item = l->items[i];
    EzStr *s = ez_to_text(item);
    while (len + s->len + 2 > cap) {
      cap *= 2;
      buf = (char *)ez_realloc(buf, cap);
    }
    memcpy(buf + len, s->data, s->len);
    len += s->len;
    if (item.tag != EZ_TEXT) ez_str_release(s);
  }
  while (len + 2 > cap) {
    cap *= 2;
    buf = (char *)ez_realloc(buf, cap);
  }
  buf[len++] = ']';
  EzStr *r = ez_str_from(buf, len);
  free(buf);
  return r;
}

static void ez_skip_ws(const char **s) {
  while (**s == ' ' || **s == '\t' || **s == '\n' || **s == '\r') (*s)++;
}

int64_t ez_to_int(EzValue v) {
  switch (v.tag) {
    case EZ_INT: return v.as.i;
    case EZ_DEC: return (int64_t)v.as.d;
    case EZ_BOOL: return v.as.b ? 1 : 0;
    case EZ_TEXT: {
      const char *s = v.as.s->data;
      ez_skip_ws(&s);
      char *end = NULL;
      errno = 0;
      long long x = strtoll(s, &end, 10);
      if (end == s) ez_panic("cannot convert text to INTEGER");
      while (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r') end++;
      if (*end != '\0' || errno == ERANGE) ez_panic("cannot convert text to INTEGER");
      return (int64_t)x;
    }
    case EZ_LIST:
      ez_panic("cannot convert a list to INTEGER");
    case EZ_NOTHING:
    default:
      ez_panic("cannot convert NOTHING to INTEGER");
  }
}

double ez_to_dec(EzValue v) {
  switch (v.tag) {
    case EZ_DEC: return v.as.d;
    case EZ_INT: return (double)v.as.i;
    case EZ_BOOL: return v.as.b ? 1.0 : 0.0;
    case EZ_TEXT: {
      const char *s = v.as.s->data;
      ez_skip_ws(&s);
      char *end = NULL;
      errno = 0;
      double x = strtod(s, &end);
      if (end == s) ez_panic("cannot convert text to DECIMAL");
      while (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r') end++;
      if (*end != '\0' || errno == ERANGE) ez_panic("cannot convert text to DECIMAL");
      return x;
    }
    case EZ_LIST:
      ez_panic("cannot convert a list to DECIMAL");
    case EZ_NOTHING:
    default:
      ez_panic("cannot convert NOTHING to DECIMAL");
  }
}

EzStr *ez_to_text(EzValue v) {
  switch (v.tag) {
    case EZ_TEXT: return v.as.s;
    case EZ_INT: return ez_text_of_int(v.as.i);
    case EZ_DEC: return ez_text_of_dec(v.as.d);
    case EZ_BOOL: return ez_text_of_bool(v.as.b);
    case EZ_LIST: return ez_text_of_list(v.as.l);
    case EZ_NOTHING:
    default: return ez_str_new("NOTHING");
  }
}

bool ez_to_bool(EzValue v) {
  switch (v.tag) {
    case EZ_BOOL: return v.as.b;
    case EZ_INT: return v.as.i != 0;
    case EZ_DEC: return v.as.d != 0.0;
    case EZ_LIST: ez_panic("cannot convert a list to YESNO");
    case EZ_NOTHING: return false;
    case EZ_TEXT: {
      const char *s = v.as.s->data;
      if (strcasecmp(s, "YES") == 0 || strcasecmp(s, "TRUE") == 0 || strcmp(s, "1") == 0)
        return true;
      if (strcasecmp(s, "NO") == 0 || strcasecmp(s, "FALSE") == 0 || strcmp(s, "0") == 0 || s[0] == '\0')
        return false;
      ez_panic("cannot convert text to YESNO (use YES or NO)");
    }
  }
  return false;
}

void ez_show(EzValue v) {
  switch (v.tag) {
    case EZ_INT: printf("%lld", (long long)v.as.i); break;
    case EZ_DEC: printf("%.15g", v.as.d); break;
    case EZ_TEXT: fwrite(v.as.s->data, 1, v.as.s->len, stdout); break;
    case EZ_BOOL: fputs(v.as.b ? "YES" : "NO", stdout); break;
    case EZ_LIST: {
      fputc('[', stdout);
      for (size_t i = 0; v.as.l && i < v.as.l->len; i++) {
        if (i) fputs(", ", stdout);
        ez_show(v.as.l->items[i]);
      }
      fputc(']', stdout);
      break;
    }
    case EZ_NOTHING:
    default: fputs("NOTHING", stdout); break;
  }
}

void ez_prompt(EzValue v) {
  ez_show(v);
  fflush(stdout);
}

EzStr *ez_read_text(void) {
  size_t cap = 64, len = 0;
  char *buf = (char *)ez_malloc(cap);
  int c;
  while ((c = fgetc(stdin)) != EOF && c != '\n') {
    if (len + 1 >= cap) {
      cap *= 2;
      buf = (char *)ez_realloc(buf, cap);
    }
    buf[len++] = (char)c;
  }
  if (len > 0 && buf[len - 1] == '\r') len--;
  EzStr *r = ez_str_from(buf, len);
  free(buf);
  return r;
}

int64_t ez_read_int(void) {
  EzStr *s = ez_read_text();
  int64_t v = ez_to_int(ez_val_text(s));
  ez_str_release(s);
  return v;
}

double ez_read_dec(void) {
  EzStr *s = ez_read_text();
  double v = ez_to_dec(ez_val_text(s));
  ez_str_release(s);
  return v;
}

bool ez_read_bool(void) {
  EzStr *s = ez_read_text();
  bool v = ez_to_bool(ez_val_text(s));
  ez_str_release(s);
  return v;
}
