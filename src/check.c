#include "ez.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *type_name(EzType t) {
  switch (t) {
    case TY_INT: return "INTEGER";
    case TY_DEC: return "DECIMAL";
    case TY_TEXT: return "TEXT";
    case TY_BOOL: return "YESNO";
    case TY_NOTHING: return "NOTHING";
    case TY_LIST_INT: return "LIST OF INTEGER";
    case TY_LIST_DEC: return "LIST OF DECIMAL";
    case TY_LIST_TEXT: return "LIST OF TEXT";
    case TY_LIST_BOOL: return "LIST OF YESNO";
    case TY_LIST_NOTHING: return "LIST OF NOTHING";
    case TY_LIST_UNKNOWN: return "LIST OF UNKNOWN";
    case TY_OBJECT: return "OBJECT";
    case TY_UNKNOWN:
    default: return "unknown";
  }
}

bool is_list_type(EzType t) {
  return t >= TY_LIST_INT && t <= TY_LIST_UNKNOWN;
}

EzType list_elem_type(EzType t) {
  switch (t) {
    case TY_LIST_INT: return TY_INT;
    case TY_LIST_DEC: return TY_DEC;
    case TY_LIST_TEXT: return TY_TEXT;
    case TY_LIST_BOOL: return TY_BOOL;
    case TY_LIST_NOTHING: return TY_NOTHING;
    default: return TY_UNKNOWN;
  }
}

EzType list_type_of(EzType elem) {
  switch (elem) {
    case TY_INT: return TY_LIST_INT;
    case TY_DEC: return TY_LIST_DEC;
    case TY_TEXT: return TY_LIST_TEXT;
    case TY_BOOL: return TY_LIST_BOOL;
    case TY_NOTHING: return TY_LIST_NOTHING;
    default: return TY_LIST_UNKNOWN;
  }
}

typedef struct {
  ProgramInfo *info;
  FuncDef *func;   /* NULL while checking top-level code */
  Scope *scope;
  TableDef *select_table;
  SrcFile *src;
  bool strict;
  int changes;
} Ctx;

/* "did you mean" helpers, defined below. */
static const char *suggest_var(Scope *scope, const char *name);
static const char *suggest_func(ProgramInfo *info, const char *name);
static const char *suggest_field(TypeDef *td, const char *name);
static const char *suggest_method(ProgramInfo *info, TypeDef *td, const char *name);
static const char *suggest_type(ProgramInfo *info, const char *name);
static const char *suggest_table(ProgramInfo *info, const char *name);
static const char *suggest_column(TableDef *td, const char *name);

static bool is_num(EzType t) { return t == TY_INT || t == TY_DEC; }

static bool compatible(EzType want, EzType got) {
  if (want == got) return true;
  if (want == TY_DEC && got == TY_INT) return true;
  if (is_list_type(want) && got == TY_LIST_UNKNOWN) return true;
  if (is_list_type(want) && is_list_type(got)) {
    EzType ew = list_elem_type(want), eg = list_elem_type(got);
    if ((ew == TY_INT || ew == TY_DEC) && (eg == TY_INT || eg == TY_DEC)) return true;
  }
  return false;
}

/* ---------- scopes and variables ---------- */

static Scope *scope_new(Scope *parent) {
  Scope *s = (Scope *)xmalloc(sizeof(Scope));
  memset(s, 0, sizeof(*s));
  s->parent = parent;
  return s;
}

static Var *scope_find_local(Scope *s, const char *name) {
  for (int i = 0; i < s->count; i++)
    if (strcmp(s->vars[i]->name, name) == 0) return s->vars[i];
  return NULL;
}

static Var *scope_lookup(Scope *s, const char *name) {
  for (; s; s = s->parent) {
    Var *v = scope_find_local(s, name);
    if (v) return v;
  }
  return NULL;
}

static Var *var_new(ProgramInfo *info, Scope *scope, const char *name, int line,
                    SrcFile *src) {
  Var *v = (Var *)xmalloc(sizeof(Var));
  memset(v, 0, sizeof(*v));
  v->name = xstrdup(name);
  v->type = TY_UNKNOWN;
  v->line = line;
  v->scope = scope;
  v->src = src;
  v->id = info->var_count;
  v->cname = str_printf("v_%s_%d", name, v->id);

  if (scope->count == scope->cap) {
    scope->cap = scope->cap ? scope->cap * 2 : 8;
    scope->vars = (Var **)xrealloc(scope->vars, sizeof(Var *) * (size_t)scope->cap);
  }
  scope->vars[scope->count++] = v;

  if (info->var_count == info->var_cap) {
    info->var_cap = info->var_cap ? info->var_cap * 2 : 16;
    info->all_vars = (Var **)xrealloc(info->all_vars, sizeof(Var *) * (size_t)info->var_cap);
  }
  info->all_vars[info->var_count++] = v;
  return v;
}

static Var *var_for_set(Ctx *c, const char *name, int line) {
  Var *v = scope_lookup(c->scope, name);
  if (v) return v;
  return var_new(c->info, c->scope, name, line, c->src);
}

static FuncDef *func_find(ProgramInfo *info, const char *name) {
  for (int i = 0; i < info->func_count; i++) {
    FuncDef *f = info->funcs[i];
    if (f->recv_name) continue; /* methods are not free functions */
    if (strcmp(f->name, name) == 0) return f;
  }
  return NULL;
}

static FuncDef *method_find(ProgramInfo *info, TypeDef *recv, const char *name) {
  for (int i = 0; i < info->func_count; i++) {
    FuncDef *f = info->funcs[i];
    if (f->recv != recv || !f->recv_name) continue;
    if (strcmp(f->name, name) == 0) return f;
  }
  return NULL;
}

static TypeDef *type_find(ProgramInfo *info, const char *name) {
  for (int i = 0; i < info->type_count; i++)
    if (strcmp(info->types[i]->name, name) == 0) return info->types[i];
  return NULL;
}

static void type_add(ProgramInfo *info, TypeDef *td) {
  if (info->type_count == info->type_cap) {
    info->type_cap = info->type_cap ? info->type_cap * 2 : 8;
    info->types =
        (TypeDef **)xrealloc(info->types, sizeof(TypeDef *) * (size_t)info->type_cap);
  }
  info->types[info->type_count++] = td;
}

static int type_find_field(TypeDef *td, const char *name) {
  for (int i = 0; i < td->nfields; i++)
    if (strcmp(td->fields[i].name, name) == 0) return i;
  return -1;
}

static void func_add(ProgramInfo *info, FuncDef *f) {
  if (info->func_count == info->func_cap) {
    info->func_cap = info->func_cap ? info->func_cap * 2 : 8;
    info->funcs = (FuncDef **)xrealloc(info->funcs, sizeof(FuncDef *) * (size_t)info->func_cap);
  }
  info->funcs[info->func_count++] = f;
}

static TableDef *table_find(ProgramInfo *info, const char *name) {
  for (int i = 0; i < info->table_count; i++)
    if (strcmp(info->tables[i]->name, name) == 0) return info->tables[i];
  return NULL;
}

static void table_add(ProgramInfo *info, TableDef *td) {
  if (info->table_count == info->table_cap) {
    info->table_cap = info->table_cap ? info->table_cap * 2 : 8;
    info->tables =
        (TableDef **)xrealloc(info->tables, sizeof(TableDef *) * (size_t)info->table_cap);
  }
  info->tables[info->table_count++] = td;
}

static int table_find_column(TableDef *td, const char *name) {
  for (int i = 0; i < td->ncols; i++)
    if (strcmp(td->col_names[i], name) == 0) return i;
  return -1;
}

/* ---------- lenient inference ---------- */

static EzType join_type(EzType a, EzType b) {
  if (a == TY_UNKNOWN) return b;
  if (b == TY_UNKNOWN) return a;
  if (a == b) return a;
  if (is_list_type(a) && is_list_type(b)) {
    if (a == TY_LIST_UNKNOWN) return b;
    if (b == TY_LIST_UNKNOWN) return a;
    EzType ea = list_elem_type(a), eb = list_elem_type(b);
    if ((ea == TY_INT || ea == TY_DEC) && (eb == TY_INT || eb == TY_DEC))
      return list_type_of(join_type(ea, eb));
    return a; /* conflict; reported by the strict pass */
  }
  if (is_num(a) && is_num(b)) return TY_DEC;
  return a; /* conflict; reported by the strict pass */
}

static void set_var_type(Ctx *c, Var *v, EzType t) {
  EzType j = join_type(v->type, t);
  if (j != v->type) {
    v->type = j;
    c->changes++;
  }
}

/* Keep a parameter's signature type and its variable in sync. */
static void sync_param_type(Ctx *c, Var *v) {
  if (!v->is_param) return;
  for (int i = 0; i < c->info->func_count; i++) {
    FuncDef *f = c->info->funcs[i];
    for (int j = 0; j < f->nparams; j++) {
      if (f->params[j] != v) continue;
      if (f->param_annotated[j]) v->type = f->param_types[j];
      else f->param_types[j] = v->type;
      return;
    }
  }
}

