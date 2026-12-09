/* Generate man(7) pages from docs/lessons/manifest.tsv and the lesson
 * Markdown. The output is installed under share/man/man7:
 *
 *   ez-lesson.7                 course index
 *   ez-lesson-<slug>.7          one page per lesson
 *
 * This is a deliberately small Markdown subset: headings, paragraphs, code
 * fences, bullet and ordered lists, blockquotes, links, images and tables.
 * Tables become bullet lists so long cells still wrap in a terminal. */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#define MAN_DATE "2026-12-10"
#define MAN_SOURCE "ez-lang 0.7.1"
#define MAN_SECTION "7"
#define MAX_COLS 16
#define CELL_MAX 2048

typedef struct {
  char **v;
  size_t n;
  size_t cap;
} Lines;

typedef struct {
  char *slug;
  char *group;
  char *title;
  int minutes;
} Meta;

typedef struct {
  Meta *v;
  size_t n;
  size_t cap;
} Metas;

static void die(const char *msg, const char *arg) {
  if (arg) fprintf(stderr, "lessons_to_man: %s: %s\n", msg, arg);
  else fprintf(stderr, "lessons_to_man: %s\n", msg);
  exit(1);
}

static unsigned char *read_all(const char *path, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) die("cannot open", path);
  if (fseek(f, 0, SEEK_END) != 0) die("cannot seek", path);
  long n = ftell(f);
  if (n < 0) die("cannot size", path);
  rewind(f);
  unsigned char *buf = (unsigned char *)malloc((size_t)n + 1);
  if (!buf) die("out of memory", NULL);
  if (fread(buf, 1, (size_t)n, f) != (size_t)n) die("cannot read", path);
  fclose(f);
  buf[n] = 0;
  *out_len = (size_t)n;
  return buf;
}

static void lines_add(Lines *l, char *s) {
  if (l->n == l->cap) {
    l->cap = l->cap ? l->cap * 2 : 128;
    l->v = (char **)realloc(l->v, sizeof(char *) * l->cap);
    if (!l->v) die("out of memory", NULL);
  }
  l->v[l->n++] = s;
}

static Lines split_lines(char *buf, size_t len) {
  Lines l = {0};
  size_t start = 0;
  for (size_t i = 0; i <= len; i++) {
    if (i == len || buf[i] == '\n') {
      size_t end = i;
      if (end > start && buf[end - 1] == '\r') end--;
      if (end < len) buf[end] = '\0';
      lines_add(&l, buf + start);
      start = i + 1;
    }
  }
  return l;
}

static const char *ltrim(const char *s) {
  while (*s == ' ' || *s == '\t') s++;
  return s;
}

static void rtrim(char *s) {
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
}

static int is_fence(const char *s) {
  s = ltrim(s);
  return strncmp(s, "```", 3) == 0;
}

static int heading_level(const char *s) {
  s = ltrim(s);
  int n = 0;
  while (s[n] == '#') n++;
  if (n >= 1 && n <= 4 && s[n] == ' ') return n;
  return 0;
}

static int is_hr(const char *s) {
  s = ltrim(s);
  return strcmp(s, "---") == 0 || strcmp(s, "***") == 0 ||
         strcmp(s, "___") == 0;
}

static int is_bullet(const char *s) {
  s = ltrim(s);
  return (s[0] == '-' || s[0] == '*' || s[0] == '+') && s[1] == ' ';
}

static int is_ordered(const char *s) {
  s = ltrim(s);
  if (!isdigit((unsigned char)*s)) return 0;
  while (isdigit((unsigned char)*s)) s++;
  return s[0] == '.' && s[1] == ' ';
}

static int is_table_line(const char *s) { return *ltrim(s) == '|'; }

static int is_table_sep(const char *s) {
  s = ltrim(s);
  int dash = 0;
  for (; *s; s++) {
    if (*s == '-') dash = 1;
    else if (*s == '|' || *s == ':' || *s == '+' || *s == ' ' || *s == '\t')
      continue;
    else return 0;
  }
  return dash;
}

static void emit_char(FILE *out, unsigned char c) {
  if (c == '\\') fputs("\\e", out);
  else if (c == '-') fputs("\\-", out);
  else if (c == '\t') fputc(' ', out);
  else fputc(c, out);
}

static void emit_literal_n(FILE *out, const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) emit_char(out, (unsigned char)s[i]);
}

static void emit_name(FILE *out, const char *s) {
  for (; *s; s++) {
    if (*s == '-') fputs("\\-", out);
    else if (*s == '\\') fputs("\\e", out);
    else fputc(*s, out);
  }
}

