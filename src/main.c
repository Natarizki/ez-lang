#define _POSIX_C_SOURCE 200809L
#include "ez.h"
#include "embedded.h"
#include "lessons.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define EZ_BUILD_STAMP __DATE__ " " __TIME__

static const char *cc_cmd(void) {
  const char *cc = getenv("CC");
  return (cc && *cc) ? cc : "cc";
}

static void usage(void) {
  printf("ez %s - Energetic Z\n", EZ_VERSION);
  printf("A tiny SQL-flavored language that compiles to C.\n\n");
  printf("usage:\n");
  printf("  ez run <file.ez> [args...]     compile and run\n");
  printf("  ez build <file.ez> [-o <out>]  compile to a native binary\n");
  printf("  ez check <file.ez>             parse and type-check only\n");
  printf("  ez c <file.ez>                 print the generated C\n");
  printf("  ez lesson [number|slug]        list or read the offline lessons\n");
  printf("  ez version                     show the version\n");
  printf("  ez help                        show this help\n");
  printf("\n");
  printf("Learn offline:\n");
  printf("  ez lesson                      show the %d-lesson course\n", EZ_LESSON_COUNT);
  printf("  ez lesson 1                    read lesson 1\n");
  printf("  ez lesson software-3d          read a lesson by slug\n");
  printf("\n");
  printf("The C compiler is taken from $CC (default: cc).\n");
  printf("Manual pages (when installed): man ez, man ez-lesson\n");
  printf("Full course and reference: https://natarizki.github.io/ez-lang/\n");
}

static bool lesson_is_help(const char *s) {
  return strcmp(s, "help") == 0 || strcmp(s, "--help") == 0 ||
         strcmp(s, "-h") == 0 || strcmp(s, "usage") == 0;
}

static bool lesson_ieq(const char *a, const char *b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++;
    b++;
  }
  return *a == *b;
}

static void print_lessons(void) {
  printf("ez %s - Energetic Z\n\n", EZ_VERSION);
  printf("%d lessons, built into this binary. Read one with:\n", EZ_LESSON_COUNT);
  printf("  ez lesson <number>     e.g. ez lesson 1\n");
  printf("  ez lesson <slug>       e.g. ez lesson welcome\n\n");

  const char *group = NULL;
  for (int i = 0; i < EZ_LESSON_COUNT; i++) {
    const EzLesson *l = &ez_lessons[i];
    if (!group || strcmp(group, l->group) != 0) {
      group = l->group;
      printf("%s\n", group);
    }
    printf("  %2d. %-38s %2d min  (%s)\n", i + 1, l->title, l->minutes, l->slug);
  }
  printf("\nManual: man ez-lesson   (or man ez-lesson-<slug>)\n");
}

static int cmd_lesson(int argc, char **argv) {
  if (argc < 1 || strcmp(argv[0], "list") == 0 || strcmp(argv[0], "--list") == 0) {
    print_lessons();
    return 0;
  }
  if (lesson_is_help(argv[0])) {
    printf("usage: ez lesson [number|slug]\n\n");
    printf("  ez lesson              list every lesson\n");
    printf("  ez lesson 3            read lesson 3\n");
    printf("  ez lesson tables       read the lesson whose slug is 'tables'\n");
    printf("\nLessons are compiled into ez, so they work offline.\n");
    return 0;
  }

  int index = -1;
  char *end = NULL;
  errno = 0;
  long number = strtol(argv[0], &end, 10);
  if (end && *end == '\0' && end != argv[0]) {
    if (errno != 0 || number < 1 || number > EZ_LESSON_COUNT)
      fatal_at(0, 0, "lesson number %ld is out of range (1-%d)", number, EZ_LESSON_COUNT);
    index = (int)number - 1;
  } else {
    for (int i = 0; i < EZ_LESSON_COUNT; i++) {
      if (lesson_ieq(argv[0], ez_lessons[i].slug)) {
        index = i;
        break;
      }
    }
  }

  if (index < 0) fatal_at(0, 0, "unknown lesson '%s' (try: ez lesson)", argv[0]);

  const EzLesson *l = &ez_lessons[index];
  printf("Lesson %d/%d - %s\n", index + 1, EZ_LESSON_COUNT, l->title);
  printf("%s - %d min - ez lesson %s\n\n", l->group, l->minutes, l->slug);
  fputs(l->body, stdout);
  size_t len = strlen(l->body);
  if (len > 0 && l->body[len - 1] != '\n') putchar('\n');
  return 0;
}