/* Seed types that are known without inference, so dependent code can resolve. */
static void seed_known_types(Ctx *c) {
  for (int i = 0; i < c->info->var_count; i++) {
    Var *v = c->info->all_vars[i];
    if (v->type == TY_UNKNOWN && v->ask_target) {
      v->type = TY_TEXT;
      c->changes++;
      sync_param_type(c, v);
    }
  }
  for (int i = 0; i < c->info->func_count; i++) {
    FuncDef *f = c->info->funcs[i];
    if (!f->ret_annotated && !f->has_give && f->ret == TY_UNKNOWN) {
      f->ret = TY_NOTHING;
      c->changes++;
    }
  }
}

static EzType infer_expr(Ctx *c, Expr *e);

/* ---------- builtins ---------- */

typedef struct {
  const char *name;
  Builtin id;
  int arity;
} BuiltinInfo;

static const BuiltinInfo builtins[] = {
  {"LEN", BI_LENANY, 1},       {"UPPER", BI_UPPER, 1},
  {"LOWER", BI_LOWER, 1},       {"TRIM", BI_TRIM, 1},
  {"SUBSTR", BI_SUBSTR, 3},     {"CONTAINS", BI_CONTAINS, 2},
  {"REPLACE", BI_REPLACE, 3},   {"ABS", BI_ABS, 1},
  {"SQRT", BI_SQRT, 1},         {"POW", BI_POW, 2},
  {"FLOOR", BI_FLOOR, 1},       {"CEIL", BI_CEIL, 1},
  {"ROUND", BI_ROUND, 1},       {"MIN", BI_MIN, 2},
  {"MAX", BI_MAX, 2},           {"READ_FILE", BI_READ_FILE, 1},
  {"WRITE_FILE", BI_WRITE_FILE, 2}, {"APPEND_FILE", BI_APPEND_FILE, 2},
  {"WRITE_BYTES", BI_WRITE_BYTES, 3},
  {"SIN", BI_SIN, 1},           {"COS", BI_COS, 1},
  {"TAN", BI_TAN, 1},           {"ASIN", BI_ASIN, 1},
  {"ACOS", BI_ACOS, 1},         {"ATAN", BI_ATAN, 1},
  {"ATAN2", BI_ATAN2, 2},       {"PI", BI_PI, 0},
  {"RANDOM", BI_RANDOM, 0},     {"RANDOM_INT", BI_RANDOM_INT, 1},
  {"RANGE", BI_RANGE, 2},       {"APPEND", BI_APPEND, 2},
};

static Builtin builtin_find(const char *name) {
  for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++)
    if (strcasecmp(builtins[i].name, name) == 0) return builtins[i].id;
  return BI_NONE;
}

static const char *builtin_name(Builtin bi) {
  for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++)
    if (builtins[i].id == bi) return builtins[i].name;
  return "builtin";
}

static EzType bi_arg(Ctx *c, Expr *e, Builtin bi, int i, EzType want) {
  Expr *arg = e->u.call.args[i];
  EzType at = infer_expr(c, arg);
  if (c->strict) {
    if (at == TY_UNKNOWN)
      fatal_at(arg->line, arg->col, "cannot infer the type of an argument to '%s'",
               builtin_name(bi));
    if (!compatible(want, at))
      fatal_at(arg->line, arg->col, "%s expects %s for argument %d but got %s",
               builtin_name(bi), type_name(want), i + 1, type_name(at));
  }
  return at;
}

static EzType bi_num_arg(Ctx *c, Expr *e, Builtin bi, int i) {
  Expr *arg = e->u.call.args[i];
  EzType at = infer_expr(c, arg);
  if (c->strict) {
    if (at == TY_UNKNOWN)
      fatal_at(arg->line, arg->col, "cannot infer the type of an argument to '%s'",
               builtin_name(bi));
    if (!is_num(at))
      fatal_at(arg->line, arg->col, "%s expects a number for argument %d but got %s",
               builtin_name(bi), i + 1, type_name(at));
  }
  return at;
}

static EzType infer_builtin(Ctx *c, Expr *e, Builtin bi) {
  e->u.call.builtin = (int)bi;

  int want_argc = 0;
  for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++)
    if (builtins[i].id == bi) want_argc = builtins[i].arity;

  if (c->strict && bi != BI_RANGE && e->u.call.argc != want_argc)
    fatal_at(e->line, e->col, "%s takes %d argument%s but got %d", builtin_name(bi),
             want_argc, want_argc == 1 ? "" : "s", e->u.call.argc);

  for (int i = want_argc; i < e->u.call.argc; i++) infer_expr(c, e->u.call.args[i]);

  int n = e->u.call.argc < want_argc ? e->u.call.argc : want_argc;
  EzType a0 = TY_UNKNOWN, a1 = TY_UNKNOWN;

  switch (bi) {
    case BI_LEN:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      return TY_INT;
    case BI_LENANY:
      if (n > 0) {
        EzType at = infer_expr(c, e->u.call.args[0]);
        if (c->strict && at != TY_UNKNOWN && at != TY_TEXT && !is_list_type(at))
          fatal_at(e->u.call.args[0]->line, e->u.call.args[0]->col,
                   "len expects text or a list but got %s", type_name(at));
      }
      return TY_INT;
    case BI_RANGE:
      if (c->strict && (e->u.call.argc < 1 || e->u.call.argc > 2))
        fatal_at(e->line, e->col, "range takes 1 or 2 arguments but got %d",
                 e->u.call.argc);
      for (int i = 0; i < n; i++) bi_arg(c, e, bi, i, TY_INT);
      return TY_LIST_INT;
    case BI_APPEND: {
      EzType lt = TY_UNKNOWN;
      if (n > 0) {
        lt = infer_expr(c, e->u.call.args[0]);
        if (c->strict && lt != TY_UNKNOWN && !is_list_type(lt))
          fatal_at(e->u.call.args[0]->line, e->u.call.args[0]->col,
                   "append expects a list but got %s", type_name(lt));
      }
      if (n > 1) {
        EzType want = is_list_type(lt) ? list_elem_type(lt) : TY_UNKNOWN;
        if (want == TY_UNKNOWN || want == TY_LIST_UNKNOWN)
          infer_expr(c, e->u.call.args[1]);
        else
          bi_arg(c, e, bi, 1, want);
      }
      return lt;
    }
    case BI_UPPER:
    case BI_LOWER:
    case BI_TRIM:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      return TY_TEXT;
    case BI_SUBSTR:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      if (n > 1) bi_arg(c, e, bi, 1, TY_INT);
      if (n > 2) bi_arg(c, e, bi, 2, TY_INT);
      return TY_TEXT;
    case BI_CONTAINS:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      if (n > 1) bi_arg(c, e, bi, 1, TY_TEXT);
      return TY_BOOL;
    case BI_REPLACE:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      if (n > 1) bi_arg(c, e, bi, 1, TY_TEXT);
      if (n > 2) bi_arg(c, e, bi, 2, TY_TEXT);
      return TY_TEXT;
    case BI_ABS:
      if (n > 0) a0 = bi_num_arg(c, e, bi, 0);
      return a0;
    case BI_SQRT:
      if (n > 0) bi_num_arg(c, e, bi, 0);
      return TY_DEC;
    case BI_POW:
      if (n > 0) bi_num_arg(c, e, bi, 0);
      if (n > 1) bi_num_arg(c, e, bi, 1);
      return TY_DEC;
    case BI_FLOOR:
    case BI_CEIL:
    case BI_ROUND:
      if (n > 0) bi_num_arg(c, e, bi, 0);
      return TY_INT;
    case BI_MIN:
    case BI_MAX:
      if (n > 0) a0 = bi_num_arg(c, e, bi, 0);
      if (n > 1) a1 = bi_num_arg(c, e, bi, 1);
      if (a0 == TY_UNKNOWN || a1 == TY_UNKNOWN) return TY_UNKNOWN;
      return (a0 == TY_INT && a1 == TY_INT) ? TY_INT : TY_DEC;
    case BI_READ_FILE:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      return TY_TEXT;
    case BI_WRITE_FILE:
    case BI_APPEND_FILE:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      if (n > 1) bi_arg(c, e, bi, 1, TY_TEXT);
      return TY_NOTHING;
    case BI_WRITE_BYTES:
      if (n > 0) bi_arg(c, e, bi, 0, TY_TEXT);
      if (n > 1) bi_arg(c, e, bi, 1, TY_TEXT);
      if (n > 2) bi_arg(c, e, bi, 2, TY_LIST_INT);
      return TY_NOTHING;
    case BI_SIN:
    case BI_COS:
    case BI_TAN:
    case BI_ASIN:
    case BI_ACOS:
    case BI_ATAN:
      if (n > 0) bi_num_arg(c, e, bi, 0);
      return TY_DEC;
    case BI_ATAN2:
      if (n > 0) bi_num_arg(c, e, bi, 0);
      if (n > 1) bi_num_arg(c, e, bi, 1);
      return TY_DEC;
    case BI_PI:
      return TY_DEC;
    case BI_RANDOM:
      return TY_DEC;
    case BI_RANDOM_INT:
      if (n > 0) bi_num_arg(c, e, bi, 0);
      return TY_INT;
    case BI_NONE:
    default:
      return TY_UNKNOWN;
  }
}