static int emit_link(FILE *out, const char *s, size_t n, size_t i,
                     size_t *next) {
  size_t j = i + 1;
  while (j < n && s[j] != ']') j++;
  if (j + 1 >= n || s[j + 1] != '(') return 0;
  size_t k = j + 2;
  while (k < n && s[k] != ')') k++;
  if (k >= n) return 0;

  fputs("\\fI", out);
  emit_literal_n(out, s + i + 1, j - i - 1);
  fputs("\\fP", out);
  if (k > j + 2) {
    fputs(" (", out);
    emit_literal_n(out, s + j + 2, k - (j + 2));
    fputc(')', out);
  }
  *next = k + 1;
  return 1;
}

static int emit_image(FILE *out, const char *s, size_t n, size_t i,
                      size_t *next) {
  size_t j = i + 2;
  while (j < n && s[j] != ']') j++;
  if (j + 1 >= n || s[j + 1] != '(') return 0;
  size_t k = j + 2;
  while (k < n && s[k] != ')') k++;
  if (k >= n) return 0;

  fputs("[image: ", out);
  emit_literal_n(out, s + i + 2, j - (i + 2));
  fputs(" \\- ", out);
  emit_literal_n(out, s + j + 2, k - (j + 2));
  fputc(']', out);
  *next = k + 1;
  return 1;
}

static void emit_inline_n(FILE *out, const char *s, size_t n) {
  int code = 0;
  int bold = 0;
  size_t i = 0;
  while (i < n) {
    unsigned char c = (unsigned char)s[i];
    if (c == '`') {
      size_t run = 1;
      while (i + run < n && s[i + run] == '`') run++;
      fputs(code ? "\\fP" : "\\f(CW", out);
      code = !code;
      i += run;
      continue;
    }
    if (c == '\\') {
      if (!code && i + 1 < n && strchr("\\`*{}[]()#+-.!_|>~", s[i + 1])) {
        emit_char(out, (unsigned char)s[i + 1]);
        i += 2;
      } else {
        fputs("\\e", out);
        i++;
      }
      continue;
    }
    if (!code && c == '*' && i + 1 < n && s[i + 1] == '*') {
      fputs(bold ? "\\fP" : "\\fB", out);
      bold = !bold;
      i += 2;
      continue;
    }
    if (!code && c == '!' && i + 1 < n && s[i + 1] == '[') {
      size_t next = 0;
      if (emit_image(out, s, n, i, &next)) {
        i = next;
        continue;
      }
    }
    if (!code && c == '[') {
      size_t next = 0;
      if (emit_link(out, s, n, i, &next)) {
        i = next;
        continue;
      }
    }
    emit_char(out, c);
    i++;
  }
  if (code) fputs("\\fP", out);
  if (bold) fputs("\\fP", out);
}

static void emit_inline(FILE *out, const char *s) {
  emit_inline_n(out, s, strlen(s));
}

static void emit_line(FILE *out, const char *s) {
  s = ltrim(s);
  if (*s == '.' || *s == '\'') fputs("\\&", out);
  emit_inline(out, s);
  fputc('\n', out);
}

static void emit_code_line(FILE *out, const char *s) {
  if (*s == '.' || *s == '\'') fputs("\\&", out);
  emit_literal_n(out, s, strlen(s));
  fputc('\n', out);
}

static void split_cell(char *s) {
  char *p = s;
  while (*p == ' ' || *p == '\t') p++;
  if (p != s) memmove(s, p, strlen(p) + 1);
  rtrim(s);
}

static int split_row(const char *line, char cells[MAX_COLS][CELL_MAX]) {
  const char *p = ltrim(line);
  if (*p == '|') p++;
  int col = 0;
  size_t len = 0;
  while (*p && col < MAX_COLS) {
    if (*p == '\\' && p[1] == '|') {
      if (len + 1 < CELL_MAX) cells[col][len++] = '|';
      p += 2;
      continue;
    }
    if (*p == '|') {
      cells[col][len] = '\0';
      split_cell(cells[col]);
      col++;
      len = 0;
      p++;
      continue;
    }
    if (len + 1 < CELL_MAX) cells[col][len++] = *p;
    p++;
  }
  if (len > 0 && col < MAX_COLS) {
    cells[col][len] = '\0';
    split_cell(cells[col]);
    col++;
  }
  return col;
}

