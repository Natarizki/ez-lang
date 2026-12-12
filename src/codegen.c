#include "ez.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
  char *data;
  size_t len;
} Lit;

typedef struct {
  Program *p;
  ProgramInfo *info;
  const char *file;
  char *esc_file;
  Lit *lits;
  int lit_count;
  int lit_cap;
  FuncDef *cur_func;
  const char *sel_table_var;
  const char *sel_row_var;
  int temp_id;
  int try_depth;
  bool locals_volatile;
} Cg;

/* ---------- literals ---------- */

static int lit_add(Cg *cg, const char *data, size_t len) {
  for (int i = 0; i < cg->lit_count; i++) {
    if (cg->lits[i].len == len && (len == 0 || memcmp(cg->lits[i].data, data, len) == 0))
      return i;
  }
  if (cg->lit_count == cg->lit_cap) {
    cg->lit_cap = cg->lit_cap ? cg->lit_cap * 2 : 16;
    cg->lits = (Lit *)xrealloc(cg->lits, sizeof(Lit) * (size_t)cg->lit_cap);
  }
  int i = cg->lit_count++;
  cg->lits[i].data = (char *)xmalloc(len ? len : 1);
  memcpy(cg->lits[i].data, data, len);
  cg->lits[i].len = len;
  return i;
}

static void c_escape(Buf *b, const char *s, size_t len) {
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    switch (c) {
      case '"': buf_add(b, "\\\""); break;
      case '\\': buf_add(b, "\\\\"); break;
      case '?': buf_add(b, "\\?"); break;
      case '\n': buf_add(b, "\\n"); break;
      case '\t': buf_add(b, "\\t"); break;
      case '\r': buf_add(b, "\\r"); break;
      default:
        if (c >= 32 && c < 127) {
          buf_addn(b, (const char *)&c, 1);
        } else {
          char tmp[8];
          snprintf(tmp, sizeof tmp, "\\%03o", c);
          buf_add(b, tmp);
        }
    }
  }
}

/* ---------- C types ---------- */

static const char *c_type(EzType t) {
  switch (t) {
    case TY_INT: return "int64_t";
    case TY_DEC: return "double";
    case TY_TEXT: return "EzStr *";
    case TY_BOOL: return "bool";
    case TY_NOTHING: return "EzValue";
    case TY_LIST_INT:
    case TY_LIST_DEC:
    case TY_LIST_TEXT:
    case TY_LIST_BOOL:
    case TY_LIST_NOTHING:
    case TY_LIST_UNKNOWN:
      return "EzList *";
    case TY_OBJECT:
      return "void *";
    case TY_UNKNOWN:
    default: return "void";
  }
}

static const char *zero_value(EzType t) {
  switch (t) {
    case TY_INT: return "0";
    case TY_DEC: return "0.0";
    case TY_TEXT: return "NULL";
    case TY_BOOL: return "false";
    case TY_NOTHING: return "ez_nothing()";
    case TY_LIST_INT:
    case TY_LIST_DEC:
    case TY_LIST_TEXT:
    case TY_LIST_BOOL:
    case TY_LIST_NOTHING:
    case TY_LIST_UNKNOWN:
      return "ez_list_new()";
    case TY_OBJECT:
      return "NULL";
    case TY_UNKNOWN:
    default: return "0";
  }
}

static const char *default_value(EzType t) {
  switch (t) {
    case TY_INT: return "0";
    case TY_DEC: return "0.0";
    case TY_TEXT: return "ez_str_new(\"\")";
    case TY_BOOL: return "false";
    case TY_NOTHING: return "ez_nothing()";
    case TY_LIST_INT:
    case TY_LIST_DEC:
    case TY_LIST_TEXT:
    case TY_LIST_BOOL:
    case TY_LIST_NOTHING:
    case TY_LIST_UNKNOWN:
      return "ez_list_new()";
    case TY_OBJECT:
      return "NULL";
    case TY_UNKNOWN:
    default: return "0";
  }
}

static Scope *scope_root(Scope *s) {
  while (s && s->parent) s = s->parent;
  return s;
}

/* ---------- expressions ---------- */

static void gen_expr(Cg *cg, Expr *e, Buf *b);
static void gen_as(Cg *cg, Expr *e, EzType want, Buf *b);
static void gen_boxed_as(Cg *cg, Expr *e, EzType want, Buf *b);

static void gen_boxed(Cg *cg, Expr *e, Buf *b) {
  gen_boxed_as(cg, e, e->type, b);
}

static void gen_as(Cg *cg, Expr *e, EzType want, Buf *b) {
  if (e->type == want) {
    gen_expr(cg, e, b);
    return;
  }
  if (is_list_type(want) && is_list_type(e->type)) {
    gen_expr(cg, e, b);
    return;
  }
  if (want == TY_DEC && e->type == TY_INT) {
    buf_add(b, "((double)(");
    gen_expr(cg, e, b);
    buf_add(b, "))");
    return;
  }
  if (want == TY_NOTHING) {
    if (e->type != TY_NOTHING)
      fatal_at(e->line, e->col, "internal error: cannot convert %s to NOTHING",
               type_name(e->type));
    buf_add(b, "(");
    gen_expr(cg, e, b);
    buf_add(b, ", ez_nothing())");
    return;
  }
  if (want == TY_INT) {
    buf_add(b, "ez_to_int(");
    gen_boxed(cg, e, b);
    buf_add(b, ")");
  } else if (want == TY_DEC) {
    buf_add(b, "ez_to_dec(");
    gen_boxed(cg, e, b);
    buf_add(b, ")");
  } else if (want == TY_TEXT) {
    buf_add(b, "ez_to_text(");
    gen_boxed(cg, e, b);
    buf_add(b, ")");
  } else if (want == TY_BOOL) {
    buf_add(b, "ez_to_bool(");
    gen_boxed(cg, e, b);
    buf_add(b, ")");
  } else {
    fatal_at(e->line, e->col, "internal error: cannot convert to %s", type_name(want));
  }
}

static void gen_boxed_as(Cg *cg, Expr *e, EzType want, Buf *b) {
  switch (want) {
    case TY_INT:
      buf_add(b, "ez_val_int(");
      gen_as(cg, e, TY_INT, b);
      buf_add(b, ")");
      break;
    case TY_DEC:
      buf_add(b, "ez_val_dec(");
      gen_as(cg, e, TY_DEC, b);
      buf_add(b, ")");
      break;
    case TY_TEXT:
      buf_add(b, "ez_val_text(");
      gen_as(cg, e, TY_TEXT, b);
      buf_add(b, ")");
      break;
    case TY_BOOL:
      buf_add(b, "ez_val_bool(");
      gen_as(cg, e, TY_BOOL, b);
      buf_add(b, ")");
      break;
    case TY_NOTHING:
      gen_as(cg, e, TY_NOTHING, b);
      break;
    case TY_LIST_INT:
    case TY_LIST_DEC:
    case TY_LIST_TEXT:
    case TY_LIST_BOOL:
    case TY_LIST_NOTHING:
    case TY_LIST_UNKNOWN:
      buf_add(b, "ez_val_list(");
      gen_as(cg, e, want, b);
      buf_add(b, ")");
      break;
    default:
      fatal_at(e->line, e->col, "internal error: cannot box %s", type_name(want));
  }
}

static void gen_int_bin(Cg *cg, const char *op, Expr *a, Expr *c, Buf *b) {
  buf_add(b, "(int64_t)((uint64_t)(");
  gen_expr(cg, a, b);
  buf_addf(b, ") %s (uint64_t)(", op);
  gen_expr(cg, c, b);
  buf_add(b, "))");
}