static EzType infer_constructor(Ctx *c, Expr *e, TypeDef *td) {
  e->u.call.ctor = td;
  e->obj = td;

  if (c->strict && e->u.call.argc != td->nfields)
    fatal_at(e->line, e->col, "type '%s' takes %d field%s but got %d", td->name,
             td->nfields, td->nfields == 1 ? "" : "s", e->u.call.argc);

  int n = e->u.call.argc < td->nfields ? e->u.call.argc : td->nfields;
  for (int i = 0; i < n; i++) {
    Expr *arg = e->u.call.args[i];
    EzType at = infer_expr(c, arg);
    EzType ft = td->fields[i].type;
    if (c->strict) {
      if (at == TY_UNKNOWN)
        fatal_at(arg->line, arg->col, "cannot infer the type of an argument to '%s'",
                 td->name);
      if (!compatible(ft, at))
        fatal_at(arg->line, arg->col, "type '%s' field '%s' expects %s but got %s",
                 td->name, td->fields[i].name, type_name(ft), type_name(at));
    }
  }
  for (int i = td->nfields; i < e->u.call.argc; i++) infer_expr(c, e->u.call.args[i]);
  return TY_OBJECT;
}

static EzType infer_call(Ctx *c, Expr *e) {
  TypeDef *ctor = type_find(c->info, e->u.call.name);
  if (ctor) return infer_constructor(c, e, ctor);

  FuncDef *f = func_find(c->info, e->u.call.name);
  if (!f) {
    Builtin bi = builtin_find(e->u.call.name);
    if (bi != BI_NONE) return infer_builtin(c, e, bi);
    if (c->strict) {
      const char *sug = suggest_func(c->info, e->u.call.name);
      if (sug)
        fatal_at(e->line, e->col, "unknown function '%s' (did you mean '%s'?)",
                 e->u.call.name, sug);
      fatal_at(e->line, e->col, "unknown function '%s'", e->u.call.name);
    }
    return TY_UNKNOWN;
  }
  e->u.call.func = f;

  if (c->strict && e->u.call.argc != f->nparams)
    fatal_at(e->line, e->col, "function '%s' takes %d argument%s but got %d",
             f->name, f->nparams, f->nparams == 1 ? "" : "s", e->u.call.argc);

  int n = e->u.call.argc < f->nparams ? e->u.call.argc : f->nparams;
  for (int i = 0; i < n; i++) {
    Expr *arg = e->u.call.args[i];
    EzType at = infer_expr(c, arg);
    EzType pt = f->param_types[i];

    if (c->strict) {
      if (at == TY_UNKNOWN)
        fatal_at(arg->line, arg->col, "cannot infer the type of an argument to '%s'", f->name);
      if (pt == TY_OBJECT && at == TY_OBJECT && f->param_objs[i] != arg->obj)
        fatal_at(arg->line, arg->col,
                 "function '%s' expects %s for '%s' but got %s", f->name,
                 f->param_objs[i] ? f->param_objs[i]->name : "an object",
                 f->param_names[i], arg->obj ? arg->obj->name : "an object");
      if (!compatible(pt, at))
        fatal_at(arg->line, arg->col,
                 "function '%s' expects %s for '%s' but got %s", f->name,
                 type_name(pt), f->param_names[i], type_name(at));
    } else if (!f->param_annotated[i] && at != TY_UNKNOWN) {
      EzType j = join_type(pt, at);
      if (j != pt) {
        f->param_types[i] = j;
        f->params[i]->type = j;
        c->changes++;
      }
      if (at == TY_OBJECT && !f->param_objs[i]) {
        f->param_objs[i] = arg->obj;
        f->params[i]->obj = arg->obj;
        c->changes++;
      }
    }
  }

  /* Still infer types for surplus arguments so their errors surface normally. */
  for (int i = f->nparams; i < e->u.call.argc; i++) infer_expr(c, e->u.call.args[i]);

  e->obj = f->ret_obj;
  return f->ret;
}

