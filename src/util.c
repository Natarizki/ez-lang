#include "ez.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

const char *g_source = NULL;
const char *g_file = NULL;
SrcFile *g_srcfile = NULL;

void src_activate(SrcFile *sf) {
  if (!sf) return;
  g_srcfile = sf;
  g_file = sf->path;
  g_source = sf->source;
}

/* ---------- memory ---------- */

void *xmalloc(size_t n) {
  void *p = malloc(n ? n : 1);
  if (!p) {
    fputs("error: out of memory\n", stderr);
    exit(1);
  }
  return p;
}

void *xrealloc(void *p, size_t n) {
  void *q = realloc(p, n ? n : 1);
  if (!q) {
    fputs("error: out of memory\n", stderr);
    exit(1);
  }
  return q;
}

char *xstrdup(const char *s) {
  size_t n = strlen(s);
  char *p = (char *)xmalloc(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

char *str_printf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  va_list ap2;
  va_copy(ap2, ap);
  int n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  if (n < 0) {
    va_end(ap2);
    return xstrdup("");
  }
  char *p = (char *)xmalloc((size_t)n + 1);
  vsnprintf(p, (size_t)n + 1, fmt, ap2);
  va_end(ap2);
  return p;
}

/* Levenshtein distance, used for "did you mean" suggestions. */
int name_distance(const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b);
  int *prev = (int *)xmalloc(sizeof(int) * (lb + 1));
  int *cur = (int *)xmalloc(sizeof(int) * (lb + 1));
  for (size_t j = 0; j <= lb; j++) prev[j] = (int)j;
  for (size_t i = 1; i <= la; i++) {
    cur[0] = (int)i;
    for (size_t j = 1; j <= lb; j++) {
      int cost = tolower((unsigned char)a[i - 1]) == tolower((unsigned char)b[j - 1]) ? 0 : 1;
      int best = prev[j] + 1;
      if (cur[j - 1] + 1 < best) best = cur[j - 1] + 1;
      if (prev[j - 1] + cost < best) best = prev[j - 1] + cost;
      cur[j] = best;
    }
    int *tmp = prev;
    prev = cur;
    cur = tmp;
  }
  int d = prev[lb];
  free(prev);
  free(cur);
  return d;
}

/* ---------- errors ---------- */

static void print_source_line(int line, int col) {
  if (!g_source || line <= 0) return;
  const char *p = g_source;
  int ln = 1;
  while (ln < line && *p) {
    if (*p == '\n') ln++;
    p++;
  }
  if (ln != line) return;
  const char *start = p;
  const char *end = p;
  while (*end && *end != '\n') end++;

  int digits = snprintf(NULL, 0, "%d", line);
  fprintf(stderr, "  %d | ", line);
  for (const char *q = start; q < end; q++) {
    if (*q == '\t') fputs("    ", stderr);
    else fputc(*q, stderr);
  }
  fputc('\n', stderr);

  int offset = 0;
  for (const char *q = start; q < end && q < start + (col > 0 ? col - 1 : 0); q++)
    offset += (*q == '\t') ? 4 : 1;

  fprintf(stderr, "  %*s | ", digits, "");
  for (int i = 0; i < offset; i++) fputc(' ', stderr);
  fputs("^\n", stderr);
}

void fatal_at(int line, int col, const char *fmt, ...) {
  fflush(stdout);
  if (g_file && line > 0) fprintf(stderr, "%s:%d:%d: error: ", g_file, line, col > 0 ? col : 1);
  else if (g_file) fprintf(stderr, "%s: error: ", g_file);
  else fputs("error: ", stderr);

  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  print_source_line(line, col);
  exit(1);
}

/* ---------- buffer ---------- */

void buf_init(Buf *b) {
  b->data = NULL;
  b->len = 0;
  b->cap = 0;
}

static void buf_reserve(Buf *b, size_t extra) {
  size_t need = b->len + extra + 1;
  if (need <= b->cap) return;
  size_t cap = b->cap ? b->cap : 128;
  while (cap < need) cap *= 2;
  b->data = (char *)xrealloc(b->data, cap);
  b->cap = cap;
}

void buf_addn(Buf *b, const char *s, size_t n) {
  buf_reserve(b, n);
  memcpy(b->data + b->len, s, n);
  b->len += n;
  b->data[b->len] = '\0';
}