static void emit_table_row(FILE *out, const char *line) {
  char cells[MAX_COLS][CELL_MAX];
  int cols = split_row(line, cells);
  if (cols <= 0) return;

  fputs(".IP \\[bu] 2\n", out);
  int first = 1;
  for (int c = 0; c < cols; c++) {
    if (cells[c][0] == '\0' && c == cols - 1) continue;
    if (!first) fputs(" \\- ", out);
    if (first && (cells[c][0] == '.' || cells[c][0] == '\''))
      fputs("\\&", out);
    emit_inline(out, cells[c]);
    first = 0;
  }
  if (first) fputc(' ', out);
  fputc('\n', out);
}

static void emit_body(FILE *out, Lines *l) {
  int pending_pp = 1;
  int after_heading = 0;
  size_t i = 0;
  while (i < l->n) {
    const char *line = l->v[i];
    const char *t = ltrim(line);
    if (is_fence(t)) {
      if (pending_pp) fputs(".sp 1\n", out);
      pending_pp = 0;
      after_heading = 0;
      i++;
      fputs(".nf\n.ft CW\n", out);
      while (i < l->n && !is_fence(l->v[i])) {
        emit_code_line(out, l->v[i]);
        i++;
      }
      if (i < l->n) i++;
      fputs(".ft\n.fi\n", out);
      pending_pp = 1;
      continue;
    }
    if (*t == '\0') {
      if (!after_heading) pending_pp = 1;
      i++;
      continue;
    }
    int level = heading_level(t);
    if (level) {
      pending_pp = 0;
      after_heading = 1;
      fputs(level <= 2 ? ".SH " : ".SS ", out);
      emit_inline(out, ltrim(t + level));
      fputc('\n', out);
      i++;
      continue;
    }
    after_heading = 0;
    if (is_table_line(t)) {
      if (pending_pp) fputs(".sp 1\n", out);
      pending_pp = 0;
      size_t start = i + 1;
      size_t row = i;
      if (start < l->n && is_table_sep(l->v[start])) row = start + 1;
      else row = i;
      while (row < l->n && is_table_line(l->v[row])) {
        emit_table_row(out, l->v[row]);
        row++;
      }
      i = row;
      pending_pp = 1;
      continue;
    }
    if (is_hr(t)) {
      fputs(".PP\n", out);
      pending_pp = 1;
      i++;
      continue;
    }
    if (is_bullet(t)) {
      pending_pp = 0;
      fputs(".IP \\[bu] 2\n", out);
      emit_line(out, ltrim(t) + 2);
      pending_pp = 1;
      i++;
      continue;
    }
    if (is_ordered(t)) {
      const char *p = ltrim(t);
      const char *dot = p;
      while (*dot && *dot != '.') dot++;
      fprintf(out, ".IP \"%.*s\" 4\n", (int)(dot - p + 1), p);
      emit_line(out, dot + 2);
      pending_pp = 1;
      i++;
      continue;
    }
    if (*t == '>') {
      pending_pp = 0;
      t++;
      if (*t == ' ') t++;
      fputs(".PP\n.RS 4\n", out);
      emit_line(out, t);
      fputs(".RE\n", out);
      pending_pp = 1;
      i++;
      continue;
    }
    if (pending_pp) {
      fputs(".PP\n", out);
      pending_pp = 0;
    }
    emit_line(out, line);
    i++;
  }
}

static void metas_add(Metas *m, Meta meta) {
  if (m->n == m->cap) {
    m->cap = m->cap ? m->cap * 2 : 32;
    m->v = (Meta *)realloc(m->v, sizeof(Meta) * m->cap);
    if (!m->v) die("out of memory", NULL);
  }
  m->v[m->n++] = meta;
}

static Metas read_manifest(const char *path) {
  size_t len = 0;
  char *buf = (char *)read_all(path, &len);
  Lines l = split_lines(buf, len);
  Metas m = {0};
  for (size_t i = 0; i < l.n; i++) {
    char *line = l.v[i];
    if (!*line || *line == '#') continue;
    char *fields[4];
    char *p = line;
    int nf = 0;
    while (nf < 3) {
      char *tab = strchr(p, '\t');
      if (!tab) die("malformed manifest line", line);
      *tab = '\0';
      fields[nf++] = p;
      p = tab + 1;
    }
    fields[3] = p;
    Meta meta;
    meta.slug = fields[0];
    meta.group = fields[1];
    meta.title = fields[2];
    meta.minutes = atoi(fields[3]);
    metas_add(&m, meta);
  }
  /* Keep buf alive: the metadata points into it. */
  if (m.n == 0) die("no lessons found in", path);
  return m;
}

static void make_dir(const char *path) {
  if (mkdir(path, 0777) != 0 && errno != EEXIST) die("cannot create", path);
}

