#ifndef EZRT_H
#define EZRT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <setjmp.h>

typedef enum {
  EZ_NOTHING = 0,
  EZ_INT,
  EZ_DEC,
  EZ_TEXT,
  EZ_BOOL,
  EZ_LIST
} EzTag;

typedef struct EzStr {
  size_t refs;
  size_t len;
  char data[];
} EzStr;

typedef struct EzList EzList;

typedef struct {
  EzTag tag;
  union {
    int64_t i;
    double d;
    EzStr *s;
    bool b;
    EzList *l;
  } as;
} EzValue;

struct EzList {
  size_t refs;
  size_t len;
  size_t cap;
  EzValue *items;
};

typedef struct {
  int64_t ncols;
  size_t len;
  size_t cap;
  EzValue *cells;
} EzTable;

/* lifecycle / errors */
void ez_boot(void);
extern int ez_line;
void ez_panic(const char *msg) __attribute__((noreturn));

/* TRY / CATCH */
typedef struct EzTryFrame {
  jmp_buf jb;
  struct EzTryFrame *prev;
} EzTryFrame;

void ez_try_push(EzTryFrame *f);
void ez_try_pop(void);
EzStr *ez_try_message(void);

/* allocation: individually owned, zero-filled memory (see ez_str_* and
 * generated object constructors). Scope-based autofree in generated code
 * releases owned values at lexical scope exit. */
void *ez_alloc(size_t n);

/* text */
EzStr *ez_str_new(const char *s);
EzStr *ez_str_from(const char *s, size_t len);
EzStr *ez_str_permanent(const char *s, size_t len);
EzStr *ez_str_retain(EzStr *s);
void ez_str_release(EzStr *s);
EzStr *ez_str_clone(EzStr *s);
EzStr *ez_str_concat(EzStr *a, EzStr *b);
int ez_str_cmp(EzStr *a, EzStr *b);
bool ez_str_eq(EzStr *a, EzStr *b);
EzStr *ez_text_of_int(int64_t x);
EzStr *ez_text_of_dec(double x);
EzStr *ez_text_of_bool(bool x);

/* values */
static inline EzValue ez_nothing(void) {
  EzValue v; v.tag = EZ_NOTHING; v.as.i = 0; return v;
}
static inline EzValue ez_val_int(int64_t x) {
  EzValue v; v.tag = EZ_INT; v.as.i = x; return v;
}
static inline EzValue ez_val_dec(double x) {
  EzValue v; v.tag = EZ_DEC; v.as.d = x; return v;
}
static inline EzValue ez_val_text(EzStr *s) {
  EzValue v; v.tag = EZ_TEXT; v.as.s = s; return v;
}
static inline EzValue ez_val_bool(bool x) {
  EzValue v; v.tag = EZ_BOOL; v.as.b = x; return v;
}
static inline EzValue ez_val_list(EzList *l) {
  EzValue v; v.tag = EZ_LIST; v.as.l = l; return v;
}

/* values: retain/release a boxed heap value (TEXT or LIST). */
void ez_value_retain(EzValue v);
void ez_value_release(EzValue v);

/* lists */
EzList *ez_list_new(void);
EzList *ez_list_from(int64_t n, EzValue *items);
EzList *ez_list_retain(EzList *l);
void ez_list_release(EzList *l);
EzList *ez_list_append(EzList *l, EzValue v);
EzList *ez_list_range(int64_t start, int64_t end, bool inclusive);
void ez_list_push(EzList *l, EzValue v);
EzValue ez_list_get(EzList *l, int64_t i);
void ez_list_set(EzList *l, int64_t i, EzValue v);
int64_t ez_list_len(EzList *l);

/* tables */
EzTable *ez_table_new(int64_t ncols);
int64_t ez_table_len(EzTable *t);
void ez_table_push(EzTable *t, EzValue *row);
EzValue ez_table_get(EzTable *t, int64_t row, int64_t col);
void ez_table_free(EzTable *t);
void ez_table_sort_indices(EzTable *t, EzList *idx, int64_t col, bool desc);

/* misc output */
void ez_put(const char *s);

/* string builtins */
int64_t ez_str_len(EzStr *s);
EzStr *ez_str_upper(EzStr *s);
EzStr *ez_str_lower(EzStr *s);
EzStr *ez_str_trim(EzStr *s);
EzStr *ez_str_substr(EzStr *s, int64_t start, int64_t len);
bool ez_str_contains(EzStr *s, EzStr *needle);
EzStr *ez_str_replace(EzStr *s, EzStr *old, EzStr *repl);

/* math builtins */
int64_t ez_abs_int(int64_t x);
double ez_abs_dec(double x);
int64_t ez_min_int(int64_t a, int64_t b);
int64_t ez_max_int(int64_t a, int64_t b);
double ez_min_dec(double a, double b);
double ez_max_dec(double a, double b);

/* random builtins */
double ez_random_dec(void);
int64_t ez_random_int(int64_t bound);

/* file builtins */
EzStr *ez_read_file(EzStr *path);
void ez_write_file(EzStr *path, EzStr *text);
void ez_append_file(EzStr *path, EzStr *text);
void ez_write_bytes(EzStr *path, EzStr *header, EzList *bytes);

int64_t ez_to_int(EzValue v);
double ez_to_dec(EzValue v);
EzStr *ez_to_text(EzValue v);
bool ez_to_bool(EzValue v);

/* output */
void ez_show(EzValue v);
void ez_prompt(EzValue v);
static inline void ez_space(void) { fputc(' ', stdout); }
static inline void ez_newline(void) { fputc('\n', stdout); }

/* input */
EzStr *ez_read_text(void);
int64_t ez_read_int(void);
double ez_read_dec(void);
bool ez_read_bool(void);

/* arithmetic */
static inline double ez_div_dec(double a, double b) {
  if (b == 0.0) ez_panic("division by zero");
  return a / b;
}
static inline int64_t ez_div_int(int64_t a, int64_t b) {
  if (b == 0) ez_panic("division by zero");
  if (a == INT64_MIN && b == -1) return INT64_MIN;
  return a / b;
}
static inline int64_t ez_mod_int(int64_t a, int64_t b) {
  if (b == 0) ez_panic("modulo by zero");
  if (a == INT64_MIN && b == -1) return 0;
  return a % b;
}

#endif