static EzType infer_expr(Ctx *c, Expr *e) {
  src_activate(e->src);
  c->src = e->src;
  EzType t = TY_UNKNOWN;
  switch (e->kind) {
    case EX_INT: t = TY_INT; break;
    case EX_DEC: t = TY_DEC; break;
    case EX_STR: t = TY_TEXT; break;
    case EX_BOOL: t = TY_BOOL; break;
    case EX_NOTHING: t = TY_NOTHING; break;
    case EX_ARGS: t = TY_LIST_TEXT; break;
    case EX_NAME: {
      if (c->select_table) {
        int idx = table_find_column(c->select_table, e->u.name);
        if (idx >= 0) {
          e->is_column = true;
          e->col_index = idx;
          t = c->select_table->col_types[idx];
          break;
        }
      }
      Var *v = scope_lookup(c->scope, e->u.name);
      if (!v) {
        if (c->strict) {
          if (strcmp(e->u.name, "SELF") == 0)
            fatal_at(e->line, e->col, "SELF can only be used inside a method");
          const char *sug = suggest_var(c->scope, e->u.name);
          if (sug)
            fatal_at(e->line, e->col, "unknown variable '%s' (did you mean '%s'?)",
                     e->u.name, sug);
          fatal_at(e->line, e->col, "unknown variable '%s'", e->u.name);
        }
        break;
      }
      e->var = v;
      e->obj = v->obj;
      if (c->strict) {
        if (!v->initialized)
          fatal_at(e->line, e->col, "variable '%s' is used before it is set", e->u.name);
        if (v->type == TY_UNKNOWN)
          fatal_at(e->line, e->col, "cannot infer the type of '%s'", e->u.name);
      }
      t = v->type;
      break;
    }
    case EX_UNARY: {
      EzType a = infer_expr(c, e->u.unary.a);
      if (a == TY_UNKNOWN) break;
      if (e->u.unary.op == TK_NOT) {
        if (a != TY_BOOL) {
          if (c->strict)
            fatal_at(e->line, e->col, "NOT needs a YESNO value, not %s", type_name(a));
          break;
        }
        t = TY_BOOL;
      } else {
        if (!is_num(a)) {
          if (c->strict) fatal_at(e->line, e->col, "cannot negate %s", type_name(a));
          break;
        }
        t = a;
      }
      break;
    }
    case EX_BINARY: {
      EzType a = infer_expr(c, e->u.binary.a);
      EzType b = infer_expr(c, e->u.binary.b);
      if (a == TY_UNKNOWN || b == TY_UNKNOWN) break;
      TokenKind op = e->u.binary.op;
      if (op == TK_AND || op == TK_OR) {
        if (a != TY_BOOL || b != TY_BOOL) {
          if (c->strict)
            fatal_at(e->line, e->col, "%s needs YESNO values, not %s and %s",
                     op == TK_AND ? "AND" : "OR", type_name(a), type_name(b));
          break;
        }
        t = TY_BOOL;
      } else if (op == TK_PLUS) {
        if (a == TY_OBJECT || b == TY_OBJECT) {
          if (c->strict)
            fatal_at(e->line, e->col, "cannot add %s and %s", type_name(a), type_name(b));
          break;
        }
        if (a == TY_TEXT || b == TY_TEXT) {
          if (a == TY_NOTHING || b == TY_NOTHING) {
            if (c->strict) fatal_at(e->line, e->col, "cannot join NOTHING with text");
            break;
          }
          t = TY_TEXT;
        } else if (is_num(a) && is_num(b)) {
          t = (a == TY_INT && b == TY_INT) ? TY_INT : TY_DEC;
        } else {
          if (c->strict)
            fatal_at(e->line, e->col, "cannot add %s and %s", type_name(a), type_name(b));
          break;
        }
      } else if (op == TK_MINUS || op == TK_STAR) {
        if (!is_num(a) || !is_num(b)) {
          if (c->strict)
            fatal_at(e->line, e->col, "cannot use %s with %s and %s",
                     op == TK_MINUS ? "-" : "*", type_name(a), type_name(b));
          break;
        }
        t = (a == TY_INT && b == TY_INT) ? TY_INT : TY_DEC;
      } else if (op == TK_SLASH) {
        if (!is_num(a) || !is_num(b)) {
          if (c->strict)
            fatal_at(e->line, e->col, "/ needs numbers, not %s and %s",
                     type_name(a), type_name(b));
          break;
        }
        t = TY_DEC;
      } else if (op == TK_DIV || op == TK_MOD || op == TK_PERCENT) {
        if (!is_num(a) || !is_num(b)) {
          if (c->strict)
            fatal_at(e->line, e->col, "%s needs numbers, not %s and %s",
                     op == TK_DIV ? "DIV" : "MOD", type_name(a), type_name(b));
          break;
        }
        t = TY_INT;
      } else {
        bool eq = (op == TK_EQ || op == TK_NE);
        if (a == TY_OBJECT || b == TY_OBJECT) {
          if (c->strict)
            fatal_at(e->line, e->col, "cannot compare objects; compare their fields");
          break;
        }
        if (is_num(a) && is_num(b)) {
          t = TY_BOOL;
        } else if (a == TY_TEXT && b == TY_TEXT) {
          t = TY_BOOL;
        } else if (a == TY_BOOL && b == TY_BOOL && eq) {
          t = TY_BOOL;
        } else if (a == TY_NOTHING && b == TY_NOTHING && eq) {
          t = TY_BOOL;
        } else {
          if (c->strict)
            fatal_at(e->line, e->col, "cannot compare %s and %s", type_name(a),
                     type_name(b));
          break;
        }
      }
      break;
    }
    case EX_CAST: {
      EzType a = infer_expr(c, e->u.cast.a);
      if (a == TY_UNKNOWN) break;
      if (a == TY_NOTHING) {
        if (c->strict) fatal_at(e->line, e->col, "cannot CAST NOTHING");
        break;
      }
      if (a == TY_OBJECT) {
        if (c->strict) fatal_at(e->line, e->col, "cannot CAST an object");
        break;
      }
      t = e->u.cast.to;
      break;
    }
    case EX_TERNARY: {
      EzType ct = infer_expr(c, e->u.ternary.cond);
      EzType at = infer_expr(c, e->u.ternary.a);
      EzType bt = infer_expr(c, e->u.ternary.b);
      if (c->strict && ct != TY_UNKNOWN && ct != TY_BOOL)
        fatal_at(e->u.ternary.cond->line, e->u.ternary.cond->col,
                 "a condition (? :) needs a YESNO value, not %s", type_name(ct));
      if (at == TY_UNKNOWN || bt == TY_UNKNOWN) break;
      if (c->strict && at != bt && !compatible(at, bt) && !compatible(bt, at))
        fatal_at(e->line, e->col, "both branches of a conditional must have the same type (found %s and %s)",
                 type_name(at), type_name(bt));
      t = join_type(at, bt);
      if (t == TY_OBJECT) e->obj = e->u.ternary.a->obj;
      break;
    }
    case EX_RANGE: {
      EzType at = infer_expr(c, e->u.range.a);
      EzType bt = infer_expr(c, e->u.range.b);
      if (c->strict && at != TY_UNKNOWN && at != TY_INT)
        fatal_at(e->u.range.a->line, e->u.range.a->col,
                 "a range needs whole numbers, not %s", type_name(at));
      if (c->strict && bt != TY_UNKNOWN && bt != TY_INT)
        fatal_at(e->u.range.b->line, e->u.range.b->col,
                 "a range needs whole numbers, not %s", type_name(bt));
      if (at == TY_UNKNOWN || bt == TY_UNKNOWN) break;
      t = TY_LIST_INT;
      break;
    }
    case EX_CALL:
      t = infer_call(c, e);
      break;
    case EX_LIST: {
      EzType elem = TY_UNKNOWN;
      for (int i = 0; i < e->u.list.count; i++) {
        EzType it = infer_expr(c, e->u.list.items[i]);
        if (it == TY_OBJECT)
          fatal_at(e->u.list.items[i]->line, e->u.list.items[i]->col,
                   "lists of objects are not supported");
        if (c->strict) {
          if (it == TY_UNKNOWN)
            fatal_at(e->u.list.items[i]->line, e->u.list.items[i]->col,
                     "cannot infer the type of a list element");
          if (elem == TY_UNKNOWN) {
            elem = it;
          } else if (!compatible(elem, it) && !compatible(it, elem)) {
            fatal_at(e->u.list.items[i]->line, e->u.list.items[i]->col,
                     "list elements must all have the same type (found %s and %s)",
                     type_name(elem), type_name(it));
          } else {
            elem = join_type(elem, it);
          }
        } else {
          elem = join_type(elem, it);
        }
      }
      t = (elem == TY_UNKNOWN) ? TY_LIST_UNKNOWN : list_type_of(elem);
      break;
    }
    case EX_INDEX: {
      EzType bt = infer_expr(c, e->u.index.a);
      EzType it = infer_expr(c, e->u.index.index);
      if (bt == TY_UNKNOWN || it == TY_UNKNOWN) break;
      if (!is_list_type(bt)) {
        if (c->strict)
          fatal_at(e->line, e->col, "indexing needs a list, not %s", type_name(bt));
        break;
      }
      if (bt == TY_LIST_UNKNOWN) {
        if (c->strict)
          fatal_at(e->line, e->col, "cannot infer the element type of the list");
        break;
      }
      if (!is_num(it)) {
        if (c->strict)
          fatal_at(e->u.index.index->line, e->u.index.index->col,
                   "list index needs a number, not %s", type_name(it));
        break;
      }
      t = list_elem_type(bt);
      break;
    }
    case EX_COUNT: {
      EzType at = infer_expr(c, e->u.count.a);
      if (at == TY_UNKNOWN) break;
      if (!is_list_type(at)) {
        if (c->strict)
          fatal_at(e->line, e->col, "COUNT needs a list, not %s", type_name(at));
        break;
      }
      t = TY_INT;
      break;
    }
    case EX_FIELD: {
      EzType rt = infer_expr(c, e->u.field.recv);
      if (rt == TY_UNKNOWN) break;
      if (rt != TY_OBJECT) {
        if (c->strict)
          fatal_at(e->line, e->col, "field access needs an object, not %s", type_name(rt));
        break;
      }
      TypeDef *td = e->u.field.recv->obj;
      if (!td) {
        if (c->strict)
          fatal_at(e->line, e->col, "cannot infer the type of the object");
        break;
      }
      int idx = type_find_field(td, e->u.field.name);
      if (idx < 0) {
        if (c->strict) {
          const char *sug = suggest_field(td, e->u.field.name);
          if (sug)
            fatal_at(e->line, e->col,
                     "type '%s' has no field named '%s' (did you mean '%s'?)", td->name,
                     e->u.field.name, sug);
          fatal_at(e->line, e->col, "type '%s' has no field named '%s'", td->name,
                   e->u.field.name);
        }
        break;
      }
      e->u.field.field = &td->fields[idx];
      t = td->fields[idx].type;
      break;
    }
    case EX_METHOD: {
      EzType rt = infer_expr(c, e->u.method.recv);
      if (rt == TY_UNKNOWN) break;
      if (rt != TY_OBJECT) {
        if (c->strict)
          fatal_at(e->line, e->col, "method call needs an object, not %s", type_name(rt));
        break;
      }
      TypeDef *td = e->u.method.recv->obj;
      if (!td) {
        if (c->strict)
          fatal_at(e->line, e->col, "cannot infer the type of the object");
        break;
      }
      FuncDef *m = method_find(c->info, td, e->u.method.name);
      if (!m) {
        if (c->strict) {
          const char *sug = suggest_method(c->info, td, e->u.method.name);
          if (sug)
            fatal_at(e->line, e->col,
                     "type '%s' has no method named '%s' (did you mean '%s'?)", td->name,
                     e->u.method.name, sug);
          fatal_at(e->line, e->col, "type '%s' has no method named '%s'", td->name,
                   e->u.method.name);
        }
        break;
      }
      e->u.method.func = m;

      if (c->strict && e->u.method.argc != m->nparams)
        fatal_at(e->line, e->col, "method '%s.%s' takes %d argument%s but got %d", td->name,
                 m->name, m->nparams, m->nparams == 1 ? "" : "s", e->u.method.argc);

      int mn = e->u.method.argc < m->nparams ? e->u.method.argc : m->nparams;
      for (int i = 0; i < mn; i++) {
        Expr *arg = e->u.method.args[i];
        EzType at = infer_expr(c, arg);
        EzType pt = m->param_types[i];
        if (c->strict) {
          if (at == TY_UNKNOWN)
            fatal_at(arg->line, arg->col, "cannot infer the type of an argument to '%s.%s'",
                     td->name, m->name);
          if (pt == TY_OBJECT && at == TY_OBJECT && m->param_objs[i] != arg->obj)
            fatal_at(arg->line, arg->col,
                     "method '%s.%s' expects %s for '%s' but got %s", td->name, m->name,
                     m->param_objs[i] ? m->param_objs[i]->name : "an object",
                     m->param_names[i], arg->obj ? arg->obj->name : "an object");
          if (!compatible(pt, at))
            fatal_at(arg->line, arg->col,
                     "method '%s.%s' expects %s for '%s' but got %s", td->name, m->name,
                     type_name(pt), m->param_names[i], type_name(at));
        } else if (!m->param_annotated[i] && at != TY_UNKNOWN) {
          EzType j = join_type(pt, at);
          if (j != pt) {
            m->param_types[i] = j;
            m->params[i]->type = j;
            c->changes++;
          }
          if (at == TY_OBJECT && !m->param_objs[i]) {
            m->param_objs[i] = arg->obj;
            m->params[i]->obj = arg->obj;
            c->changes++;
          }
        }
      }
      for (int i = m->nparams; i < e->u.method.argc; i++)
        infer_expr(c, e->u.method.args[i]);

      e->obj = m->ret_obj;
      t = m->ret;
      break;
    }
  }
  e->type = t;
  return t;
}