static void gen_dec_bin(Cg *cg, const char *op, Expr *a, Expr *c, Buf *b) {
  buf_add(b, "((");
  gen_as(cg, a, TY_DEC, b);
  buf_addf(b, ") %s (", op);
  gen_as(cg, c, TY_DEC, b);
  buf_add(b, "))");
}

static void gen_cmp(Cg *cg, Expr *e, Buf *b) {
  TokenKind op = e->u.binary.op;
  Expr *a = e->u.binary.a;
  Expr *c = e->u.binary.b;
  const char *sym = "==";
  switch (op) {
    case TK_EQ: sym = "=="; break;
    case TK_NE: sym = "!="; break;
    case TK_LT: sym = "<"; break;
    case TK_LE: sym = "<="; break;
    case TK_GT: sym = ">"; break;
    case TK_GE: sym = ">="; break;
    default: break;
  }

  if (a->type == TY_TEXT) {
    if (op == TK_EQ) {
      buf_add(b, "ez_str_eq(");
      gen_expr(cg, a, b);
      buf_add(b, ", ");
      gen_expr(cg, c, b);
      buf_add(b, ")");
    } else if (op == TK_NE) {
      buf_add(b, "(!ez_str_eq(");
      gen_expr(cg, a, b);
      buf_add(b, ", ");
      gen_expr(cg, c, b);
      buf_add(b, "))");
    } else {
      buf_add(b, "ez_str_cmp(");
      gen_expr(cg, a, b);
      buf_add(b, ", ");
      gen_expr(cg, c, b);
      buf_addf(b, ") %s 0", sym);
    }
  } else if (a->type == TY_BOOL) {
    buf_add(b, "(");
    gen_expr(cg, a, b);
    buf_addf(b, ") %s (", sym);
    gen_expr(cg, c, b);
    buf_add(b, ")");
  } else if (a->type == TY_NOTHING) {
    buf_add(b, "((");
    gen_expr(cg, a, b);
    buf_add(b, ", ");
    gen_expr(cg, c, b);
    buf_add(b, op == TK_EQ ? ", true))" : ", false))");
  } else {
    if (a->type == TY_DEC || c->type == TY_DEC) {
      buf_add(b, "(");
      gen_as(cg, a, TY_DEC, b);
      buf_addf(b, ") %s (", sym);
      gen_as(cg, c, TY_DEC, b);
      buf_add(b, ")");
    } else {
      buf_add(b, "(");
      gen_expr(cg, a, b);
      buf_addf(b, ") %s (", sym);
      gen_expr(cg, c, b);
      buf_add(b, ")");
    }
  }
}