/* ---------- USE expansion ---------- */

typedef struct {
  char **items;
  int count;
  int cap;
} StrVec;

static void sv_add(StrVec *v, char *s) {
  if (v->count == v->cap) {
    v->cap = v->cap ? v->cap * 2 : 8;
    v->items = (char **)xrealloc(v->items, sizeof(char *) * (size_t)v->cap);
  }
  v->items[v->count++] = s;
}

static bool sv_has(StrVec *v, const char *s) {
  for (int i = 0; i < v->count; i++)
    if (strcmp(v->items[i], s) == 0) return true;
  return false;
}

static void sv_pop(StrVec *v) {
  if (v->count > 0) v->count--;
}

static char *dir_of(const char *path) {
  const char *slash = strrchr(path, '/');
  if (!slash) return xstrdup(".");
  if (slash == path) return xstrdup("/");
  size_t n = (size_t)(slash - path);
  char *d = (char *)xmalloc(n + 1);
  memcpy(d, path, n);
  d[n] = '\0';
  return d;
}

static char *resolve_use(const char *from_file, const char *name) {
  if (name[0] == '/') {
    char *real = realpath(name, NULL);
    return real ? real : xstrdup(name);
  }
  char *dir = dir_of(from_file);
  char *joined = path_join(dir, name);
  free(dir);
  char *real = realpath(joined, NULL);
  if (real) {
    free(joined);
    return real;
  }
  return joined;
}

static Program *parse_file(const char *path, SrcFile **out_src) {
  g_file = path;
  g_source = NULL;
  g_srcfile = NULL;
  size_t len = 0;
  char *src = read_file(path, &len);

  SrcFile *sf = (SrcFile *)xmalloc(sizeof(SrcFile));
  sf->path = xstrdup(path);
  sf->source = src;
  sf->len = len;
  src_activate(sf);

  Lexer lx;
  lexer_init(&lx, src);
  Program *p = parse_program(&lx);
  if (out_src) *out_src = sf;
  return p;
}

static int program_replace_use(Program *p, int idx, Program *sub) {
  int n = sub->count;
  if (n == 0) {
    memmove(&p->stmts[idx], &p->stmts[idx + 1],
            sizeof(Stmt *) * (size_t)(p->count - idx - 1));
    p->count--;
    return 0;
  }
  int new_count = p->count - 1 + n;
  if (new_count > p->cap) {
    while (p->cap < new_count) p->cap = p->cap ? p->cap * 2 : 8;
    p->stmts = (Stmt **)xrealloc(p->stmts, sizeof(Stmt *) * (size_t)p->cap);
  }
  memmove(&p->stmts[idx + n], &p->stmts[idx + 1],
          sizeof(Stmt *) * (size_t)(p->count - idx - 1));
  memcpy(&p->stmts[idx], sub->stmts, sizeof(Stmt *) * (size_t)n);
  p->count = new_count;
  return n;
}

static void expand_uses(Program *p, StrVec *stack, StrVec *included) {
  for (int i = 0; i < p->count;) {
    Stmt *s = p->stmts[i];
    if (s->kind != ST_USE) {
      i++;
      continue;
    }
    src_activate(s->src);
    char *resolved = resolve_use(s->src ? s->src->path : g_file, s->u.use.path);
    if (sv_has(stack, resolved))
      fatal_at(s->line, s->col, "circular USE of '%s'", resolved);
    if (sv_has(included, resolved)) {
      memmove(&p->stmts[i], &p->stmts[i + 1],
              sizeof(Stmt *) * (size_t)(p->count - i - 1));
      p->count--;
      free(resolved);
      continue;
    }
    if (access(resolved, R_OK) != 0)
      fatal_at(s->line, s->col, "cannot open '%s': %s", resolved, strerror(errno));
    sv_add(included, resolved);
    sv_add(stack, resolved);
    Program *sub = parse_file(resolved, NULL);
    expand_uses(sub, stack, included);
    sv_pop(stack);
    int inserted = program_replace_use(p, i, sub);
    free(sub->stmts);
    free(sub);
    i += inserted;
  }
}