void buf_add(Buf *b, const char *s) { buf_addn(b, s, strlen(s)); }

void buf_addf(Buf *b, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  va_list ap2;
  va_copy(ap2, ap);
  int n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  if (n < 0) {
    va_end(ap2);
    return;
  }
  buf_reserve(b, (size_t)n);
  vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
  b->len += (size_t)n;
  va_end(ap2);
}

char *buf_take(Buf *b, size_t *out_len) {
  if (!b->data) {
    b->data = (char *)xmalloc(1);
    b->data[0] = '\0';
  }
  if (out_len) *out_len = b->len;
  char *p = b->data;
  b->data = NULL;
  b->len = 0;
  b->cap = 0;
  return p;
}

void buf_free(Buf *b) {
  free(b->data);
  b->data = NULL;
  b->len = 0;
  b->cap = 0;
}

/* ---------- files / paths ---------- */

char *read_file(const char *path, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) fatal_at(0, 0, "cannot open '%s': %s", path, strerror(errno));
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    fatal_at(0, 0, "cannot read '%s'", path);
  }
  long n = ftell(f);
  if (n < 0) {
    fclose(f);
    fatal_at(0, 0, "cannot read '%s'", path);
  }
  rewind(f);
  char *buf = (char *)xmalloc((size_t)n + 1);
  size_t got = fread(buf, 1, (size_t)n, f);
  fclose(f);
  if (got != (size_t)n) fatal_at(0, 0, "cannot read '%s'", path);
  buf[n] = '\0';
  if (out_len) *out_len = (size_t)n;
  return buf;
}

void write_file(const char *path, const char *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) fatal_at(0, 0, "cannot write '%s': %s", path, strerror(errno));
  if (len && fwrite(data, 1, len, f) != len) {
    fclose(f);
    fatal_at(0, 0, "cannot write '%s'", path);
  }
  fclose(f);
}

bool write_file_if_changed(const char *path, const char *data, size_t len) {
  FILE *f = fopen(path, "rb");
  if (f) {
    bool same = false;
    if (fseek(f, 0, SEEK_END) == 0) {
      long n = ftell(f);
      if (n >= 0 && (size_t)n == len) {
        rewind(f);
        char *tmp = (char *)xmalloc(len ? len : 1);
        size_t got = fread(tmp, 1, len, f);
        same = got == len && (len == 0 || memcmp(tmp, data, len) == 0);
        free(tmp);
      }
    }
    fclose(f);
    if (same) return false;
  }
  write_file(path, data, len);
  return true;
}

void mkdir_p(const char *path) {
  if (!path || !*path) return;
  char *tmp = xstrdup(path);
  size_t n = strlen(tmp);
  for (size_t i = 1; i <= n; i++) {
    if (tmp[i] == '/' || tmp[i] == '\0') {
      char saved = tmp[i];
      tmp[i] = '\0';
      if (tmp[0] && mkdir(tmp, 0777) != 0 && errno != EEXIST) {
        int e = errno;
        tmp[i] = saved;
        free(tmp);
        fatal_at(0, 0, "cannot create directory '%s': %s", path, strerror(e));
      }
      tmp[i] = saved;
    }
  }
  free(tmp);
}

char *path_join(const char *a, const char *b) {
  size_t na = strlen(a);
  if (na == 0) return xstrdup(b);
  if (a[na - 1] == '/') return str_printf("%s%s", a, b);
  return str_printf("%s/%s", a, b);
}

char *path_basename_noext(const char *path) {
  const char *slash = strrchr(path, '/');
  const char *base = slash ? slash + 1 : path;
  char *out = xstrdup(base);
  char *dot = strrchr(out, '.');
  if (dot && dot != out) *dot = '\0';
  return out;
}

uint64_t hash64(const void *data, size_t len) {
  const unsigned char *p = (const unsigned char *)data;
  uint64_t h = 1469598103934665603ULL;
  for (size_t i = 0; i < len; i++) {
    h ^= p[i];
    h *= 1099511628211ULL;
  }
  return h;
}

char *shell_quote(const char *s) {
  Buf b;
  buf_init(&b);
  buf_add(&b, "'");
  for (const char *p = s; *p; p++) {
    if (*p == '\'') buf_add(&b, "'\\''");
    else buf_addn(&b, p, 1);
  }
  buf_add(&b, "'");
  return buf_take(&b, NULL);
}