static void gen_builtin(Cg *cg, Expr *e, Buf *b) {
  Builtin bi = (Builtin)e->u.call.builtin;
#define BIARG(i) (e->u.call.args[i])
  switch (bi) {
    case BI_LEN:
      buf_add(b, "ez_str_len(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_LENANY:
      if (is_list_type(BIARG(0)->type)) {
        buf_add(b, "ez_list_len(");
        gen_expr(cg, BIARG(0), b);
        buf_add(b, ")");
      } else {
        buf_add(b, "ez_str_len(");
        gen_as(cg, BIARG(0), TY_TEXT, b);
        buf_add(b, ")");
      }
      break;
    case BI_RANGE:
      buf_add(b, "ez_list_range(");
      if (e->u.call.argc == 1) {
        buf_add(b, "0, ");
        gen_as(cg, BIARG(0), TY_INT, b);
      } else {
        gen_as(cg, BIARG(0), TY_INT, b);
        buf_add(b, ", ");
        gen_as(cg, BIARG(1), TY_INT, b);
      }
      buf_add(b, ", false)");
      break;
    case BI_APPEND: {
      EzType lt = BIARG(0)->type;
      buf_add(b, "ez_list_append(");
      gen_as(cg, BIARG(0), lt, b);
      buf_add(b, ", ");
      gen_boxed_as(cg, BIARG(1), list_elem_type(lt), b);
      buf_add(b, ")");
      break;
    }
    case BI_UPPER:
      buf_add(b, "ez_str_upper(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_LOWER:
      buf_add(b, "ez_str_lower(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_TRIM:
      buf_add(b, "ez_str_trim(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_SUBSTR:
      buf_add(b, "ez_str_substr(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_INT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(2), TY_INT, b);
      buf_add(b, ")");
      break;
    case BI_CONTAINS:
      buf_add(b, "ez_str_contains(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_REPLACE:
      buf_add(b, "ez_str_replace(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(2), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_ABS:
      buf_add(b, e->type == TY_DEC ? "ez_abs_dec(" : "ez_abs_int(");
      gen_as(cg, BIARG(0), e->type, b);
      buf_add(b, ")");
      break;
    case BI_SQRT:
      buf_add(b, "sqrt(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_POW:
      buf_add(b, "pow(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_FLOOR:
      buf_add(b, "(int64_t)floor(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_CEIL:
      buf_add(b, "(int64_t)ceil(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_ROUND:
      buf_add(b, "(int64_t)llround(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_SIN:
      buf_add(b, "sin(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_COS:
      buf_add(b, "cos(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_TAN:
      buf_add(b, "tan(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_ASIN:
      buf_add(b, "asin(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_ACOS:
      buf_add(b, "acos(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_ATAN:
      buf_add(b, "atan(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_ATAN2:
      buf_add(b, "atan2(");
      gen_as(cg, BIARG(0), TY_DEC, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_DEC, b);
      buf_add(b, ")");
      break;
    case BI_PI:
      buf_add(b, "3.14159265358979323846");
      break;
    case BI_RANDOM:
      buf_add(b, "ez_random_dec()");
      break;
    case BI_RANDOM_INT:
      buf_add(b, "ez_random_int(");
      gen_as(cg, BIARG(0), TY_INT, b);
      buf_add(b, ")");
      break;
    case BI_WRITE_BYTES:
      buf_add(b, "ez_write_bytes(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(2), TY_LIST_INT, b);
      buf_add(b, ")");
      break;
    case BI_MIN:
    case BI_MAX: {
      const char *fn;
      if (e->type == TY_DEC)
        fn = bi == BI_MIN ? "ez_min_dec" : "ez_max_dec";
      else
        fn = bi == BI_MIN ? "ez_min_int" : "ez_max_int";
      buf_addf(b, "%s(", fn);
      gen_as(cg, BIARG(0), e->type, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), e->type, b);
      buf_add(b, ")");
      break;
    }
    case BI_READ_FILE:
      buf_add(b, "ez_read_file(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ")");
      break;
    case BI_WRITE_FILE:
      buf_add(b, "(ez_write_file(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_TEXT, b);
      buf_add(b, "), ez_nothing())");
      break;
    case BI_APPEND_FILE:
      buf_add(b, "(ez_append_file(");
      gen_as(cg, BIARG(0), TY_TEXT, b);
      buf_add(b, ", ");
      gen_as(cg, BIARG(1), TY_TEXT, b);
      buf_add(b, "), ez_nothing())");
      break;
    case BI_NONE:
    default:
      fatal_at(e->line, e->col, "internal error: unknown builtin");
  }
#undef BIARG
}

static void gen_call(Cg *cg, Expr *e, Buf *b) {
  if (e->u.call.ctor) {
    TypeDef *td = e->u.call.ctor;
    buf_addf(b, "o_%s_new(", td->name);
    for (int i = 0; i < e->u.call.argc; i++) {
      if (i) buf_add(b, ", ");
      gen_as(cg, e->u.call.args[i], td->fields[i].type, b);
    }
    buf_add(b, ")");
    return;
  }
  if (e->u.call.builtin != BI_NONE) {
    gen_builtin(cg, e, b);
    return;
  }
  FuncDef *f = e->u.call.func;
  buf_addf(b, "%s(", f->cname);
  for (int i = 0; i < e->u.call.argc; i++) {
    if (i) buf_add(b, ", ");
    gen_as(cg, e->u.call.args[i], f->param_types[i], b);
  }
  buf_add(b, ")");
}

static void gen_column(Cg *cg, Expr *e, Buf *b) {
  if (!cg->sel_table_var || !cg->sel_row_var)
    fatal_at(e->line, e->col, "internal error: column reference outside a query");
  const char *fn;
  switch (e->type) {
    case TY_INT: fn = "ez_to_int"; break;
    case TY_DEC: fn = "ez_to_dec"; break;
    case TY_TEXT: fn = "ez_to_text"; break;
    case TY_BOOL: fn = "ez_to_bool"; break;
    default:
      fatal_at(e->line, e->col, "internal error: unsupported column type %s",
               type_name(e->type));
  }
  buf_addf(b, "%s(ez_table_get(%s, %s, %d))", fn, cg->sel_table_var, cg->sel_row_var,
           e->col_index);
}

static void gen_expr(Cg *cg, Expr *e, Buf *b) {
  switch (e->kind) {
    case EX_INT:
      buf_addf(b, "INT64_C(%lld)", (long long)e->u.ival);
      break;
    case EX_DEC: {
      char tmp[64];
      snprintf(tmp, sizeof tmp, "%.17g", e->u.dval);
      if (!strchr(tmp, '.') && !strchr(tmp, 'e') && !strchr(tmp, 'E') &&
          !strchr(tmp, 'n') && !strchr(tmp, 'i'))
        strncat(tmp, ".0", sizeof(tmp) - strlen(tmp) - 1);
      buf_add(b, tmp);
      break;
    }
    case EX_STR: {
      int i = lit_add(cg, e->u.str.data, e->u.str.len);
      buf_addf(b, "ez_lit_%d", i);
      break;
    }
    case EX_BOOL:
      buf_add(b, e->u.bval ? "true" : "false");
      break;
    case EX_NOTHING:
      buf_add(b, "ez_nothing()");
      break;
    case EX_ARGS:
      buf_add(b, "ez_args");
      break;
    case EX_FIELD: {
      FieldDef *fd = e->u.field.field;
      TypeDef *td = e->u.field.recv->obj;
      if (!fd || !td)
        fatal_at(e->line, e->col, "internal error: unresolved field access");
      buf_addf(b, "((%s *)ez_obj_check(", td->cname);
      gen_expr(cg, e->u.field.recv, b);
      buf_addf(b, "))->f%d", fd->index);
      break;
    }
    case EX_METHOD: {
      FuncDef *m = e->u.method.func;
      if (!m) fatal_at(e->line, e->col, "internal error: unresolved method call");
      buf_addf(b, "%s((void *)ez_obj_check(", m->cname);
      gen_expr(cg, e->u.method.recv, b);
      buf_add(b, ")");
      for (int i = 0; i < e->u.method.argc; i++) {
        buf_add(b, ", ");
        gen_as(cg, e->u.method.args[i], m->param_types[i], b);
      }
      buf_add(b, ")");
      break;
    }
    case EX_NAME:
      if (e->is_column) {
        gen_column(cg, e, b);
        break;
      }
      if (!e->var) fatal_at(e->line, e->col, "internal error: unresolved variable '%s'",
                            e->u.name);
      buf_add(b, e->var->cname);
      break;
    case EX_UNARY: {
      TokenKind op = e->u.unary.op;
      if (op == TK_NOT) {
        buf_add(b, "(!(");
        gen_expr(cg, e->u.unary.a, b);
        buf_add(b, "))");
      } else if (e->type == TY_INT) {
        buf_add(b, "(int64_t)(0ull - (uint64_t)(");
        gen_expr(cg, e->u.unary.a, b);
        buf_add(b, "))");
      } else {
        buf_add(b, "(-(");
        gen_expr(cg, e->u.unary.a, b);
        buf_add(b, "))");
      }
      break;
    }
    case EX_BINARY: {
      TokenKind op = e->u.binary.op;
      Expr *a = e->u.binary.a;
      Expr *c = e->u.binary.b;
      if (op == TK_AND || op == TK_OR) {
        buf_add(b, "((");
        gen_expr(cg, a, b);
        buf_addf(b, ") %s (", op == TK_AND ? "&&" : "||");
        gen_expr(cg, c, b);
        buf_add(b, "))");
      } else if (op == TK_PLUS && e->type == TY_TEXT) {
        buf_add(b, "ez_str_concat(");
        gen_as(cg, a, TY_TEXT, b);
        buf_add(b, ", ");
        gen_as(cg, c, TY_TEXT, b);
        buf_add(b, ")");
      } else if (op == TK_PLUS || op == TK_MINUS || op == TK_STAR) {
        const char *sym = op == TK_PLUS ? "+" : op == TK_MINUS ? "-" : "*";
        if (e->type == TY_INT) gen_int_bin(cg, sym, a, c, b);
        else gen_dec_bin(cg, sym, a, c, b);
      } else if (op == TK_SLASH) {
        buf_add(b, "ez_div_dec(");
        gen_as(cg, a, TY_DEC, b);
        buf_add(b, ", ");
        gen_as(cg, c, TY_DEC, b);
        buf_add(b, ")");
      } else if (op == TK_DIV) {
        buf_add(b, "ez_div_int(");
        gen_as(cg, a, TY_INT, b);
        buf_add(b, ", ");
        gen_as(cg, c, TY_INT, b);
        buf_add(b, ")");
      } else if (op == TK_MOD || op == TK_PERCENT) {
        buf_add(b, "ez_mod_int(");
        gen_as(cg, a, TY_INT, b);
        buf_add(b, ", ");
        gen_as(cg, c, TY_INT, b);
        buf_add(b, ")");
      } else {
        gen_cmp(cg, e, b);
      }
      break;
    }
    case EX_CAST:
      gen_as(cg, e->u.cast.a, e->u.cast.to, b);
      break;
    case EX_CALL:
      gen_call(cg, e, b);
      break;
    case EX_LIST: {
      if (e->u.list.count == 0) {
        buf_add(b, "ez_list_from(0, NULL)");
        break;
      }
      EzType elem = list_elem_type(e->type);
      if (elem == TY_UNKNOWN)
        fatal_at(e->line, e->col, "internal error: list element type is unknown");
      buf_addf(b, "ez_list_from(%d, (EzValue[]){", e->u.list.count);
      for (int i = 0; i < e->u.list.count; i++) {
        if (i) buf_add(b, ", ");
        gen_boxed_as(cg, e->u.list.items[i], elem, b);
      }
      buf_add(b, "})");
      break;
    }
    case EX_INDEX: {
      EzType elem = list_elem_type(e->u.index.a->type);
      if (elem == TY_NOTHING) {
        buf_add(b, "(ez_list_get(");
        gen_expr(cg, e->u.index.a, b);
        buf_add(b, ", (int64_t)(");
        gen_as(cg, e->u.index.index, TY_INT, b);
        buf_add(b, ")), ez_nothing())");
        break;
      }
      const char *fn;
      switch (elem) {
        case TY_INT: fn = "ez_to_int"; break;
        case TY_DEC: fn = "ez_to_dec"; break;
        case TY_TEXT: fn = "ez_to_text"; break;
        case TY_BOOL: fn = "ez_to_bool"; break;
        default:
          fatal_at(e->line, e->col, "internal error: cannot index %s", type_name(elem));
      }
      buf_addf(b, "%s(ez_list_get(", fn);
      gen_expr(cg, e->u.index.a, b);
      buf_add(b, ", (int64_t)(");
      gen_as(cg, e->u.index.index, TY_INT, b);
      buf_add(b, ")))");
      break;
    }
    case EX_TERNARY:
      buf_add(b, "((");
      gen_expr(cg, e->u.ternary.cond, b);
      buf_add(b, ") ? (");
      gen_as(cg, e->u.ternary.a, e->type, b);
      buf_add(b, ") : (");
      gen_as(cg, e->u.ternary.b, e->type, b);
      buf_add(b, "))");
      break;
    case EX_RANGE:
      buf_add(b, "ez_list_range(");
      gen_as(cg, e->u.range.a, TY_INT, b);
      buf_add(b, ", ");
      gen_as(cg, e->u.range.b, TY_INT, b);
      buf_addf(b, ", %s)", e->u.range.inclusive ? "true" : "false");
      break;
    case EX_COUNT:
      buf_add(b, "ez_list_len(");
      gen_expr(cg, e->u.count.a, b);
      buf_add(b, ")");
      break;
  }
}

/* ---------- autofree ownership ---------- */

static bool is_heap_type(EzType t) {
  return t == TY_TEXT || is_list_type(t) || t == TY_OBJECT;
}

/* True when evaluating `e` for a slot of type `target` yields a fresh owned
 * reference in the temp (concat, list/object literals, TEXT-producing
 * builtins, conversions to TEXT, and user calls, which by convention return
 * an owned reference). Names, fields, elements, literals and ARGS are
 * borrowed aliases. */
static bool expr_owned_temp(Expr *e, EzType target) {
  if (!e) return false;
  if (target == TY_TEXT && e->type != TY_TEXT) return true;
  switch (e->kind) {
    case EX_LIST:
      return true;
    case EX_BINARY:
      return e->u.binary.op == TK_PLUS && e->type == TY_TEXT;
    case EX_CAST:
      if (e->u.cast.to == TY_TEXT && e->u.cast.a->type != TY_TEXT) return true;
      return expr_owned_temp(e->u.cast.a, target);
    case EX_CALL:
      if (e->u.call.ctor) return true;
      switch (e->u.call.builtin) {
        case BI_UPPER:
        case BI_LOWER:
        case BI_TRIM:
        case BI_SUBSTR:
        case BI_REPLACE:
        case BI_READ_FILE:
          return true;
        case BI_NONE:
          return true;
        default:
          return false;
      }
    case EX_METHOD:
      return true;
    case EX_RANGE:
      return true;
    case EX_TERNARY:
      return expr_owned_temp(e->u.ternary.a, target) &&
             expr_owned_temp(e->u.ternary.b, target);
    default:
      return false;
  }
}

static void gen_retain_ref(Buf *b, EzType t, TypeDef *obj, const char *expr) {
  if (t == TY_TEXT) {
    buf_addf(b, "ez_str_retain(%s)", expr);
  } else if (is_list_type(t)) {
    buf_addf(b, "ez_list_retain(%s)", expr);
  } else if (t == TY_OBJECT && obj) {
    buf_addf(b, "o_%s_retain(%s)", obj->name, expr);
  } else {
    buf_add(b, expr);
  }
}

static void gen_release_call(Buf *b, EzType t, TypeDef *obj, const char *expr) {
  if (t == TY_TEXT) {
    buf_addf(b, "ez_str_release(%s)", expr);
  } else if (is_list_type(t)) {
    buf_addf(b, "ez_list_release(%s)", expr);
  } else if (t == TY_OBJECT && obj) {
    buf_addf(b, "o_%s_release(%s)", obj->name, expr);
  } else {
    buf_addf(b, "(void)(%s)", expr);
  }
}

/* Release a variable slot's owned reference and reset it to NULL. The slot
 * either goes out of scope or is about to be reassigned; the checker already
 * rejects reads before assignment in a fresh iteration/scope. */
static void gen_release_var(Buf *out, Var *v, const char *guard) {
  if (!is_heap_type(v->type)) return;
  if (guard) buf_addf(out, "  if (%s != %s) {\n", v->cname, guard);
  buf_add(out, "    ");
  gen_release_call(out, v->type, v->obj, v->cname);
  buf_add(out, ";\n");
  buf_addf(out, "    %s = NULL;\n", v->cname);
  if (guard) buf_add(out, "  }\n");
}

static void gen_free_scope_vars(Cg *cg, Buf *out, Scope *sc) {
  (void)cg;
  if (!sc) return;
  for (int i = 0; i < sc->count; i++) gen_release_var(out, sc->vars[i], NULL);
}

static void gen_sweep_vars(Cg *cg, Buf *out, Scope *root, const char *guard) {
  for (int i = 0; i < cg->info->var_count; i++) {
    Var *v = cg->info->all_vars[i];
    if (scope_root(v->scope) != root) continue;
    gen_release_var(out, v, guard);
  }
}

/* After `_t_<id>` holds the RHS value: retain it into `v`, release v's old
 * reference, and release the temp's own reference when the RHS was fresh. */
static void gen_store_temp(Cg *cg, Buf *out, Var *v, TypeDef *obj, int id,
                           bool owned_temp) {
  char tmp[32], oldname[32];
  snprintf(tmp, sizeof tmp, "_t_%d", id);
  snprintf(oldname, sizeof oldname, "_old_%d", id);
  buf_addf(out, "  %s _old_%d = %s;\n", c_type(v->type), id, v->cname);
  buf_addf(out, "  %s = ", v->cname);
  gen_retain_ref(out, v->type, obj, tmp);
  buf_add(out, ";\n");
  buf_add(out, "  ");
  gen_release_call(out, v->type, obj, oldname);
  buf_add(out, ";\n");
  if (owned_temp) {
    buf_add(out, "  ");
    gen_release_call(out, v->type, obj, tmp);
    buf_add(out, ";\n");
  }
}

/* ---------- statements ---------- */

static void gen_stmt(Cg *cg, Stmt *s, Buf *out);
static char *escape_file(const char *file);

static bool body_has_try(Stmt **body, int count) {
  for (int i = 0; i < count; i++) {
    Stmt *s = body[i];
    switch (s->kind) {
      case ST_TRY:
        return true;
      case ST_WHEN:
        if (body_has_try(s->u.when.body, s->u.when.body_count)) return true;
        if (body_has_try(s->u.when.otherwise, s->u.when.otherwise_count)) return true;
        break;
      case ST_REPEAT:
        if (body_has_try(s->u.repeat.body, s->u.repeat.body_count)) return true;
        break;
      case ST_WHILE:
        if (body_has_try(s->u.whileloop.body, s->u.whileloop.body_count)) return true;
        break;
      case ST_FOR:
        if (body_has_try(s->u.forloop.body, s->u.forloop.body_count)) return true;
        break;
      case ST_FORIN:
        if (body_has_try(s->u.forin.body, s->u.forin.body_count)) return true;
        break;
      case ST_MATCH:
        for (int i = 0; i < s->u.match.arm_count; i++)
          if (body_has_try(s->u.match.arms[i].body, s->u.match.arms[i].body_count))
            return true;
        break;
      default:
        break;
    }
  }
  return false;
}

static void gen_line(Cg *cg, Stmt *s, Buf *out) {
  const char *file = s->src ? s->src->path : cg->file;
  char *esc = escape_file(file);
  buf_addf(out, "\n#line %d \"%s\"\n", s->line, esc);
  free(esc);
  buf_addf(out, "ez_line = %d;\n", s->line);
}

static void gen_body(Cg *cg, Stmt **body, int count, Buf *out) {
  for (int i = 0; i < count; i++) gen_stmt(cg, body[i], out);
}

/* Body plus autofree of the variables declared directly in its lexical
 * scope. Inside loop bodies this runs once per iteration. */
static void gen_body_scoped(Cg *cg, Stmt **body, int count, Scope *sc, Buf *out) {
  gen_body(cg, body, count, out);
  gen_free_scope_vars(cg, out, sc);
}

static void gen_select(Cg *cg, Stmt *s, Buf *out) {
  int id = cg->temp_id++;
  TableDef *td = s->u.select.table_def;

  buf_addf(out, "{\n  EzTable *_t_%d = %s;\n", id, td->cname);
  buf_addf(out, "  EzList *_rows_%d = ez_list_new();\n", id);
  buf_addf(out, "  for (int64_t _r_%d = 0; _r_%d < ez_table_len(_t_%d); _r_%d++) {\n", id, id,
           id, id);
  if (s->u.select.where) {
    char tbuf[32], rbuf[32];
    snprintf(tbuf, sizeof tbuf, "_t_%d", id);
    snprintf(rbuf, sizeof rbuf, "_r_%d", id);
    buf_addf(out, "    ez_line = %d;\n    if (", s->line);
    cg->sel_table_var = tbuf;
    cg->sel_row_var = rbuf;
    gen_expr(cg, s->u.select.where, out);
    cg->sel_table_var = NULL;
    cg->sel_row_var = NULL;
    buf_addf(out, ") ez_list_push(_rows_%d, ez_val_int(_r_%d));\n", id, id);
  } else {
    buf_addf(out, "    ez_list_push(_rows_%d, ez_val_int(_r_%d));\n", id, id);
  }
  buf_addf(out, "  }\n");

  if (s->u.select.has_order)
    buf_addf(out, "  ez_table_sort_indices(_t_%d, _rows_%d, %d, %s);\n", id, id,
             s->u.select.order_index, s->u.select.order_desc ? "true" : "false");

  if (s->u.select.limit) {
    buf_addf(out, "  int64_t _limit_%d = ", id);
    gen_as(cg, s->u.select.limit, TY_INT, out);
    buf_add(out, ";\n");
  } else {
    buf_addf(out, "  int64_t _limit_%d = -1;\n", id);
  }

  if (s->u.select.count_star) {
    buf_addf(out, "  int64_t _n_%d = ez_list_len(_rows_%d);\n", id, id);
    buf_addf(out, "  if (_limit_%d >= 0 && _n_%d > _limit_%d) _n_%d = _limit_%d;\n", id, id,
             id, id, id);
    buf_addf(out, "  ez_show(ez_val_int(_n_%d)); ez_newline();\n", id);
    buf_addf(out, "  ez_list_release(_rows_%d);\n", id);
    buf_add(out, "}\n");
    return;
  }

  for (int i = 0; i < s->u.select.ncols; i++) {
    if (i) buf_add(out, "  ez_put(\" | \");\n");
    int idx = s->u.select.col_indices[i];
    int lit = lit_add(cg, td->col_names[idx], strlen(td->col_names[idx]));
    buf_addf(out, "  ez_show(ez_val_text(ez_lit_%d));\n", lit);
  }
  buf_add(out, "  ez_newline();\n");

  buf_addf(out, "  for (int64_t _k_%d = 0; _k_%d < ez_list_len(_rows_%d); _k_%d++) {\n", id,
           id, id, id);
  buf_addf(out, "    if (_limit_%d >= 0 && _k_%d >= _limit_%d) break;\n", id, id, id);
  buf_addf(out, "    int64_t _rr_%d = ez_to_int(ez_list_get(_rows_%d, _k_%d));\n", id, id, id);
  for (int i = 0; i < s->u.select.ncols; i++) {
    if (i) buf_add(out, "    ez_put(\" | \");\n");
    buf_addf(out, "    ez_show(ez_table_get(_t_%d, _rr_%d, %d));\n", id, id,
             s->u.select.col_indices[i]);
  }
  buf_add(out, "    ez_newline();\n");
  buf_add(out, "  }\n");
  buf_addf(out, "  ez_list_release(_rows_%d);\n", id);
  buf_add(out, "}\n");
}

static void gen_stmt(Cg *cg, Stmt *s, Buf *out) {
  if (s->kind == ST_MAKE || s->kind == ST_CREATE || s->kind == ST_CREATE_TYPE) return;
  gen_line(cg, s, out);

  switch (s->kind) {
    case ST_SET: {
      Var *v = s->u.set.var;
      if (is_heap_type(v->type)) {
        int id = cg->temp_id++;
        TypeDef *obj = v->obj ? v->obj : s->u.set.value->obj;
        buf_addf(out, "{\n  %s _t_%d = ", c_type(v->type), id);
        gen_as(cg, s->u.set.value, v->type, out);
        buf_add(out, ";\n");
        gen_store_temp(cg, out, v, obj, id,
                       expr_owned_temp(s->u.set.value, v->type));
        buf_add(out, "}\n");
      } else {
        buf_addf(out, "%s = ", v->cname);
        gen_as(cg, s->u.set.value, v->type, out);
        buf_add(out, ";\n");
      }
      break;
    }
    case ST_SET_FIELD: {
      Expr *target = s->u.set_field.target;
      FieldDef *fd = target->u.field.field;
      TypeDef *td = target->u.field.recv->obj;
      if (!fd || !td)
        fatal_at(s->line, s->col, "internal error: unresolved field assignment");
      if (fd->type == TY_TEXT) {
        int id = cg->temp_id++;
        bool owned = expr_owned_temp(s->u.set_field.value, TY_TEXT);
        buf_addf(out, "{\n  void *_o_%d = ez_obj_check(", id);
        gen_expr(cg, target->u.field.recv, out);
        buf_addf(out, ");\n  EzStr *_t_%d = ", id);
        gen_as(cg, s->u.set_field.value, TY_TEXT, out);
        buf_addf(out, ";\n  EzStr *_old_%d = ((%s *)_o_%d)->f%d;\n", id, td->cname, id,
                 fd->index);
        buf_addf(out, "  ((%s *)_o_%d)->f%d = ez_str_retain(_t_%d);\n", td->cname, id,
                 fd->index, id);
        buf_addf(out, "  ez_str_release(_old_%d);\n", id);
        if (owned) buf_addf(out, "  ez_str_release(_t_%d);\n", id);
        buf_add(out, "}\n");
      } else {
        buf_addf(out, "((%s *)ez_obj_check(", td->cname);
        gen_expr(cg, target->u.field.recv, out);
        buf_addf(out, "))->f%d = ", fd->index);
        gen_as(cg, s->u.set_field.value, fd->type, out);
        buf_add(out, ";\n");
      }
      break;
    }
    case ST_SET_INDEX: {
      Expr *target = s->u.set_index.target;
      EzType elem = list_elem_type(target->u.index.a->type);
      if (elem == TY_NOTHING) elem = s->u.set_index.value->type;
      if (elem == TY_TEXT) {
        int id = cg->temp_id++;
        bool owned = expr_owned_temp(s->u.set_index.value, TY_TEXT);
        buf_addf(out, "{\n  EzList *_l_%d = ", id);
        gen_expr(cg, target->u.index.a, out);
        buf_addf(out, ";\n  int64_t _i_%d = (int64_t)(", id);
        gen_as(cg, target->u.index.index, TY_INT, out);
        buf_addf(out, ");\n  EzStr *_t_%d = ", id);
        gen_as(cg, s->u.set_index.value, TY_TEXT, out);
        buf_addf(out, ";\n  ez_list_set(_l_%d, _i_%d, ez_val_text(_t_%d));\n", id, id, id);
        if (owned) buf_addf(out, "  ez_str_release(_t_%d);\n", id);
        buf_add(out, "}\n");
      } else {
        buf_add(out, "ez_list_set(");
        gen_expr(cg, target->u.index.a, out);
        buf_add(out, ", (int64_t)(");
        gen_as(cg, target->u.index.index, TY_INT, out);
        buf_add(out, "), ");
        gen_boxed_as(cg, s->u.set_index.value, elem, out);
        buf_add(out, ");\n");
      }
      break;
    }
    case ST_SHOW:
      for (int i = 0; i < s->u.show.count; i++) {
        Expr *item = s->u.show.items[i];
        if (item->type == TY_OBJECT) {
          if (!item->obj) fatal_at(item->line, item->col, "internal error: unknown object type");
          buf_addf(out, "o_%s_show(", item->obj->name);
          gen_expr(cg, item, out);
          buf_add(out, ");\n");
        } else {
          buf_add(out, "ez_show(");
          gen_boxed(cg, item, out);
          buf_add(out, ");\n");
        }
        if (i + 1 < s->u.show.count) buf_add(out, "ez_space();\n");
      }
      buf_add(out, "ez_newline();\n");
      break;
    case ST_ASK: {
      Var *v = s->u.ask.var;
      buf_add(out, "ez_prompt(");
      gen_boxed(cg, s->u.ask.prompt, out);
      buf_add(out, ");\n");
      switch (v->type) {
        case TY_INT: buf_addf(out, "%s = ez_read_int();\n", v->cname); break;
        case TY_DEC: buf_addf(out, "%s = ez_read_dec();\n", v->cname); break;
        case TY_BOOL: buf_addf(out, "%s = ez_read_bool();\n", v->cname); break;
        case TY_TEXT: {
          int id = cg->temp_id++;
          buf_addf(out, "{\n  EzStr *_t_%d = ez_read_text();\n", id);
          gen_store_temp(cg, out, v, NULL, id, true);
          buf_add(out, "}\n");
          break;
        }
        default:
          fatal_at(s->line, s->col, "cannot ASK into a %s variable", type_name(v->type));
      }
      break;
    }
    case ST_WHEN: {
      buf_add(out, "if (");
      gen_expr(cg, s->u.when.cond, out);
      buf_add(out, ") {\n");
      gen_body_scoped(cg, s->u.when.body, s->u.when.body_count, s->u.when.then_scope,
                      out);
      buf_add(out, "}");
      if (s->u.when.otherwise_count > 0) {
        buf_add(out, " else {\n");
        gen_body_scoped(cg, s->u.when.otherwise, s->u.when.otherwise_count,
                        s->u.when.otherwise_scope, out);
        buf_add(out, "}");
      }
      buf_add(out, "\n");
      break;
    }
    case ST_REPEAT: {
      int id = cg->temp_id++;
      buf_addf(out, "{\n  int64_t _rep_n_%d = ", id);
      gen_as(cg, s->u.repeat.count, TY_INT, out);
      buf_addf(out, ";\n  for (int64_t _rep_i_%d = 0; _rep_i_%d < _rep_n_%d; _rep_i_%d++) {\n",
               id, id, id, id);
      gen_body_scoped(cg, s->u.repeat.body, s->u.repeat.body_count, s->u.repeat.body_scope,
                      out);
      buf_add(out, "  }\n}\n");
      break;
    }
    case ST_WHILE: {
      buf_add(out, "while (");
      gen_expr(cg, s->u.whileloop.cond, out);
      buf_add(out, ") {\n");
      gen_body_scoped(cg, s->u.whileloop.body, s->u.whileloop.body_count,
                      s->u.whileloop.body_scope, out);
      buf_add(out, "}\n");
      break;
    }
    case ST_FOR: {
      int id = cg->temp_id++;
      Var *v = s->u.forloop.var;
      buf_addf(out, "{\n  int64_t _for_end_%d = ", id);
      gen_as(cg, s->u.forloop.to, TY_INT, out);
      buf_addf(out, ";\n  %s = ", v->cname);
      gen_as(cg, s->u.forloop.from, TY_INT, out);
      buf_addf(out, ";\n  while (%s <= _for_end_%d) {\n", v->cname, id);
      gen_body_scoped(cg, s->u.forloop.body, s->u.forloop.body_count, s->u.forloop.body_scope,
                      out);
      buf_addf(out, "    if (%s == _for_end_%d) break;\n    %s++;\n", v->cname, id,
               v->cname);
      buf_add(out, "  }\n}\n");
      break;
    }
    case ST_MAKE:
      break;
    case ST_CREATE:
      break;
    case ST_CREATE_TYPE:
      break;
    case ST_GIVE:
      if (is_heap_type(cg->cur_func->ret)) {
        int id = cg->temp_id++;
        char retname[32];
        snprintf(retname, sizeof retname, "_ret_%d", id);
        buf_addf(out, "{\n  %s %s = ", c_type(cg->cur_func->ret), retname);
        gen_as(cg, s->u.give.value, cg->cur_func->ret, out);
        buf_add(out, ";\n");
        bool need_retain = s->u.give.value->kind != EX_NAME &&
                           !expr_owned_temp(s->u.give.value, cg->cur_func->ret);
        if (need_retain) {
          buf_addf(out, "  %s = ", retname);
          gen_retain_ref(out, cg->cur_func->ret, cg->cur_func->ret_obj, retname);
          buf_add(out, ";\n");
        }
        gen_sweep_vars(cg, out, scope_root(cg->cur_func->scope), retname);
        for (int i = 0; i < cg->try_depth; i++) buf_add(out, "  ez_try_pop();\n");
        buf_addf(out, "  return %s;\n}\n", retname);
      } else if (cg->try_depth > 0) {
        int id = cg->temp_id++;
        buf_addf(out, "{\n  %s _ret_%d = ", c_type(cg->cur_func->ret), id);
        gen_as(cg, s->u.give.value, cg->cur_func->ret, out);
        buf_add(out, ";\n");
        for (int i = 0; i < cg->try_depth; i++) buf_add(out, "  ez_try_pop();\n");
        buf_addf(out, "  return _ret_%d;\n}\n", id);
      } else {
        buf_add(out, "return ");
        gen_as(cg, s->u.give.value, cg->cur_func->ret, out);
        buf_add(out, ";\n");
      }
      break;
    case ST_DO:
      buf_add(out, "(void)(");
      gen_expr(cg, s->u.do_.expr, out);
      buf_add(out, ");\n");
      break;
    case ST_ADD: {
      Var *v = s->u.add.var;
      EzType elem = list_elem_type(v->type);
      if (elem == TY_TEXT) {
        int id = cg->temp_id++;
        bool owned = expr_owned_temp(s->u.add.value, TY_TEXT);
        buf_addf(out, "{\n  EzStr *_t_%d = ", id);
        gen_as(cg, s->u.add.value, TY_TEXT, out);
        buf_addf(out, ";\n  ez_list_push(%s, ez_val_text(_t_%d));\n", v->cname, id);
        if (owned) buf_addf(out, "  ez_str_release(_t_%d);\n", id);
        buf_add(out, "}\n");
      } else {
        buf_addf(out, "ez_list_push(%s, ", v->cname);
        gen_boxed_as(cg, s->u.add.value, elem, out);
        buf_add(out, ");\n");
      }
      break;
    }
    case ST_FORIN: {
      int id = cg->temp_id++;
      Var *v = s->u.forin.var;
      EzType elem = v->type;
      buf_addf(out, "{\n  EzList *_it_%d = ", id);
      gen_expr(cg, s->u.forin.list, out);
      buf_addf(out,
               ";\n  for (int64_t _ii_%d = 0; _ii_%d < ez_list_len(_it_%d); _ii_%d++) {\n",
               id, id, id, id);
      buf_addf(out, "    %s = ", v->cname);
      if (elem == TY_NOTHING) {
        buf_addf(out, "(ez_list_get(_it_%d, _ii_%d), ez_nothing())", id, id);
      } else {
        const char *fn;
        switch (elem) {
          case TY_INT: fn = "ez_to_int"; break;
          case TY_DEC: fn = "ez_to_dec"; break;
          case TY_TEXT: fn = "ez_to_text"; break;
          case TY_BOOL: fn = "ez_to_bool"; break;
          default:
            fatal_at(s->line, s->col, "internal error: cannot iterate over %s",
                     type_name(v->type));
        }
        if (elem == TY_TEXT) {
          buf_addf(out, "ez_str_retain(%s(ez_list_get(_it_%d, _ii_%d)))", fn, id, id);
        } else {
          buf_addf(out, "%s(ez_list_get(_it_%d, _ii_%d))", fn, id, id);
        }
      }
      buf_add(out, ";\n");
      gen_body_scoped(cg, s->u.forin.body, s->u.forin.body_count, s->u.forin.body_scope, out);
      buf_add(out, "  }\n");
      if (expr_owned_temp(s->u.forin.list, s->u.forin.list->type))
        buf_addf(out, "  ez_list_release(_it_%d);\n", id);
      buf_add(out, "}\n");
      break;
    }
    case ST_INSERT: {
      TableDef *td = s->u.insert.table_def;
      int id = cg->temp_id++;
      buf_addf(out, "{\n  EzValue _row_%d[%d];\n", id, td->ncols);
      for (int i = 0; i < td->ncols; i++) {
        buf_addf(out, "  _row_%d[%d] = ", id, i);
        gen_boxed_as(cg, s->u.insert.values[i], td->col_types[i], out);
        buf_add(out, ";\n");
      }
      buf_addf(out, "  ez_table_push(%s, _row_%d);\n", td->cname, id);
      for (int i = 0; i < td->ncols; i++) {
        if (td->col_types[i] == TY_TEXT &&
            expr_owned_temp(s->u.insert.values[i], TY_TEXT))
          buf_addf(out, "  ez_str_release(_row_%d[%d].as.s);\n", id, i);
      }
      buf_add(out, "}\n");
      break;
    }
    case ST_SELECT:
      gen_select(cg, s, out);
      break;
    case ST_USE:
      fatal_at(s->line, s->col, "internal error: USE was not expanded");
    case ST_MATCH: {
      int id = cg->temp_id++;
      EzType vt = s->u.match.value->type;
      buf_addf(out, "{\n  %s _m_%d = ", c_type(vt), id);
      gen_as(cg, s->u.match.value, vt, out);
      buf_add(out, ";\n");
      for (int i = 0; i < s->u.match.arm_count; i++) {
        MatchArm *arm = &s->u.match.arms[i];
        if (arm->is_default) {
          if (i > 0) buf_add(out, "else ");
          buf_add(out, "{\n");
          gen_body_scoped(cg, arm->body, arm->body_count, arm->scope, out);
          buf_add(out, "}\n");
        } else {
          if (i > 0) buf_add(out, "else ");
          buf_add(out, "if (");
          if (vt == TY_TEXT) {
            buf_addf(out, "ez_str_eq(_m_%d, ", id);
            gen_as(cg, arm->pattern, TY_TEXT, out);
            buf_add(out, ")");
          } else if (vt == TY_NOTHING) {
            buf_add(out, "true");
          } else {
            buf_addf(out, "_m_%d == (", id);
            gen_as(cg, arm->pattern, vt, out);
            buf_add(out, ")");
          }
          buf_add(out, ") {\n");
          gen_body_scoped(cg, arm->body, arm->body_count, arm->scope, out);
          buf_add(out, "}\n");
        }
      }
      if (vt == TY_TEXT && expr_owned_temp(s->u.match.value, TY_TEXT))
        buf_addf(out, "  ez_str_release(_m_%d);\n", id);
      buf_add(out, "}\n");
      break;
    }
    case ST_TRY: {
      int id = cg->temp_id++;
      buf_addf(out, "{\n  EzTryFrame _try_%d;\n  ez_try_push(&_try_%d);\n", id, id);
      buf_addf(out, "  if (setjmp(_try_%d.jb) == 0) {\n", id);
      cg->try_depth++;
      gen_body_scoped(cg, s->u.try_.body, s->u.try_.body_count, s->u.try_.body_scope, out);
      cg->try_depth--;
      buf_add(out, "    ez_try_pop();\n  } else {\n    ez_try_pop();\n");
      {
        int cid = cg->temp_id++;
        Var *cv = s->u.try_.catch_var;
        buf_addf(out, "    {\n    EzStr *_t_%d = ez_try_message();\n", cid);
        gen_store_temp(cg, out, cv, NULL, cid, true);
        buf_add(out, "    }\n");
      }
      gen_body_scoped(cg, s->u.try_.catch_body, s->u.try_.catch_count,
                      s->u.try_.catch_scope, out);
      buf_add(out, "  }\n}\n");
      break;
    }
  }
}

/* ---------- declarations ---------- */

static void declare_scope_vars(Cg *cg, Buf *out, Scope *root, bool skip_params) {
  for (int i = 0; i < cg->info->var_count; i++) {
    Var *v = cg->info->all_vars[i];
    if (scope_root(v->scope) != root) continue;
    if (skip_params && v->is_param) continue;
    buf_addf(out, "  %s%s %s = %s;\n", c_type(v->type),
             cg->locals_volatile ? " volatile" : "", v->cname, zero_value(v->type));
  }
}

static void gen_signature(Cg *cg, FuncDef *f, Buf *out) {
  bool vol = body_has_try(f->body, f->body_count);
  buf_addf(out, "static %s %s(", c_type(f->ret), f->cname);
  bool first = true;
  if (f->recv) {
    buf_addf(out, "void *%sself", vol ? " volatile " : " ");
    first = false;
  }
  for (int i = 0; i < f->nparams; i++) {
    if (!first) buf_add(out, ", ");
    first = false;
    buf_addf(out, "%s%s %s", c_type(f->param_types[i]), vol ? " volatile" : "",
             f->params[i]->cname);
  }
  if (first) buf_add(out, "void");
  buf_add(out, ")");
}

static char *escape_file(const char *file) {
  Buf b;
  buf_init(&b);
  for (const char *p = file; *p; p++) {
    if (*p == '\\') buf_add(&b, "\\\\");
    else if (*p == '"') buf_add(&b, "\\\"");
    else if (*p == '?') buf_add(&b, "\\?");
    else buf_addn(&b, p, 1);
  }
  return buf_take(&b, NULL);
}

static const char *box_fn(EzType t) {
  switch (t) {
    case TY_INT: return "ez_val_int";
    case TY_DEC: return "ez_val_dec";
    case TY_TEXT: return "ez_val_text";
    case TY_BOOL: return "ez_val_bool";
    default: return NULL;
  }
}

static void gen_type_defs(ProgramInfo *info, Buf *out) {
  if (info->type_count)
    buf_add(out,
            "static void *ez_obj_check(void *p) {\n"
            "  if (!p) ez_panic(\"null object\");\n"
            "  return p;\n"
            "}\n\n");
  for (int t = 0; t < info->type_count; t++) {
    TypeDef *td = info->types[t];
    buf_add(out, "typedef struct {\n");
    buf_add(out, "  size_t _rc;\n");
    for (int i = 0; i < td->nfields; i++)
      buf_addf(out, "  %s f%d;\n", c_type(td->fields[i].type), i);
    buf_addf(out, "} %s;\n", td->cname);

    buf_addf(out, "static __attribute__((unused)) void *o_%s_new(", td->name);
    if (td->nfields == 0) buf_add(out, "void");
    for (int i = 0; i < td->nfields; i++) {
      if (i) buf_add(out, ", ");
      buf_addf(out, "%s f%d", c_type(td->fields[i].type), i);
    }
    buf_addf(out, ") {\n  %s *o = (%s *)ez_alloc(sizeof(%s));\n  o->_rc = 1;\n", td->cname,
             td->cname, td->cname);
    for (int i = 0; i < td->nfields; i++) {
      if (td->fields[i].type == TY_TEXT)
        buf_addf(out, "  o->f%d = ez_str_retain(f%d);\n", i, i);
      else
        buf_addf(out, "  o->f%d = f%d;\n", i, i);
    }
    buf_add(out, "  return (void *)o;\n}\n\n");

    buf_addf(out, "static __attribute__((unused)) void *o_%s_retain(void *p) {\n", td->name);
    buf_addf(out, "  if (p) ((%s *)p)->_rc++;\n  return p;\n}\n\n", td->cname);
    buf_addf(out, "static __attribute__((unused)) void o_%s_release(void *p) {\n", td->name);
    buf_addf(out, "  %s *o = (%s *)p;\n", td->cname, td->cname);
    buf_add(out, "  if (!o || --o->_rc != 0) return;\n");
    for (int i = 0; i < td->nfields; i++) {
      if (td->fields[i].type == TY_TEXT)
        buf_addf(out, "  ez_str_release(o->f%d);\n", i);
    }
    buf_add(out, "  free(o);\n}\n\n");

    buf_addf(out, "static __attribute__((unused)) void o_%s_show(void *v) {\n", td->name);
    buf_addf(out, "  %s *o = (%s *)ez_obj_check(v);\n", td->cname, td->cname);
    for (int i = 0; i < td->nfields; i++) {
      const char *fn = box_fn(td->fields[i].type);
      if (!fn) continue;
      buf_add(out, "  ez_put(\"");
      if (i == 0) {
        c_escape(out, td->name, strlen(td->name));
        buf_add(out, " { ");
      } else {
        buf_add(out, ", ");
      }
      c_escape(out, td->fields[i].name, strlen(td->fields[i].name));
      buf_add(out, " = \");\n");
      buf_addf(out, "  ez_show(%s(o->f%d));\n", fn, i);
    }
    buf_add(out, "  ez_put(\" }\");\n}\n\n");
  }
}

char *generate_c(Program *p, ProgramInfo *info, const char *file) {
  Cg cg;
  memset(&cg, 0, sizeof(cg));
  cg.p = p;
  cg.info = info;
  cg.file = file;
  cg.esc_file = escape_file(file);

  Buf main_body;
  buf_init(&main_body);

  Buf *fbodies = (Buf *)xmalloc(sizeof(Buf) * (size_t)(info->func_count ? info->func_count : 1));
  for (int i = 0; i < info->func_count; i++) {
    buf_init(&fbodies[i]);
    FuncDef *f = info->funcs[i];
    cg.cur_func = f;
    cg.locals_volatile = body_has_try(f->body, f->body_count);
    gen_signature(&cg, f, &fbodies[i]);
    buf_add(&fbodies[i], " {\n");
    declare_scope_vars(&cg, &fbodies[i], f->scope, true);
    if (f->recv && f->self_var) {
      buf_add(&fbodies[i], "  self = ");
      gen_retain_ref(&fbodies[i], TY_OBJECT, f->recv, "self");
      buf_add(&fbodies[i], ";\n");
    }
    for (int j = 0; j < f->nparams; j++) {
      Var *pv = f->params[j];
      if (!is_heap_type(pv->type)) continue;
      buf_addf(&fbodies[i], "  %s = ", pv->cname);
      gen_retain_ref(&fbodies[i], pv->type, pv->obj, pv->cname);
      buf_add(&fbodies[i], ";\n");
    }
    gen_body(&cg, f->body, f->body_count, &fbodies[i]);
    gen_sweep_vars(&cg, &fbodies[i], scope_root(f->scope), NULL);
    buf_addf(&fbodies[i], "  return %s;\n}\n\n", default_value(f->ret));
    cg.locals_volatile = false;
  }

  cg.cur_func = NULL;
  cg.locals_volatile = body_has_try(p->stmts, p->count);
  gen_body(&cg, p->stmts, p->count, &main_body);
  cg.locals_volatile = false;

  Buf out;
  buf_init(&out);
  buf_addf(&out, "/* Generated by ez-lang %s. Do not edit. */\n", EZ_VERSION);
  buf_add(&out, "#include \"ezrt.h\"\n\n");

  gen_type_defs(info, &out);

  for (int i = 0; i < cg.lit_count; i++) buf_addf(&out, "static EzStr *ez_lit_%d;\n", i);
  if (cg.lit_count) buf_add(&out, "\n");

  for (int i = 0; i < info->table_count; i++)
    buf_addf(&out, "static EzTable *%s;\n", info->tables[i]->cname);
  if (info->table_count) buf_add(&out, "\n");

  buf_add(&out, "static EzList *ez_args;\n\n");

  for (int i = 0; i < info->func_count; i++) {
    gen_signature(&cg, info->funcs[i], &out);
    buf_add(&out, ";\n");
  }
  if (info->func_count) buf_add(&out, "\n");

  for (int i = 0; i < info->func_count; i++) {
    buf_addn(&out, fbodies[i].data ? fbodies[i].data : "", fbodies[i].len);
    buf_free(&fbodies[i]);
  }

  buf_add(&out, "int main(int argc, char **argv) {\n");
  cg.locals_volatile = body_has_try(p->stmts, p->count);
  declare_scope_vars(&cg, &out, info->global_scope, false);
  cg.locals_volatile = false;
  buf_add(&out, "  ez_boot();\n\n");
  buf_add(&out, "  ez_args = ez_list_new();\n");
  buf_add(&out,
          "  for (int _ai = 1; _ai < argc; _ai++)\n"
          "    ez_list_push(ez_args, ez_val_text(ez_str_permanent(argv[_ai], strlen(argv[_ai]))));\n\n");

  for (int i = 0; i < info->table_count; i++)
    buf_addf(&out, "  %s = ez_table_new(%d);\n", info->tables[i]->cname,
             info->tables[i]->ncols);
  if (info->table_count) buf_add(&out, "\n");

  for (int i = 0; i < cg.lit_count; i++) {
    buf_addf(&out, "  ez_lit_%d = ez_str_permanent(\"", i);
    c_escape(&out, cg.lits[i].data, cg.lits[i].len);
    buf_addf(&out, "\", %zu);\n", cg.lits[i].len);
  }
  if (cg.lit_count) buf_add(&out, "\n");

  buf_addn(&out, main_body.data ? main_body.data : "", main_body.len);
  gen_sweep_vars(&cg, &out, info->global_scope, NULL);
  buf_add(&out, "\n  return 0;\n}\n");

  free(fbodies);
  free(cg.esc_file);
  buf_free(&main_body);
  return buf_take(&out, NULL);
}