static char *compile_source(const char *path) {
  StrVec stack;
  StrVec included;
  memset(&stack, 0, sizeof(stack));
  memset(&included, 0, sizeof(included));

  char *main_real = realpath(path, NULL);
  if (!main_real) main_real = xstrdup(path);
  sv_add(&included, main_real);
  sv_add(&stack, main_real);

  Program *p = parse_file(path, NULL);
  expand_uses(p, &stack, &included);
  sv_pop(&stack);

  ProgramInfo info;
  check_program(p, &info);
  return generate_c(p, &info, path);
}

static char *cache_dir(void) {
  const char *env = getenv("EZ_CACHE_DIR");
  char *dir;
  if (env && *env) {
    dir = xstrdup(env);
  } else {
    const char *xdg = getenv("XDG_CACHE_HOME");
    if (xdg && *xdg) {
      dir = path_join(xdg, "ez");
    } else {
      const char *home = getenv("HOME");
      if (home && *home) {
        char *base = path_join(home, ".cache");
        dir = path_join(base, "ez");
        free(base);
      } else {
        dir = xstrdup(".ez-cache");
      }
    }
  }
  mkdir_p(dir);
  return dir;
}

static void ensure_runtime(const char *cache) {
  char *h = path_join(cache, "ezrt.h");
  char *c = path_join(cache, "ezrt.c");
  write_file_if_changed(h, ez_embedded_h, sizeof(ez_embedded_h) - 1);
  write_file_if_changed(c, ez_embedded_c, sizeof(ez_embedded_c) - 1);
  free(h);
  free(c);
}

static uint64_t mix(uint64_t h, const void *p, size_t n) {
  const unsigned char *b = (const unsigned char *)p;
  for (size_t i = 0; i < n; i++) {
    h ^= b[i];
    h *= 1099511628211ULL;
  }
  return h;
}

static uint64_t source_hash(const char *csrc) {
  uint64_t h = 1469598103934665603ULL;
  h = mix(h, csrc, strlen(csrc));
  h = mix(h, EZ_VERSION, strlen(EZ_VERSION));
  h = mix(h, EZ_BUILD_STAMP, strlen(EZ_BUILD_STAMP));
  h = mix(h, cc_cmd(), strlen(cc_cmd()));
  h = mix(h, ez_embedded_h, sizeof(ez_embedded_h) - 1);
  h = mix(h, ez_embedded_c, sizeof(ez_embedded_c) - 1);
  return h;
}

static char *ensure_runtime_object(const char *cache) {
  char *rth = path_join(cache, "ezrt.h");
  char *rtc = path_join(cache, "ezrt.c");
  char *rto = path_join(cache, "ezrt.o");

  struct stat sc, sh, so;
  bool need = true;
  if (stat(rto, &so) == 0 && stat(rtc, &sc) == 0 && stat(rth, &sh) == 0 &&
      so.st_mtime >= sc.st_mtime && so.st_mtime >= sh.st_mtime)
    need = false;

  if (need) {
    char *qcache = shell_quote(cache);
    char *qrto = shell_quote(rto);
    char *qrtc = shell_quote(rtc);
    char *cmd = str_printf("%s -std=c11 -O2 -w -I%s -c -o %s %s", cc_cmd(), qcache, qrto, qrtc);
    int rc = system(cmd);
    free(qcache);
    free(qrto);
    free(qrtc);
    free(cmd);
    if (rc != 0) fatal_at(0, 0, "failed to compile the ez runtime");
  }
  free(rth);
  free(rtc);
  return rto;
}

static char *compile_cached(const char *file, const char *cache, char **out_cpath) {
  char *csrc = compile_source(file);
  ensure_runtime(cache);
  uint64_t h = source_hash(csrc);
  char *base = str_printf("%016llx", (unsigned long long)h);
  char *cpath = str_printf("%s/%s.c", cache, base);
  char *bin = str_printf("%s/%s", cache, base);
  write_file_if_changed(cpath, csrc, strlen(csrc));
  if (out_cpath) *out_cpath = xstrdup(cpath);
  free(base);
  free(cpath);
  free(csrc);
  return bin;
}