static FILE *open_page(const char *dir, const char *name) {
  size_t n = strlen(dir) + strlen(name) + 2;
  char *path = (char *)malloc(n);
  if (!path) die("out of memory", NULL);
  snprintf(path, n, "%s/%s", dir, name);
  FILE *f = fopen(path, "w");
  if (!f) die("cannot write", path);
  free(path);
  return f;
}

static void write_index(const char *dir, Metas *m) {
  FILE *f = open_page(dir, "ez-lesson.7");
  fprintf(f, ".TH \"EZ\\-LESSON\" \"%s\" \"%s\" \"%s\" \"ez\\-lang manual\"\n",
          MAN_SECTION, MAN_DATE, MAN_SOURCE);
  fputs(".SH NAME\n", f);
  fputs("ez\\-lesson \\- offline Energetic Z course\n", f);
  fputs(".SH DESCRIPTION\n", f);
  fputs("Energetic Z ships with an eighteen\\-lesson course. The course is "
        "compiled into\n", f);
  fputs(".BR ez (1)\n", f);
  fputs("and is also installed as this set of manual pages. Run\n", f);
  fputs(".B ez lesson\n", f);
  fputs("to list the lessons, or open one directly with\n", f);
  fputs(".BR man (1) ez\\-lesson\\-welcome (7).\n", f);
  fputs(".SH LESSONS\n", f);
  for (size_t i = 0; i < m->n; i++) {
    fputs(".TP\n.B ez\\-lesson\\-", f);
    emit_name(f, m->v[i].slug);
    fputs(" (7)\n", f);
    emit_inline(f, m->v[i].title);
    fprintf(f, " (%s, %d min)\n", m->v[i].group, m->v[i].minutes);
  }
  fputs(".SH SEE ALSO\n.BR ez (1),\n.BR ez\\-lesson\\-welcome (7).\n", f);
  fclose(f);
}

static void write_lesson(const char *dir, Metas *m, size_t index,
                         const char *lessons_dir) {
  size_t plen = strlen(lessons_dir) + strlen(m->v[index].slug) + 5;
  char *path = (char *)malloc(plen);
  if (!path) die("out of memory", NULL);
  snprintf(path, plen, "%s/%s.md", lessons_dir, m->v[index].slug);

  size_t len = 0;
  char *buf = (char *)read_all(path, &len);
  Lines body = split_lines(buf, len);

  size_t nlen = strlen(m->v[index].slug) + 24;
  char *name = (char *)malloc(nlen);
  if (!name) die("out of memory", NULL);
  snprintf(name, nlen, "ez-lesson-%s.7", m->v[index].slug);
  FILE *f = open_page(dir, name);

  fputs(".TH \"EZ\\-LESSON\\-", f);
  for (const char *p = m->v[index].slug; *p; p++)
    fputc(toupper((unsigned char)*p), f);
  fprintf(f, "\" \"%s\" \"%s\" \"%s\" \"ez\\-lang manual\"\n",
          MAN_SECTION, MAN_DATE, MAN_SOURCE);
  fputs(".SH NAME\n", f);
  fputs("ez\\-lesson\\-", f);
  emit_name(f, m->v[index].slug);
  fputs(" \\- ", f);
  emit_inline(f, m->v[index].title);
  fputc('\n', f);
  fputs(".SH COURSE\n", f);
  fprintf(f, "Lesson %zu of %zu \\(em ", index + 1, m->n);
  emit_inline(f, m->v[index].group);
  fprintf(f, " \\(em %d min. Run\n", m->v[index].minutes);
  fputs(".B ez lesson ", f);
  emit_name(f, m->v[index].slug);
  fputs("\nto read it in the terminal.\n", f);

  emit_body(f, &body);

  fputs(".SH SEE ALSO\n.BR ez (1),\n.BR ez\\-lesson (7).\n", f);
  if (index > 0) {
    fputs(".PP\nPrevious lesson:\n.BR ez\\-lesson\\-", f);
    emit_name(f, m->v[index - 1].slug);
    fputs(" (7).\n", f);
  }
  if (index + 1 < m->n) {
    fputs(".PP\nNext lesson:\n.BR ez\\-lesson\\-", f);
    emit_name(f, m->v[index + 1].slug);
    fputs(" (7).\n", f);
  }

  fclose(f);
  free(name);
  free(buf);
  free(path);
}

int main(int argc, char **argv) {
  if (argc != 4) {
    fprintf(stderr,
            "usage: lessons_to_man <manifest.tsv> <lessons-dir> <out-dir>\n");
    return 1;
  }
  Metas m = read_manifest(argv[1]);
  make_dir(argv[3]);
  write_index(argv[3], &m);
  for (size_t i = 0; i < m.n; i++) write_lesson(argv[3], &m, i, argv[2]);
  return 0;
}