static Scope *ensure_scope(Scope **slot, Scope *parent) {
  if (!*slot) *slot = scope_new(parent);
  return *slot;
}

/* ---------- "did you mean" suggestions ---------- */

static bool close_enough(const char *a, const char *b, int d) {
  int max = (int)strlen(a);
  if ((int)strlen(b) > max) max = (int)strlen(b);
  int limit = max <= 3 ? 1 : 2;
  return d > 0 && d <= limit;
}

static const char *suggest_var(Scope *scope, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (Scope *s = scope; s; s = s->parent)
    for (int i = 0; i < s->count; i++) {
      int d = name_distance(name, s->vars[i]->name);
      if (d < bd) {
        bd = d;
        best = s->vars[i]->name;
      }
    }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static const char *suggest_func(ProgramInfo *info, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (int i = 0; i < info->func_count; i++) {
    FuncDef *f = info->funcs[i];
    if (f->recv) continue;
    int d = name_distance(name, f->name);
    if (d < bd) {
      bd = d;
      best = f->name;
    }
  }
  for (int i = 0; i < info->type_count; i++) {
    int d = name_distance(name, info->types[i]->name);
    if (d < bd) {
      bd = d;
      best = info->types[i]->name;
    }
  }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static const char *suggest_field(TypeDef *td, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (int i = 0; i < td->nfields; i++) {
    int d = name_distance(name, td->fields[i].name);
    if (d < bd) {
      bd = d;
      best = td->fields[i].name;
    }
  }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static const char *suggest_method(ProgramInfo *info, TypeDef *td, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (int i = 0; i < info->func_count; i++) {
    FuncDef *f = info->funcs[i];
    if (f->recv != td) continue;
    int d = name_distance(name, f->name);
    if (d < bd) {
      bd = d;
      best = f->name;
    }
  }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static const char *suggest_type(ProgramInfo *info, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (int i = 0; i < info->type_count; i++) {
    int d = name_distance(name, info->types[i]->name);
    if (d < bd) {
      bd = d;
      best = info->types[i]->name;
    }
  }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static const char *suggest_table(ProgramInfo *info, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (int i = 0; i < info->table_count; i++) {
    int d = name_distance(name, info->tables[i]->name);
    if (d < bd) {
      bd = d;
      best = info->tables[i]->name;
    }
  }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static const char *suggest_column(TableDef *td, const char *name) {
  const char *best = NULL;
  int bd = 1 << 30;
  for (int i = 0; i < td->ncols; i++) {
    int d = name_distance(name, td->col_names[i]);
    if (d < bd) {
      bd = d;
      best = td->col_names[i];
    }
  }
  return (best && close_enough(name, best, bd)) ? best : NULL;
}

static void infer_body(Ctx *c, Stmt **body, int count);

static bool is_match_pattern(Expr *e) {
  switch (e->kind) {
    case EX_INT:
    case EX_DEC:
    case EX_STR:
    case EX_BOOL:
    case EX_NOTHING:
      return true;
    case EX_UNARY:
      return e->u.unary.op == TK_MINUS &&
             (e->u.unary.a->kind == EX_INT || e->u.unary.a->kind == EX_DEC);
    default:
      return false;
  }
}

static void infer_stmt(Ctx *c, Stmt *s) {
  src_activate(s->src);
  c->src = s->src;
  switch (s->kind) {
    case ST_SET: {
      Var *v = var_for_set(c, s->u.set.name, s->line);
      s->u.set.var = v;
      EzType t = infer_expr(c, s->u.set.value);
      if (!c->strict) {
        if (t != TY_UNKNOWN) {
          set_var_type(c, v, t);
          sync_param_type(c, v);
          if (t == TY_OBJECT && v->type == TY_OBJECT && !v->obj)
            v->obj = s->u.set.value->obj;
        }
      } else {
        if (v->type == TY_UNKNOWN) {
          if (t == TY_UNKNOWN)
            fatal_at(s->line, s->col, "cannot infer the type of '%s'", v->name);
          v->type = t;
          if (t == TY_OBJECT) v->obj = s->u.set.value->obj;
        } else if (v->type == TY_OBJECT && t == TY_OBJECT &&
                   v->obj != s->u.set.value->obj) {
          fatal_at(s->line, s->col, "variable '%s' is %s but the value is %s", v->name,
                   v->obj ? v->obj->name : "an object",
                   s->u.set.value->obj ? s->u.set.value->obj->name : "an object");
        } else if (!compatible(v->type, t)) {
          if (v->type == TY_NOTHING || t == TY_NOTHING)
            fatal_at(s->line, s->col, "variable '%s' cannot mix NOTHING with %s", v->name,
                     type_name(v->type == TY_NOTHING ? t : v->type));
          fatal_at(s->line, s->col, "variable '%s' is used as %s and as %s", v->name,
                   type_name(v->type), type_name(t));
        }
        v->initialized = true;
      }
      break;
    }
    case ST_SET_FIELD: {
      Expr *target = s->u.set_field.target;
      EzType tt = infer_expr(c, target);
      EzType vt = infer_expr(c, s->u.set_field.value);
      if (!c->strict) break;
      if (tt == TY_UNKNOWN)
        fatal_at(s->line, s->col, "cannot infer the type of the field");
      if (tt == TY_OBJECT)
        fatal_at(s->line, s->col, "cannot store an object in a field");
      if (!compatible(tt, vt)) {
        FieldDef *fd = target->u.field.field;
        fatal_at(s->u.set_field.value->line, s->u.set_field.value->col,
                 "field '%s' expects %s but got %s", fd ? fd->name : "?",
                 type_name(tt), type_name(vt));
      }
      break;
    }
    case ST_SET_INDEX: {
      Expr *target = s->u.set_index.target;
      Expr *base = target->u.index.a;
      EzType tt = infer_expr(c, target);
      EzType vt = infer_expr(c, s->u.set_index.value);
      if (!c->strict) {
        if (base->kind == EX_NAME && base->var && vt != TY_UNKNOWN &&
            vt != TY_NOTHING && vt != TY_OBJECT) {
          Var *bv = base->var;
          if (bv->type == TY_LIST_UNKNOWN ||
              (is_list_type(bv->type) && list_elem_type(bv->type) == TY_UNKNOWN)) {
            set_var_type(c, bv, list_type_of(vt));
            sync_param_type(c, bv);
          }
        }
        break;
      }
      if (tt == TY_UNKNOWN) {
        if (is_list_type(base->type) && base->type == TY_LIST_UNKNOWN)
          fatal_at(s->line, s->col, "cannot infer the element type of the list");
        fatal_at(s->line, s->col, "cannot assign to this list element");
      }
      if (tt == TY_OBJECT || is_list_type(tt))
        fatal_at(s->line, s->col,
                 "list elements must be INTEGER, DECIMAL, TEXT or YESNO, not %s",
                 tt == TY_OBJECT ? "an object" : type_name(tt));
      if (!compatible(tt, vt))
        fatal_at(s->u.set_index.value->line, s->u.set_index.value->col,
                 "list element expects %s but got %s", type_name(tt), type_name(vt));
      break;
    }
    case ST_SHOW:
      for (int i = 0; i < s->u.show.count; i++) infer_expr(c, s->u.show.items[i]);
      break;
    case ST_ASK: {
      Var *v = var_for_set(c, s->u.ask.name, s->line);
      s->u.ask.var = v;
      v->ask_target = true;
      infer_expr(c, s->u.ask.prompt);
      if (c->strict) {
        if (v->type == TY_UNKNOWN)
          fatal_at(s->line, s->col, "cannot infer the type of '%s'", v->name);
        if (v->type == TY_NOTHING)
          fatal_at(s->line, s->col, "cannot ASK into a NOTHING variable");
        if (is_list_type(v->type))
          fatal_at(s->line, s->col, "cannot ASK into a list");
        if (v->type == TY_OBJECT)
          fatal_at(s->line, s->col, "cannot ASK into an object");
        v->initialized = true;
      }
      break;
    }
    case ST_WHEN: {
      EzType t = infer_expr(c, s->u.when.cond);
      if (c->strict && t != TY_BOOL)
        fatal_at(s->u.when.cond->line, s->u.when.cond->col,
                 "WHEN needs a YESNO condition, not %s", type_name(t));
      Scope *parent = c->scope;
      c->scope = ensure_scope(&s->u.when.then_scope, parent);
      infer_body(c, s->u.when.body, s->u.when.body_count);
      c->scope = ensure_scope(&s->u.when.otherwise_scope, parent);
      infer_body(c, s->u.when.otherwise, s->u.when.otherwise_count);
      c->scope = parent;
      break;
    }
    case ST_REPEAT: {
      EzType t = infer_expr(c, s->u.repeat.count);
      if (c->strict && !is_num(t))
        fatal_at(s->u.repeat.count->line, s->u.repeat.count->col,
                 "REPEAT needs a number of times, not %s", type_name(t));
      Scope *parent = c->scope;
      c->scope = ensure_scope(&s->u.repeat.body_scope, parent);
      infer_body(c, s->u.repeat.body, s->u.repeat.body_count);
      c->scope = parent;
      break;
    }
    case ST_WHILE: {
      EzType t = infer_expr(c, s->u.whileloop.cond);
      if (c->strict && t != TY_BOOL)
        fatal_at(s->u.whileloop.cond->line, s->u.whileloop.cond->col,
                 "WHILE needs a YESNO condition, not %s", type_name(t));
      Scope *parent = c->scope;
      c->scope = ensure_scope(&s->u.whileloop.body_scope, parent);
      infer_body(c, s->u.whileloop.body, s->u.whileloop.body_count);
      c->scope = parent;
      break;
    }
    case ST_FOR: {
      EzType from = infer_expr(c, s->u.forloop.from);
      EzType to = infer_expr(c, s->u.forloop.to);
      if (c->strict) {
        if (!is_num(from))
          fatal_at(s->u.forloop.from->line, s->u.forloop.from->col,
                   "FOR needs a number, not %s", type_name(from));
        if (!is_num(to))
          fatal_at(s->u.forloop.to->line, s->u.forloop.to->col,
                   "FOR needs a number, not %s", type_name(to));
      }
      Scope *parent = c->scope;
      c->scope = ensure_scope(&s->u.forloop.body_scope, parent);
      if (!s->u.forloop.var) {
        Var *v = var_new(c->info, c->scope, s->u.forloop.name, s->line, s->src);
        v->type = TY_INT;
        s->u.forloop.var = v;
      }
      s->u.forloop.var->initialized = true;
      infer_body(c, s->u.forloop.body, s->u.forloop.body_count);
      c->scope = parent;
      break;
    }
    case ST_MAKE:
      /* Defined and checked separately; nested MAKE is rejected during collection. */
      break;
    case ST_GIVE: {
      EzType t = infer_expr(c, s->u.give.value);
      if (!c->strict) {
        if (c->func) {
          c->func->has_give = true;
          if (!c->func->ret_annotated && t != TY_UNKNOWN) {
            EzType j = join_type(c->func->ret, t);
            if (j != c->func->ret) {
              c->func->ret = j;
              c->changes++;
            }
          }
          if (t == TY_OBJECT && c->func->ret == TY_OBJECT && !c->func->ret_obj)
            c->func->ret_obj = s->u.give.value->obj;
        }
      } else {
        if (!c->func)
          fatal_at(s->line, s->col, "GIVE can only be used inside a function");
        c->func->has_give = true;
        EzType want = c->func->ret;
        if (want == TY_OBJECT && t == TY_OBJECT && c->func->ret_obj != s->u.give.value->obj)
          fatal_at(s->line, s->col, "function '%s' returns %s but GIVE has %s",
                   c->func->name, c->func->ret_obj ? c->func->ret_obj->name : "an object",
                   s->u.give.value->obj ? s->u.give.value->obj->name : "an object");
        if (!compatible(want, t)) {
          if (want == TY_NOTHING)
            fatal_at(s->line, s->col, "function '%s' returns NOTHING but GIVE has %s",
                     c->func->name, type_name(t));
          if (t == TY_NOTHING)
            fatal_at(s->line, s->col, "function '%s' returns %s but GIVE has NOTHING",
                     c->func->name, type_name(want));
          fatal_at(s->line, s->col, "function '%s' returns %s but GIVE has %s",
                   c->func->name, type_name(want), type_name(t));
        }
      }
      break;
    }
    case ST_DO:
      infer_expr(c, s->u.do_.expr);
      break;
    case ST_FORIN: {
      EzType lt = infer_expr(c, s->u.forin.list);
      if (c->strict) {
        if (!is_list_type(lt))
          fatal_at(s->u.forin.list->line, s->u.forin.list->col,
                   "FOR EACH ... IN needs a list, not %s", type_name(lt));
        if (lt == TY_LIST_UNKNOWN)
          fatal_at(s->u.forin.list->line, s->u.forin.list->col,
                   "cannot infer the element type of the list");
      }
      Scope *parent = c->scope;
      c->scope = ensure_scope(&s->u.forin.body_scope, parent);
      if (!s->u.forin.var) {
        Var *v = var_new(c->info, c->scope, s->u.forin.name, s->line, s->src);
        if (is_list_type(lt))
          v->type = list_elem_type(lt);
        else if (lt != TY_UNKNOWN)
          v->type = TY_INT; /* placeholder; the strict pass reports the real error */
        else
          v->type = TY_UNKNOWN;
        s->u.forin.var = v;
      } else if (s->u.forin.var->type == TY_UNKNOWN && is_list_type(lt)) {
        s->u.forin.var->type = list_elem_type(lt);
      }
      s->u.forin.var->initialized = true;
      infer_body(c, s->u.forin.body, s->u.forin.body_count);
      c->scope = parent;
      break;
    }
    case ST_ADD: {
      Var *v = scope_lookup(c->scope, s->u.add.name);
      if (!v) {
        if (c->strict) {
          const char *sug = suggest_var(c->scope, s->u.add.name);
          if (sug)
            fatal_at(s->line, s->col, "unknown variable '%s' (did you mean '%s'?)",
                     s->u.add.name, sug);
          fatal_at(s->line, s->col, "unknown variable '%s'", s->u.add.name);
        }
        break;
      }
      s->u.add.var = v;
      EzType vt = infer_expr(c, s->u.add.value);
      if (!c->strict) {
        if (vt != TY_UNKNOWN) {
          if (v->type == TY_UNKNOWN || v->type == TY_LIST_UNKNOWN ||
              (is_list_type(v->type) && list_elem_type(v->type) == TY_UNKNOWN))
            set_var_type(c, v, list_type_of(vt));
        }
      } else {
        if (!v->initialized)
          fatal_at(s->line, s->col, "variable '%s' is used before it is set", s->u.add.name);
        if (!is_list_type(v->type))
          fatal_at(s->line, s->col, "ADD needs a list, but '%s' is %s", s->u.add.name,
                   type_name(v->type));
        if (v->type == TY_LIST_UNKNOWN)
          fatal_at(s->line, s->col,
                   "cannot infer the element type of list '%s'; ADD a value or use a non-empty list",
                   s->u.add.name);
        if (!compatible(list_elem_type(v->type), vt))
          fatal_at(s->u.add.value->line, s->u.add.value->col,
                   "list '%s' holds %s but ADD has %s", s->u.add.name,
                   type_name(list_elem_type(v->type)), type_name(vt));
      }
      break;
    }
    case ST_CREATE:
      break;
    case ST_CREATE_TYPE:
      break;
    case ST_INSERT: {
      TableDef *td = table_find(c->info, s->u.insert.table);
      if (!td) {
        if (c->strict) {
          const char *sug = suggest_table(c->info, s->u.insert.table);
          if (sug)
            fatal_at(s->line, s->col, "unknown table '%s' (did you mean '%s'?)",
                     s->u.insert.table, sug);
          fatal_at(s->line, s->col, "unknown table '%s'", s->u.insert.table);
        }
        break;
      }
      s->u.insert.table_def = td;
      if (c->strict && s->u.insert.nvalues != td->ncols)
        fatal_at(s->line, s->col, "table '%s' has %d column%s but INSERT has %d value%s",
                 td->name, td->ncols, td->ncols == 1 ? "" : "s", s->u.insert.nvalues,
                 s->u.insert.nvalues == 1 ? "" : "s");
      int n = s->u.insert.nvalues < td->ncols ? s->u.insert.nvalues : td->ncols;
      for (int i = 0; i < n; i++) {
        EzType vt = infer_expr(c, s->u.insert.values[i]);
        if (c->strict && !compatible(td->col_types[i], vt))
          fatal_at(s->u.insert.values[i]->line, s->u.insert.values[i]->col,
                   "table '%s' column '%s' expects %s but got %s", td->name,
                   td->col_names[i], type_name(td->col_types[i]), type_name(vt));
      }
      for (int i = td->ncols; i < s->u.insert.nvalues; i++)
        infer_expr(c, s->u.insert.values[i]);
      break;
    }
    case ST_SELECT: {
      TableDef *td = table_find(c->info, s->u.select.table);
      if (!td) {
        if (c->strict) {
          const char *sug = suggest_table(c->info, s->u.select.table);
          if (sug)
            fatal_at(s->line, s->col, "unknown table '%s' (did you mean '%s'?)",
                     s->u.select.table, sug);
          fatal_at(s->line, s->col, "unknown table '%s'", s->u.select.table);
        }
        break;
      }
      s->u.select.table_def = td;

      if (s->u.select.star) {
        if (!s->u.select.col_indices) {
          s->u.select.ncols = td->ncols;
          s->u.select.col_indices = (int *)xmalloc(sizeof(int) * (size_t)td->ncols);
          for (int i = 0; i < td->ncols; i++) s->u.select.col_indices[i] = i;
        }
      } else if (!s->u.select.count_star) {
        if (!s->u.select.col_indices) {
          int nc = s->u.select.ncols ? s->u.select.ncols : 1;
          s->u.select.col_indices = (int *)xmalloc(sizeof(int) * (size_t)nc);
        }
        for (int i = 0; i < s->u.select.ncols; i++) {
          int idx = table_find_column(td, s->u.select.col_names[i]);
          if (idx < 0) {
            if (c->strict) {
              const char *sug = suggest_column(td, s->u.select.col_names[i]);
              if (sug)
                fatal_at(s->line, s->col,
                         "table '%s' has no column named '%s' (did you mean '%s'?)",
                         td->name, s->u.select.col_names[i], sug);
              fatal_at(s->line, s->col, "table '%s' has no column named '%s'", td->name,
                       s->u.select.col_names[i]);
            }
            idx = 0;
          }
          s->u.select.col_indices[i] = idx;
        }
      }

      if (s->u.select.where) {
        TableDef *prev = c->select_table;
        c->select_table = td;
        EzType wt = infer_expr(c, s->u.select.where);
        c->select_table = prev;
        if (c->strict && wt != TY_BOOL)
          fatal_at(s->u.select.where->line, s->u.select.where->col,
                   "WHERE needs a YESNO condition, not %s", type_name(wt));
      }

      if (s->u.select.has_order) {
        int idx = table_find_column(td, s->u.select.order_col);
        if (idx < 0) {
          if (c->strict) {
            const char *sug = suggest_column(td, s->u.select.order_col);
            if (sug)
              fatal_at(s->line, s->col,
                       "table '%s' has no column named '%s' (did you mean '%s'?)",
                       td->name, s->u.select.order_col, sug);
            fatal_at(s->line, s->col, "table '%s' has no column named '%s'", td->name,
                     s->u.select.order_col);
          }
          idx = 0;
        }
        s->u.select.order_index = idx;
      }

      if (s->u.select.limit) {
        EzType lt = infer_expr(c, s->u.select.limit);
        if (c->strict && !is_num(lt))
          fatal_at(s->u.select.limit->line, s->u.select.limit->col,
                   "LIMIT needs a number, not %s", type_name(lt));
      }
      break;
    }
    case ST_USE:
      fatal_at(s->line, s->col, "USE can only be used at the top level");
    case ST_MATCH: {
      EzType vt = infer_expr(c, s->u.match.value);
      if (c->strict && vt != TY_UNKNOWN && vt != TY_INT && vt != TY_DEC &&
          vt != TY_TEXT && vt != TY_BOOL && vt != TY_NOTHING)
        fatal_at(s->u.match.value->line, s->u.match.value->col,
                 "MATCH needs an INTEGER, DECIMAL, TEXT or YESNO value, not %s",
                 type_name(vt));
      Scope *parent = c->scope;
      int defaults = 0;
      for (int i = 0; i < s->u.match.arm_count; i++) {
        MatchArm *arm = &s->u.match.arms[i];
        if (arm->is_default) {
          defaults++;
          if (c->strict && i != s->u.match.arm_count - 1)
            fatal_at(s->line, s->col,
                     "the default MATCH arm (OTHERWISE or _) must be last");
          if (c->strict && defaults > 1)
            fatal_at(s->line, s->col, "MATCH can only have one default arm");
        } else {
          if (c->strict && !is_match_pattern(arm->pattern))
            fatal_at(arm->pattern->line, arm->pattern->col,
                     "MATCH patterns must be literals; use _ or OTHERWISE for the default arm");
          EzType pt = infer_expr(c, arm->pattern);
          if (c->strict && vt != TY_UNKNOWN && pt != TY_UNKNOWN &&
              !compatible(vt, pt) && !compatible(pt, vt))
            fatal_at(arm->pattern->line, arm->pattern->col,
                     "MATCH pattern has type %s but the matched value has type %s",
                     type_name(pt), type_name(vt));
        }
        c->scope = ensure_scope(&arm->scope, parent);
        infer_body(c, arm->body, arm->body_count);
        c->scope = parent;
      }
      break;
    }
    case ST_TRY: {
      Scope *parent = c->scope;
      c->scope = ensure_scope(&s->u.try_.body_scope, parent);
      infer_body(c, s->u.try_.body, s->u.try_.body_count);
      c->scope = parent;

      c->scope = ensure_scope(&s->u.try_.catch_scope, parent);
      if (!s->u.try_.catch_var) {
        Var *v = var_new(c->info, c->scope, s->u.try_.catch_name, s->line, s->src);
        v->type = TY_TEXT;
        s->u.try_.catch_var = v;
      }
      s->u.try_.catch_var->initialized = true;
      infer_body(c, s->u.try_.catch_body, s->u.try_.catch_count);
      c->scope = parent;
      break;
    }
  }
}

static void infer_body(Ctx *c, Stmt **body, int count) {
  for (int i = 0; i < count; i++) infer_stmt(c, body[i]);
}

/* ---------- collection ---------- */

static void scan_gives(FuncDef *f, Stmt *s) {
  src_activate(s->src);
  switch (s->kind) {
    case ST_GIVE:
      f->has_give = true;
      break;
    case ST_WHEN:
      for (int i = 0; i < s->u.when.body_count; i++) scan_gives(f, s->u.when.body[i]);
      for (int i = 0; i < s->u.when.otherwise_count; i++)
        scan_gives(f, s->u.when.otherwise[i]);
      break;
    case ST_REPEAT:
      for (int i = 0; i < s->u.repeat.body_count; i++) scan_gives(f, s->u.repeat.body[i]);
      break;
    case ST_WHILE:
      for (int i = 0; i < s->u.whileloop.body_count; i++)
        scan_gives(f, s->u.whileloop.body[i]);
      break;
    case ST_FOR:
      for (int i = 0; i < s->u.forloop.body_count; i++)
        scan_gives(f, s->u.forloop.body[i]);
      break;
    case ST_FORIN:
      for (int i = 0; i < s->u.forin.body_count; i++)
        scan_gives(f, s->u.forin.body[i]);
      break;
    case ST_MATCH:
      for (int i = 0; i < s->u.match.arm_count; i++)
        for (int j = 0; j < s->u.match.arms[i].body_count; j++)
          scan_gives(f, s->u.match.arms[i].body[j]);
      break;
    case ST_TRY:
      for (int i = 0; i < s->u.try_.body_count; i++) scan_gives(f, s->u.try_.body[i]);
      for (int i = 0; i < s->u.try_.catch_count; i++)
        scan_gives(f, s->u.try_.catch_body[i]);
      break;
    default:
      break;
  }
}

static void reject_nested_make(Stmt *s) {
  src_activate(s->src);
  switch (s->kind) {
    case ST_MAKE:
      fatal_at(s->line, s->col, "functions can only be defined at the top level");
    case ST_WHEN:
      for (int i = 0; i < s->u.when.body_count; i++) reject_nested_make(s->u.when.body[i]);
      for (int i = 0; i < s->u.when.otherwise_count; i++)
        reject_nested_make(s->u.when.otherwise[i]);
      break;
    case ST_REPEAT:
      for (int i = 0; i < s->u.repeat.body_count; i++) reject_nested_make(s->u.repeat.body[i]);
      break;
    case ST_WHILE:
      for (int i = 0; i < s->u.whileloop.body_count; i++)
        reject_nested_make(s->u.whileloop.body[i]);
      break;
    case ST_FOR:
      for (int i = 0; i < s->u.forloop.body_count; i++)
        reject_nested_make(s->u.forloop.body[i]);
      break;
    case ST_FORIN:
      for (int i = 0; i < s->u.forin.body_count; i++)
        reject_nested_make(s->u.forin.body[i]);
      break;
    case ST_MATCH:
      for (int i = 0; i < s->u.match.arm_count; i++)
        for (int j = 0; j < s->u.match.arms[i].body_count; j++)
          reject_nested_make(s->u.match.arms[i].body[j]);
      break;
    case ST_TRY:
      for (int i = 0; i < s->u.try_.body_count; i++) reject_nested_make(s->u.try_.body[i]);
      for (int i = 0; i < s->u.try_.catch_count; i++)
        reject_nested_make(s->u.try_.catch_body[i]);
      break;
    case ST_CREATE:
      fatal_at(s->line, s->col, "tables can only be defined at the top level");
    case ST_CREATE_TYPE:
      fatal_at(s->line, s->col, "types can only be defined at the top level");
    default:
      break;
  }
}

static void collect_types(Program *p, ProgramInfo *info) {
  for (int i = 0; i < p->count; i++) {
    Stmt *s = p->stmts[i];
    if (s->kind != ST_CREATE_TYPE) continue;
    TypeDef *td = s->u.create_type.type;
    src_activate(td->src);
    if (type_find(info, td->name))
      fatal_at(td->line, td->col, "type '%s' is already defined", td->name);
    for (int a = 0; a < td->nfields; a++)
      for (int b = a + 1; b < td->nfields; b++)
        if (strcmp(td->fields[a].name, td->fields[b].name) == 0)
          fatal_at(td->line, td->col, "duplicate field '%s' in type '%s'",
                   td->fields[a].name, td->name);
    td->cname = str_printf("O_%s", td->name);
    type_add(info, td);
  }
}

static void collect_functions(Program *p, ProgramInfo *info) {
  for (int i = 0; i < p->count; i++) {
    Stmt *s = p->stmts[i];
    if (s->kind == ST_CREATE || s->kind == ST_CREATE_TYPE) continue;
    if (s->kind != ST_MAKE) {
      reject_nested_make(s);
      continue;
    }
    FuncDef *f = s->u.make.func;
    src_activate(f->src);

    TypeDef *recv = NULL;
    if (f->recv_name) {
      recv = type_find(info, f->recv_name);
      if (!recv) {
        const char *sug = suggest_type(info, f->recv_name);
        if (sug)
          fatal_at(f->line, f->col,
                   "unknown type '%s' for method '%s.%s' (did you mean '%s'?)",
                   f->recv_name, f->recv_name, f->name, sug);
        fatal_at(f->line, f->col, "unknown type '%s' for method '%s.%s'", f->recv_name,
                 f->recv_name, f->name);
      }
      f->recv = recv;
      if (method_find(info, recv, f->name))
        fatal_at(f->line, f->col, "method '%s.%s' is already defined", recv->name, f->name);
    } else {
      if (func_find(info, f->name))
        fatal_at(f->line, f->col, "function '%s' is already defined", f->name);
      if (type_find(info, f->name))
        fatal_at(f->line, f->col, "function '%s' conflicts with a type of the same name",
                 f->name);
    }

    f->id = info->func_count;
    if (f->recv_name)
      f->cname = str_printf("m_%s_%s_%d", f->recv_name, f->name, f->id);
    else
      f->cname = str_printf("f_%s", f->name);
    f->scope = scope_new(NULL);
    func_add(info, f);

    f->params = (Var **)xmalloc(sizeof(Var *) * (size_t)(f->nparams ? f->nparams : 1));
    f->param_objs =
        (TypeDef **)xmalloc(sizeof(TypeDef *) * (size_t)(f->nparams ? f->nparams : 1));
    memset(f->param_objs, 0, sizeof(TypeDef *) * (size_t)(f->nparams ? f->nparams : 1));
    for (int j = 0; j < f->nparams; j++) {
      if (scope_find_local(f->scope, f->param_names[j]))
        fatal_at(f->line, f->col, "duplicate parameter '%s' in function '%s'",
                 f->param_names[j], f->name);
      if (f->param_obj_names[j]) {
        TypeDef *ptd = type_find(info, f->param_obj_names[j]);
        if (!ptd) {
          const char *sug = suggest_type(info, f->param_obj_names[j]);
          if (sug)
            fatal_at(f->line, f->col,
                     "unknown type '%s' for parameter '%s' (did you mean '%s'?)",
                     f->param_obj_names[j], f->param_names[j], sug);
          fatal_at(f->line, f->col, "unknown type '%s' for parameter '%s'",
                   f->param_obj_names[j], f->param_names[j]);
        }
        f->param_objs[j] = ptd;
      }
      Var *v = var_new(info, f->scope, f->param_names[j], f->line, f->src);
      v->is_param = true;
      v->initialized = true;
      v->type = f->param_annotated[j] ? f->param_types[j] : TY_UNKNOWN;
      v->obj = f->param_objs[j];
      f->params[j] = v;
    }

    if (f->ret_obj_name) {
      f->ret_obj = type_find(info, f->ret_obj_name);
      if (!f->ret_obj) {
        const char *sug = suggest_type(info, f->ret_obj_name);
        if (sug)
          fatal_at(f->line, f->col, "unknown return type '%s' (did you mean '%s'?)",
                   f->ret_obj_name, sug);
        fatal_at(f->line, f->col, "unknown return type '%s'", f->ret_obj_name);
      }
    }

    if (f->recv) {
      Var *self = var_new(info, f->scope, "SELF", f->line, f->src);
      self->is_param = true;
      self->initialized = true;
      self->type = TY_OBJECT;
      self->obj = f->recv;
      free(self->cname);
      self->cname = xstrdup("self");
      f->self_var = self;
    }

    for (int j = 0; j < f->body_count; j++) reject_nested_make(f->body[j]);
    for (int j = 0; j < f->body_count; j++) scan_gives(f, f->body[j]);
  }
}

static void collect_tables(Program *p, ProgramInfo *info) {
  for (int i = 0; i < p->count; i++) {
    Stmt *s = p->stmts[i];
    if (s->kind != ST_CREATE) continue;
    TableDef *td = s->u.create.table;
    src_activate(td->src);
    if (table_find(info, td->name))
      fatal_at(td->line, td->col, "table '%s' is already defined", td->name);
    for (int a = 0; a < td->ncols; a++)
      for (int b = a + 1; b < td->ncols; b++)
        if (strcmp(td->col_names[a], td->col_names[b]) == 0)
          fatal_at(td->line, td->col, "duplicate column '%s' in table '%s'",
                   td->col_names[a], td->name);
    td->cname = str_printf("t_%s", td->name);
    table_add(info, td);
  }
}

/* ---------- finalization ---------- */

static void finalize(ProgramInfo *info) {
  for (int i = 0; i < info->func_count; i++) {
    FuncDef *f = info->funcs[i];
    src_activate(f->src);
    for (int j = 0; j < f->nparams; j++) {
      if (f->param_types[j] == TY_UNKNOWN && f->params[j]->type != TY_UNKNOWN)
        f->param_types[j] = f->params[j]->type;
      if (f->param_types[j] == TY_UNKNOWN || f->param_types[j] == TY_LIST_UNKNOWN)
        fatal_at(f->line, f->col,
                 "cannot infer the type of parameter '%s' in function '%s'; "
                 "add a type, for example '%s INTEGER'",
                 f->param_names[j], f->name, f->param_names[j]);
      if (f->param_types[j] == TY_OBJECT && !f->param_objs[j])
        fatal_at(f->line, f->col,
                 "cannot infer the object type of parameter '%s' in function '%s'; "
                 "add a type, for example '%s <type>'",
                 f->param_names[j], f->name, f->param_names[j]);
    }
    if (f->ret == TY_UNKNOWN || f->ret == TY_LIST_UNKNOWN) {
      if (f->has_give)
        fatal_at(f->line, f->col,
                 "cannot infer the return type of function '%s'; add 'AS <type>'",
                 f->name);
      f->ret = TY_NOTHING;
    }
    if (f->ret == TY_OBJECT && !f->ret_obj)
      fatal_at(f->line, f->col,
               "cannot infer the object return type of function '%s'; add 'AS <type>'",
               f->name);
  }

  for (int i = 0; i < info->var_count; i++) {
    Var *v = info->all_vars[i];
    src_activate(v->src);
    if (v->type == TY_OBJECT && !v->obj)
      fatal_at(v->line, 1, "cannot infer the object type of '%s'", v->name);
    if (v->type == TY_LIST_UNKNOWN) {
      fatal_at(v->line, 1,
               "cannot infer the element type of list '%s'; ADD a value or use a non-empty list",
               v->name);
    }
    if (v->type != TY_UNKNOWN) continue;
    if (v->ask_target) {
      v->type = TY_TEXT;
      continue;
    }
    if (v->is_param) continue; /* reported above */
    fatal_at(v->line, 1,
             "cannot infer the type of '%s'; set it first, for example SET %s TO 0;",
             v->name, v->name);
  }
}

/* ---------- entry point ---------- */

void check_program(Program *p, ProgramInfo *info) {
  memset(info, 0, sizeof(*info));
  info->global_scope = scope_new(NULL);

  collect_types(p, info);
  collect_functions(p, info);
  collect_tables(p, info);

  Ctx c;
  memset(&c, 0, sizeof(c));
  c.info = info;
  c.strict = false;

  for (int iter = 0; iter < 1000; iter++) {
    c.changes = 0;
    seed_known_types(&c);
    int before_vars = info->var_count;
    for (int i = 0; i < info->func_count; i++) {
      c.func = info->funcs[i];
      c.scope = c.func->scope;
      infer_body(&c, c.func->body, c.func->body_count);
    }
    c.func = NULL;
    c.scope = info->global_scope;
    infer_body(&c, p->stmts, p->count);
    if (info->var_count != before_vars) c.changes++;
    if (c.changes == 0) break;
  }

  finalize(info);

  c.strict = true;
  for (int i = 0; i < info->func_count; i++) {
    for (int j = 0; j < info->var_count; j++) info->all_vars[j]->initialized = false;
    FuncDef *f = info->funcs[i];
    for (int j = 0; j < f->nparams; j++) f->params[j]->initialized = true;
    if (f->self_var) f->self_var->initialized = true;
    c.func = f;
    c.scope = f->scope;
    infer_body(&c, f->body, f->body_count);
  }

  for (int j = 0; j < info->var_count; j++) info->all_vars[j]->initialized = false;
  c.func = NULL;
  c.scope = info->global_scope;
  infer_body(&c, p->stmts, p->count);
}