static void link_program(const char *cache, const char *cpath, const char *out) {
  char *rtobj = ensure_runtime_object(cache);
  char *qcache = shell_quote(cache);
  char *qcpath = shell_quote(cpath);
  char *qout = shell_quote(out);
  char *qrt = shell_quote(rtobj);
  char *cmd = str_printf("%s -std=c11 -O2 -w -I%s -o %s %s %s -lm", cc_cmd(), qcache,
                         qout, qcpath, qrt);
  int rc = system(cmd);
  free(qcache);
  free(qcpath);
  free(qout);
  free(qrt);
  free(cmd);
  free(rtobj);
  if (rc != 0) fatal_at(0, 0, "C compilation failed");
}

static int cmd_run(int argc, char **argv) {
  if (argc < 1) fatal_at(0, 0, "usage: ez run <file.ez> [args...]");
  const char *file = argv[0];
  char *cache = cache_dir();
  char *cpath = NULL;
  char *bin = compile_cached(file, cache, &cpath);

  if (access(bin, X_OK) != 0) link_program(cache, cpath, bin);

  char **args = (char **)xmalloc(sizeof(char *) * (size_t)(argc + 2));
  args[0] = bin;
  for (int i = 1; i < argc; i++) args[i] = argv[i];
  args[argc] = NULL;

  execv(bin, args);
  perror("ez: cannot run program");
  return 1;
}

static int cmd_build(int argc, char **argv) {
  if (argc < 1) fatal_at(0, 0, "usage: ez build <file.ez> [-o <out>]");
  const char *file = argv[0];
  char *out = NULL;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "-o") == 0) {
      if (i + 1 >= argc) fatal_at(0, 0, "-o needs an output name");
      out = xstrdup(argv[++i]);
    } else {
      fatal_at(0, 0, "unknown option '%s'", argv[i]);
    }
  }
  if (!out) out = path_basename_noext(file);

  char *cache = cache_dir();
  char *cpath = NULL;
  char *tmpbin = compile_cached(file, cache, &cpath);
  (void)tmpbin;

  char *rtobj = ensure_runtime_object(cache);
  char *qcache = shell_quote(cache);
  char *qcpath = shell_quote(cpath);
  char *qout = shell_quote(out);
  char *qrt = shell_quote(rtobj);
  char *cmd = str_printf("%s -std=c11 -O2 -w -I%s -o %s %s %s -lm", cc_cmd(), qcache,
                         qout, qcpath, qrt);
  int rc = system(cmd);
  free(qcache);
  free(qcpath);
  free(qout);
  free(qrt);
  free(cmd);
  free(rtobj);
  free(cpath);
  free(tmpbin);
  free(cache);
  if (rc != 0) fatal_at(0, 0, "C compilation failed");

  printf("built %s\n", out);
  free(out);
  return 0;
}

static int cmd_c(int argc, char **argv) {
  if (argc < 1) fatal_at(0, 0, "usage: ez c <file.ez>");
  char *csrc = compile_source(argv[0]);
  fputs(csrc, stdout);
  free(csrc);
  return 0;
}

static int cmd_check(int argc, char **argv) {
  if (argc < 1) fatal_at(0, 0, "usage: ez check <file.ez>");
  char *csrc = compile_source(argv[0]);
  free(csrc);
  printf("ok: %s\n", argv[0]);
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    usage();
    return 0;
  }
  const char *cmd = argv[1];
  if (strcmp(cmd, "run") == 0) return cmd_run(argc - 2, argv + 2);
  if (strcmp(cmd, "build") == 0) return cmd_build(argc - 2, argv + 2);
  if (strcmp(cmd, "c") == 0) return cmd_c(argc - 2, argv + 2);
  if (strcmp(cmd, "check") == 0) return cmd_check(argc - 2, argv + 2);
  if (strcmp(cmd, "lesson") == 0 || strcmp(cmd, "lessons") == 0)
    return cmd_lesson(argc - 2, argv + 2);
  if (strcmp(cmd, "version") == 0 || strcmp(cmd, "--version") == 0 ||
      strcmp(cmd, "-v") == 0) {
    printf("ez %s - Energetic Z\n", EZ_VERSION);
    return 0;
  }
  if (strcmp(cmd, "help") == 0 || strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0) {
    usage();
    return 0;
  }
  fatal_at(0, 0, "unknown command '%s' (try: ez help)", cmd);
}
