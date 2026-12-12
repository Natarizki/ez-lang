#include "ez.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

static Expr *expr_new(ExprKind kind, int line, int col) {
  Expr *e = (Expr *)xmalloc(sizeof(Expr));
  memset(e, 0, sizeof(*e));
  e->kind = kind;
  e->line = line;
  e->col = col;
  e->type = TY_UNKNOWN;
  e->src = g_srcfile;
  return e;
}

static Stmt *stmt_new(StmtKind kind, int line, int col) {
  Stmt *s = (Stmt *)xmalloc(sizeof(Stmt));
  memset(s, 0, sizeof(*s));
  s->kind = kind;
  s->line = line;
  s->col = col;
  s->src = g_srcfile;
  return s;
}

static void expect(Lexer *lx, TokenKind k, const char *what) {
  if (lx->tok.kind != k)
    fatal_at(lx->tok.line, lx->tok.col, "expected %s but found %s", what,
             token_name(lx->tok.kind));
  lexer_next(lx);
}

static char *expect_ident(Lexer *lx) {
  if (lx->tok.kind != TK_IDENT)
    fatal_at(lx->tok.line, lx->tok.col, "expected a name but found %s",
             token_name(lx->tok.kind));
  char *name = xstrdup(lx->tok.sval);
  lexer_next(lx);
  return name;
}

static bool is_type_token(TokenKind k) {
  return k == TK_T_INTEGER || k == TK_T_DECIMAL || k == TK_T_TEXT || k == TK_T_YESNO ||
         k == TK_LIST || k == TK_IDENT;
}

static EzType parse_scalar_type(Lexer *lx) {
  EzType t;
  switch (lx->tok.kind) {
    case TK_T_INTEGER: t = TY_INT; break;
    case TK_T_DECIMAL: t = TY_DEC; break;
    case TK_T_TEXT: t = TY_TEXT; break;
    case TK_T_YESNO: t = TY_BOOL; break;
    default:
      fatal_at(lx->tok.line, lx->tok.col,
               "expected a type (INTEGER, DECIMAL, TEXT or YESNO) but found %s",
               token_name(lx->tok.kind));
  }
  lexer_next(lx);
  return t;
}

static EzType parse_type(Lexer *lx) {
  if (lx->tok.kind == TK_LIST) {
    lexer_next(lx);
    expect(lx, TK_OF, "OF");
    if (lx->tok.kind == TK_LIST)
      fatal_at(lx->tok.line, lx->tok.col, "nested lists are not supported");
    EzType elem = parse_scalar_type(lx);
    return list_type_of(elem);
  }
  return parse_scalar_type(lx);
}

/* Like parse_type, but an identifier names an object type. */
static EzType parse_type_ex(Lexer *lx, char **obj_name) {
  if (obj_name) *obj_name = NULL;
  if (lx->tok.kind == TK_IDENT) {
    if (!obj_name)
      fatal_at(lx->tok.line, lx->tok.col,
               "expected a type (INTEGER, DECIMAL, TEXT or YESNO) but found %s",
               token_name(lx->tok.kind));
    *obj_name = xstrdup(lx->tok.sval);
    lexer_next(lx);
    return TY_OBJECT;
  }
  return parse_type(lx);
}

/* Pilot-pair type spellings: Rust/Python primitive names (i64, f64, String,
 * str, bool, int, float) in fn/def parameter and return annotations. Any
 * other identifier still names an object type. */
static EzType parse_scalar_type_alias(Lexer *lx) {
  if (lx->tok.kind == TK_IDENT) {
    const char *n = lx->tok.sval;
    EzType t = TY_UNKNOWN;
    if (strcasecmp(n, "i64") == 0 || strcasecmp(n, "int") == 0) t = TY_INT;
    else if (strcasecmp(n, "f64") == 0 || strcasecmp(n, "float") == 0) t = TY_DEC;
    else if (strcasecmp(n, "string") == 0 || strcasecmp(n, "str") == 0) t = TY_TEXT;
    else if (strcasecmp(n, "bool") == 0) t = TY_BOOL;
    if (t != TY_UNKNOWN) {
      lexer_next(lx);
      return t;
    }
  }
  return parse_scalar_type(lx);
}

static EzType parse_type_ex_alias(Lexer *lx, char **obj_name) {
  if (obj_name) *obj_name = NULL;
  if (lx->tok.kind == TK_LIST) {
    lexer_next(lx);
    expect(lx, TK_OF, "OF");
    if (lx->tok.kind == TK_LIST)
      fatal_at(lx->tok.line, lx->tok.col, "nested lists are not supported");
    return list_type_of(parse_scalar_type_alias(lx));
  }
  if (lx->tok.kind == TK_IDENT) {
    const char *n = lx->tok.sval;
    if (strcasecmp(n, "i64") == 0 || strcasecmp(n, "int") == 0 ||
        strcasecmp(n, "f64") == 0 || strcasecmp(n, "float") == 0 ||
        strcasecmp(n, "string") == 0 || strcasecmp(n, "str") == 0 ||
        strcasecmp(n, "bool") == 0)
      return parse_scalar_type_alias(lx);
    if (!obj_name)
      fatal_at(lx->tok.line, lx->tok.col,
               "expected a type (INTEGER, DECIMAL, TEXT or YESNO) but found %s",
               token_name(lx->tok.kind));
    *obj_name = xstrdup(lx->tok.sval);
    lexer_next(lx);
    return TY_OBJECT;
  }
  return parse_type(lx);
}

static Expr *parse_expr(Lexer *lx);

static Expr *parse_primary(Lexer *lx) {
  Token t = lx->tok;
  switch (t.kind) {
    case TK_INT_LIT: {
      Expr *e = expr_new(EX_INT, t.line, t.col);
      e->u.ival = t.ival;
      lexer_next(lx);
      return e;
    }
    case TK_DEC_LIT: {
      Expr *e = expr_new(EX_DEC, t.line, t.col);
      e->u.dval = t.dval;
      lexer_next(lx);
      return e;
    }
    case TK_STR_LIT: {
      Expr *e = expr_new(EX_STR, t.line, t.col);
      e->u.str.data = t.sval;
      e->u.str.len = t.slen;
      lexer_next(lx);
      return e;
    }
    case TK_TRUE:
    case TK_YES: {
      Expr *e = expr_new(EX_BOOL, t.line, t.col);
      e->u.bval = true;
      lexer_next(lx);
      return e;
    }
    case TK_FALSE:
    case TK_NO: {
      Expr *e = expr_new(EX_BOOL, t.line, t.col);
      e->u.bval = false;
      lexer_next(lx);
      return e;
    }
    case TK_NOTHING: {
      Expr *e = expr_new(EX_NOTHING, t.line, t.col);
      lexer_next(lx);
      return e;
    }
    case TK_ARGS: {
      Expr *e = expr_new(EX_ARGS, t.line, t.col);
      lexer_next(lx);
      return e;
    }
    case TK_SELF: {
      Expr *e = expr_new(EX_NAME, t.line, t.col);
      e->u.name = xstrdup("SELF");
      lexer_next(lx);
      return e;
    }
    case TK_LBRACKET: {
      Expr *e = expr_new(EX_LIST, t.line, t.col);
      lexer_next(lx);
      int cap = 4;
      e->u.list.items = (Expr **)xmalloc(sizeof(Expr *) * (size_t)cap);
      e->u.list.count = 0;
      if (lx->tok.kind != TK_RBRACKET) {
        for (;;) {
          if (e->u.list.count == cap) {
            cap *= 2;
            e->u.list.items =
                (Expr **)xrealloc(e->u.list.items, sizeof(Expr *) * (size_t)cap);
          }
          e->u.list.items[e->u.list.count++] = parse_expr(lx);
          if (lx->tok.kind != TK_COMMA) break;
          lexer_next(lx);
        }
      }
      expect(lx, TK_RBRACKET, "']'");
      return e;
    }
    case TK_COUNT: {
      lexer_next(lx);
      expect(lx, TK_LPAREN, "'('");
      Expr *e = expr_new(EX_COUNT, t.line, t.col);
      e->u.count.a = parse_expr(lx);
      expect(lx, TK_RPAREN, "')'");
      return e;
    }
    case TK_IDENT: {
      char *name = xstrdup(t.sval);
      lexer_next(lx);
      if (lx->tok.kind == TK_LPAREN) {
        lexer_next(lx);
        Expr *e = expr_new(EX_CALL, t.line, t.col);
        e->u.call.name = name;
        int cap = 4;
        e->u.call.args = (Expr **)xmalloc(sizeof(Expr *) * (size_t)cap);
        e->u.call.argc = 0;
        if (lx->tok.kind != TK_RPAREN) {
          for (;;) {
            if (e->u.call.argc == cap) {
              cap *= 2;
              e->u.call.args =
                  (Expr **)xrealloc(e->u.call.args, sizeof(Expr *) * (size_t)cap);
            }
            e->u.call.args[e->u.call.argc++] = parse_expr(lx);
            if (lx->tok.kind != TK_COMMA) break;
            lexer_next(lx);
          }
        }
        expect(lx, TK_RPAREN, "')'");
        return e;
      }
      Expr *e = expr_new(EX_NAME, t.line, t.col);
      e->u.name = name;
      return e;
    }
    case TK_LPAREN: {
      lexer_next(lx);
      Expr *e = parse_expr(lx);
      expect(lx, TK_RPAREN, "')'");
      return e;
    }
    default:
      fatal_at(t.line, t.col, "expected a value but found %s", token_name(t.kind));
  }
}

static Expr *parse_unary(Lexer *lx);

static Expr *parse_postfix(Lexer *lx) {
  Expr *e = parse_primary(lx);
  for (;;) {
    if (lx->tok.kind == TK_LBRACKET) {
      Token t = lx->tok;
      lexer_next(lx);
      Expr *n = expr_new(EX_INDEX, t.line, t.col);
      n->u.index.a = e;
      n->u.index.index = parse_expr(lx);
      expect(lx, TK_RBRACKET, "']'");
      e = n;
    } else if (lx->tok.kind == TK_DOT) {
      Token t = lx->tok;
      lexer_next(lx);
      char *name = expect_ident(lx);
      if (lx->tok.kind == TK_LPAREN) {
        lexer_next(lx);
        Expr *m = expr_new(EX_METHOD, t.line, t.col);
        m->u.method.recv = e;
        m->u.method.name = name;
        int cap = 4;
        m->u.method.args = (Expr **)xmalloc(sizeof(Expr *) * (size_t)cap);
        m->u.method.argc = 0;
        if (lx->tok.kind != TK_RPAREN) {
          for (;;) {
            if (m->u.method.argc == cap) {
              cap *= 2;
              m->u.method.args =
                  (Expr **)xrealloc(m->u.method.args, sizeof(Expr *) * (size_t)cap);
            }
            m->u.method.args[m->u.method.argc++] = parse_expr(lx);
            if (lx->tok.kind != TK_COMMA) break;
            lexer_next(lx);
          }
        }
        expect(lx, TK_RPAREN, "')'");
        e = m;
      } else {
        Expr *f = expr_new(EX_FIELD, t.line, t.col);
        f->u.field.recv = e;
        f->u.field.name = name;
        e = f;
      }
    } else {
      break;
    }
  }
  return e;
}

static Expr *parse_unary(Lexer *lx) {
  if (lx->tok.kind == TK_MINUS) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *e = expr_new(EX_UNARY, t.line, t.col);
    e->u.unary.op = TK_MINUS;
    e->u.unary.a = parse_unary(lx);
    return e;
  }
  if (lx->tok.kind == TK_PLUS) {
    lexer_next(lx);
    return parse_unary(lx);
  }
  if (lx->tok.kind == TK_CAST) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *e = expr_new(EX_CAST, t.line, t.col);
    e->u.cast.a = parse_unary(lx);
    expect(lx, TK_AS, "AS");
    e->u.cast.to = parse_type(lx);
    return e;
  }
  return parse_postfix(lx);
}

static Expr *make_binary(TokenKind op, Expr *a, Expr *b, int line, int col) {
  Expr *e = expr_new(EX_BINARY, line, col);
  e->u.binary.op = op;
  e->u.binary.a = a;
  e->u.binary.b = b;
  return e;
}

static Expr *parse_mul(Lexer *lx) {
  Expr *e = parse_unary(lx);
  for (;;) {
    TokenKind k = lx->tok.kind;
    if (k != TK_STAR && k != TK_SLASH && k != TK_DIV && k != TK_PERCENT && k != TK_MOD)
      return e;
    Token t = lx->tok;
    lexer_next(lx);
    Expr *r = parse_unary(lx);
    e = make_binary(k, e, r, t.line, t.col);
  }
}

static Expr *parse_add(Lexer *lx) {
  Expr *e = parse_mul(lx);
  for (;;) {
    TokenKind k = lx->tok.kind;
    if (k != TK_PLUS && k != TK_MINUS) return e;
    Token t = lx->tok;
    lexer_next(lx);
    Expr *r = parse_mul(lx);
    e = make_binary(k, e, r, t.line, t.col);
  }
}

static Expr *parse_range(Lexer *lx) {
  Expr *e = parse_add(lx);
  if (lx->tok.kind == TK_RANGE || lx->tok.kind == TK_RANGE_INCL) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *n = expr_new(EX_RANGE, t.line, t.col);
    n->u.range.a = e;
    n->u.range.b = parse_add(lx);
    n->u.range.inclusive = t.kind == TK_RANGE_INCL;
    return n;
  }
  return e;
}

static Expr *parse_cmp(Lexer *lx) {
  Expr *e = parse_range(lx);
  TokenKind k = lx->tok.kind;
  if (k == TK_ASSIGN) k = TK_EQ; /* single '=' is ez equality in expressions */
  if (k != TK_EQ && k != TK_NE && k != TK_LT && k != TK_LE && k != TK_GT && k != TK_GE)
    return e;
  Token t = lx->tok;
  lexer_next(lx);
  Expr *r = parse_range(lx);
  e = make_binary(k, e, r, t.line, t.col);
  TokenKind after = lx->tok.kind;
  if (after == TK_EQ || after == TK_ASSIGN || after == TK_NE || after == TK_LT ||
      after == TK_LE || after == TK_GT || after == TK_GE)
    fatal_at(lx->tok.line, lx->tok.col, "comparisons cannot be chained; use AND");
  return e;
}

static Expr *parse_not(Lexer *lx) {
  if (lx->tok.kind == TK_NOT) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *e = expr_new(EX_UNARY, t.line, t.col);
    e->u.unary.op = TK_NOT;
    e->u.unary.a = parse_not(lx);
    return e;
  }
  return parse_cmp(lx);
}

static Expr *parse_and(Lexer *lx) {
  Expr *e = parse_not(lx);
  while (lx->tok.kind == TK_AND) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *r = parse_not(lx);
    e = make_binary(TK_AND, e, r, t.line, t.col);
  }
  return e;
}

static Expr *parse_or(Lexer *lx) {
  Expr *e = parse_and(lx);
  while (lx->tok.kind == TK_OR) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *r = parse_and(lx);
    e = make_binary(TK_OR, e, r, t.line, t.col);
  }
  return e;
}

static Expr *parse_conditional(Lexer *lx) {
  Expr *e = parse_or(lx);
  if (lx->tok.kind == TK_QUESTION) {
    Token t = lx->tok;
    lexer_next(lx);
    Expr *n = expr_new(EX_TERNARY, t.line, t.col);
    n->u.ternary.cond = e;
    n->u.ternary.a = parse_expr(lx);
    expect(lx, TK_COLON, "':'");
    n->u.ternary.b = parse_conditional(lx);
    return n;
  }
  if (lx->tok.kind == TK_IF && lx->tok.line == lx->prev_line) {
    /* Python-style: a IF cond ELSE b. The same-line guard keeps a following
     * `if` statement (e.g. the body after a FOR header) from being read as
     * the ternary marker. */
    Token t = lx->tok;
    lexer_next(lx);
    Expr *n = expr_new(EX_TERNARY, t.line, t.col);
    n->u.ternary.a = e;
    n->u.ternary.cond = parse_or(lx);
    expect(lx, TK_OTHERWISE, "ELSE");
    n->u.ternary.b = parse_conditional(lx);
    return n;
  }
  return e;
}

static Expr *parse_expr(Lexer *lx) { return parse_conditional(lx); }

static Stmt *parse_stmt(Lexer *lx);

static Stmt **parse_body_until3(Lexer *lx, int *out_count, TokenKind stop1,
                                TokenKind stop2, TokenKind stop3) {
  int cap = 8, count = 0;
  Stmt **body = (Stmt **)xmalloc(sizeof(Stmt *) * (size_t)cap);
  for (;;) {
    while (lx->tok.kind == TK_SEMI) lexer_next(lx);
    if (lx->tok.kind == stop1) break;
    if (stop2 != TK_EOF && lx->tok.kind == stop2) break;
    if (stop3 != TK_EOF && lx->tok.kind == stop3) break;
    if (lx->tok.kind == TK_EOF)
      fatal_at(lx->tok.line, lx->tok.col, "expected %s but found end of file",
               token_name(stop1));
    if (count == cap) {
      cap *= 2;
      body = (Stmt **)xrealloc(body, sizeof(Stmt *) * (size_t)cap);
    }
    body[count++] = parse_stmt(lx);
  }
  *out_count = count;
  return body;
}

static Stmt **parse_body_until(Lexer *lx, int *out_count, TokenKind stop1, TokenKind stop2) {
  return parse_body_until3(lx, out_count, stop1, stop2, TK_EOF);
}

static Stmt **parse_body(Lexer *lx, int *out_count, bool stop_at_otherwise) {
  return parse_body_until(lx, out_count, TK_END,
                          stop_at_otherwise ? TK_OTHERWISE : TK_EOF);
}

/* Parse a block body in any terminator style. Returns 1 for a braced block
 * (the closing brace has been consumed), 0 for END style (END not yet
 * consumed) or colon style (a ':' marker followed by an END body). The
 * marker that introduces the body (THEN, TIMES, a header expression, ...)
 * has already been consumed, except that an optional THEN or ':' may still
 * be present. */
static Stmt **parse_block_body(Lexer *lx, int *out_count, bool stop_at_otherwise,
                               int *out_braced) {
  if (lx->tok.kind == TK_THEN || lx->tok.kind == TK_COLON) lexer_next(lx);
  if (lx->tok.kind == TK_LBRACE) {
    lexer_next(lx);
    Stmt **body = parse_body_until(lx, out_count, TK_RBRACE, TK_EOF);
    expect(lx, TK_RBRACE, "'}'");
    *out_braced = 1;
    return body;
  }
  *out_braced = 0;
  return parse_body(lx, out_count, stop_at_otherwise);
}

static void finish_block(Lexer *lx, int braced) {
  if (braced) {
    if (lx->tok.kind == TK_SEMI) lexer_next(lx);
  } else {
    expect(lx, TK_END, "END");
    expect(lx, TK_SEMI, "';'");
  }
}

static Stmt **single_stmt_body(Stmt *s) {
  Stmt **body = (Stmt **)xmalloc(sizeof(Stmt *));
  body[0] = s;
  return body;
}

/* `otherwise = first; rest...` — an else-if whose branch body continues with
 * more statements (the ez OTHERWISE body is a statement list, and its first
 * statement may itself be a WHEN). */
static Stmt **concat_stmt_body(Stmt *first, Stmt **rest, int rest_count,
                              int *out_count) {
  Stmt **body = (Stmt **)xmalloc(sizeof(Stmt *) * (size_t)(rest_count + 1));
  body[0] = first;
  for (int i = 0; i < rest_count; i++) body[i + 1] = rest[i];
  *out_count = rest_count + 1;
  return body;
}

static Stmt *parse_when_stmt(Lexer *lx, Token t) {
  lexer_next(lx); /* consume WHEN / ELIF */
  Stmt *s = stmt_new(ST_WHEN, t.line, t.col);
  s->u.when.cond = parse_expr(lx);
  int braced = 0;
  s->u.when.body = parse_block_body(lx, &s->u.when.body_count, true, &braced);
  if (braced) {
    if (lx->tok.kind == TK_OTHERWISE) {
      lexer_next(lx);
      if (lx->tok.kind == TK_WHEN || lx->tok.kind == TK_IF || lx->tok.kind == TK_ELIF) {
        Stmt *first = parse_stmt(lx);
        if (lx->tok.kind == TK_RBRACE || lx->tok.kind == TK_SEMI) {
          s->u.when.otherwise = single_stmt_body(first);
          s->u.when.otherwise_count = 1;
        } else {
          int rc = 0;
          Stmt **rest = parse_body_until(lx, &rc, TK_RBRACE, TK_EOF);
          s->u.when.otherwise =
              concat_stmt_body(first, rest, rc, &s->u.when.otherwise_count);
        }
      } else {
        int b2 = 0;
        s->u.when.otherwise =
            parse_block_body(lx, &s->u.when.otherwise_count, false, &b2);
        if (!b2)
          fatal_at(lx->tok.line, lx->tok.col,
                   "expected '{' after ELSE in a braced block");
      }
    } else if (lx->tok.kind == TK_ELIF) {
      s->u.when.otherwise = single_stmt_body(parse_when_stmt(lx, lx->tok));
      s->u.when.otherwise_count = 1;
    }
    if (lx->tok.kind == TK_SEMI) lexer_next(lx);
  } else {
    if (lx->tok.kind == TK_OTHERWISE) {
      lexer_next(lx);
      if (lx->tok.kind == TK_WHEN || lx->tok.kind == TK_IF || lx->tok.kind == TK_ELIF) {
        Stmt *first = parse_stmt(lx);
        int rc = 0;
        Stmt **rest = parse_body_until(lx, &rc, TK_END, TK_EOF);
        s->u.when.otherwise =
            concat_stmt_body(first, rest, rc, &s->u.when.otherwise_count);
      } else {
        int b2 = 0;
        s->u.when.otherwise =
            parse_block_body(lx, &s->u.when.otherwise_count, false, &b2);
        (void)b2;
      }
    } else if (lx->tok.kind == TK_ELIF) {
      s->u.when.otherwise = single_stmt_body(parse_when_stmt(lx, lx->tok));
      s->u.when.otherwise_count = 1;
    }
    expect(lx, TK_END, "END");
    expect(lx, TK_SEMI, "';'");
  }
  return s;
}

static Stmt *parse_stmt(Lexer *lx) {
  Token t = lx->tok;
  switch (t.kind) {
    case TK_SET: {
      lexer_next(lx);
      if (lx->tok.kind == TK_MUT) lexer_next(lx); /* Rust-style `let mut x` */
      char *root;
      if (lx->tok.kind == TK_SELF) {
        root = xstrdup("SELF");
        lexer_next(lx);
      } else {
        root = expect_ident(lx);
      }
      Expr *target = expr_new(EX_NAME, t.line, t.col);
      target->u.name = root;
      for (;;) {
        if (lx->tok.kind == TK_DOT) {
          lexer_next(lx);
          char *fname = expect_ident(lx);
          Expr *f = expr_new(EX_FIELD, t.line, t.col);
          f->u.field.recv = target;
          f->u.field.name = fname;
          target = f;
        } else if (lx->tok.kind == TK_LBRACKET) {
          Token bt = lx->tok;
          lexer_next(lx);
          Expr *ix = expr_new(EX_INDEX, bt.line, bt.col);
          ix->u.index.a = target;
          ix->u.index.index = parse_expr(lx);
          expect(lx, TK_RBRACKET, "']'");
          target = ix;
        } else {
          break;
        }
      }
      if (lx->tok.kind == TK_TO || lx->tok.kind == TK_ASSIGN) {
        lexer_next(lx);
      } else {
        fatal_at(lx->tok.line, lx->tok.col, "expected TO or '=' but found %s",
                 token_name(lx->tok.kind));
      }
      Expr *value = parse_expr(lx);
      expect(lx, TK_SEMI, "';'");
      if (target->kind == EX_NAME) {
        Stmt *s = stmt_new(ST_SET, t.line, t.col);
        s->u.set.name = target->u.name;
        s->u.set.value = value;
        return s;
      }
      if (target->kind == EX_INDEX) {
        Stmt *s = stmt_new(ST_SET_INDEX, t.line, t.col);
        s->u.set_index.target = target;
        s->u.set_index.value = value;
        return s;
      }
      Stmt *s = stmt_new(ST_SET_FIELD, t.line, t.col);
      s->u.set_field.target = target;
      s->u.set_field.value = value;
      return s;
    }
    case TK_SHOW: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_SHOW, t.line, t.col);
      int cap = 4;
      s->u.show.items = (Expr **)xmalloc(sizeof(Expr *) * (size_t)cap);
      s->u.show.count = 0;
      for (;;) {
        if (s->u.show.count == cap) {
          cap *= 2;
          s->u.show.items =
              (Expr **)xrealloc(s->u.show.items, sizeof(Expr *) * (size_t)cap);
        }
        s->u.show.items[s->u.show.count++] = parse_expr(lx);
        if (lx->tok.kind != TK_COMMA) break;
        lexer_next(lx);
      }
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_PRINT: {
      lexer_next(lx);
      if (lx->tok.kind == TK_BANG) lexer_next(lx); /* println!(...) */
      expect(lx, TK_LPAREN, "'('");
      Stmt *s = stmt_new(ST_SHOW, t.line, t.col);
      int cap = 4;
      s->u.show.items = (Expr **)xmalloc(sizeof(Expr *) * (size_t)cap);
      s->u.show.count = 0;
      if (lx->tok.kind != TK_RPAREN) {
        for (;;) {
          if (s->u.show.count == cap) {
            cap *= 2;
            s->u.show.items =
                (Expr **)xrealloc(s->u.show.items, sizeof(Expr *) * (size_t)cap);
          }
          s->u.show.items[s->u.show.count++] = parse_expr(lx);
          if (lx->tok.kind != TK_COMMA) break;
          lexer_next(lx);
        }
      }
      expect(lx, TK_RPAREN, "')'");
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_ASK: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_ASK, t.line, t.col);
      s->u.ask.prompt = parse_expr(lx);
      expect(lx, TK_INTO, "INTO");
      s->u.ask.name = expect_ident(lx);
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_WHEN:
    case TK_IF:
    case TK_ELIF:
      return parse_when_stmt(lx, t);
    case TK_REPEAT: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_REPEAT, t.line, t.col);
      s->u.repeat.count = parse_expr(lx);
      expect(lx, TK_TIMES, "TIMES");
      {
        int braced = 0;
        s->u.repeat.body =
            parse_block_body(lx, &s->u.repeat.body_count, false, &braced);
        finish_block(lx, braced);
      }
      return s;
    }
    case TK_WHILE: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_WHILE, t.line, t.col);
      s->u.whileloop.cond = parse_expr(lx);
      {
        int braced = 0;
        s->u.whileloop.body =
            parse_block_body(lx, &s->u.whileloop.body_count, false, &braced);
        finish_block(lx, braced);
      }
      return s;
    }
    case TK_FOR: {
      lexer_next(lx);
      if (lx->tok.kind == TK_EACH) lexer_next(lx);
      char *name = expect_ident(lx);
      if (lx->tok.kind == TK_IN) {
        lexer_next(lx);
        Stmt *s = stmt_new(ST_FORIN, t.line, t.col);
        s->u.forin.name = name;
        s->u.forin.list = parse_expr(lx);
        {
          int braced = 0;
          s->u.forin.body =
              parse_block_body(lx, &s->u.forin.body_count, false, &braced);
          finish_block(lx, braced);
        }
        return s;
      }
      Stmt *s = stmt_new(ST_FOR, t.line, t.col);
      s->u.forloop.name = name;
      expect(lx, TK_FROM, "FROM");
      s->u.forloop.from = parse_expr(lx);
      expect(lx, TK_TO, "TO");
      s->u.forloop.to = parse_expr(lx);
      {
        int braced = 0;
        s->u.forloop.body =
            parse_block_body(lx, &s->u.forloop.body_count, false, &braced);
        finish_block(lx, braced);
      }
      return s;
    }
    case TK_MAKE: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_MAKE, t.line, t.col);
      FuncDef *f = (FuncDef *)xmalloc(sizeof(FuncDef));
      memset(f, 0, sizeof(*f));
      char *first = expect_ident(lx);
      if (lx->tok.kind == TK_DOT) {
        lexer_next(lx);
        f->recv_name = first;
        f->name = expect_ident(lx);
      } else {
        f->name = first;
      }
      f->line = t.line;
      f->col = t.col;
      f->src = g_srcfile;

      if (lx->tok.kind == TK_LPAREN) {
        /* Rust/Python style: fn name(a: INTEGER, b: TEXT) -> TEXT { ... } */
        lexer_next(lx);
        int cap = 4;
        f->param_names = (char **)xmalloc(sizeof(char *) * (size_t)cap);
        f->param_types = (EzType *)xmalloc(sizeof(EzType) * (size_t)cap);
        f->param_obj_names = (char **)xmalloc(sizeof(char *) * (size_t)cap);
        f->param_annotated = (bool *)xmalloc(sizeof(bool) * (size_t)cap);
        if (lx->tok.kind != TK_RPAREN) {
          for (;;) {
            if (f->nparams == cap) {
              cap *= 2;
              f->param_names =
                  (char **)xrealloc(f->param_names, sizeof(char *) * (size_t)cap);
              f->param_types =
                  (EzType *)xrealloc(f->param_types, sizeof(EzType) * (size_t)cap);
              f->param_obj_names = (char **)xrealloc(f->param_obj_names,
                                                    sizeof(char *) * (size_t)cap);
              f->param_annotated =
                  (bool *)xrealloc(f->param_annotated, sizeof(bool) * (size_t)cap);
            }
            char *pname = expect_ident(lx);
            EzType pt = TY_UNKNOWN;
            char *pobj = NULL;
            bool annotated = false;
            if (lx->tok.kind == TK_COLON) {
              lexer_next(lx);
              pt = parse_type_ex_alias(lx, &pobj);
              annotated = true;
            } else if (is_type_token(lx->tok.kind)) {
              pt = parse_type_ex_alias(lx, &pobj);
              annotated = true;
            }
            int i = f->nparams++;
            f->param_names[i] = pname;
            f->param_types[i] = pt;
            f->param_obj_names[i] = pobj;
            f->param_annotated[i] = annotated;
            if (lx->tok.kind != TK_COMMA) break;
            lexer_next(lx);
            if (lx->tok.kind == TK_RPAREN) break;
          }
        }
        expect(lx, TK_RPAREN, "')'");
      }

      if (lx->tok.kind == TK_WITH) {
        lexer_next(lx);
        int cap = 4;
        f->param_names = (char **)xmalloc(sizeof(char *) * (size_t)cap);
        f->param_types = (EzType *)xmalloc(sizeof(EzType) * (size_t)cap);
        f->param_obj_names = (char **)xmalloc(sizeof(char *) * (size_t)cap);
        f->param_annotated = (bool *)xmalloc(sizeof(bool) * (size_t)cap);
        for (;;) {
          if (f->nparams == cap) {
            cap *= 2;
            f->param_names = (char **)xrealloc(f->param_names, sizeof(char *) * (size_t)cap);
            f->param_types = (EzType *)xrealloc(f->param_types, sizeof(EzType) * (size_t)cap);
            f->param_obj_names =
                (char **)xrealloc(f->param_obj_names, sizeof(char *) * (size_t)cap);
            f->param_annotated = (bool *)xrealloc(f->param_annotated, sizeof(bool) * (size_t)cap);
          }
          char *pname = expect_ident(lx);
          EzType pt = TY_UNKNOWN;
          char *pobj = NULL;
          bool annotated = false;
          if (is_type_token(lx->tok.kind)) {
            pt = parse_type_ex(lx, &pobj);
            annotated = true;
          }
          int i = f->nparams++;
          f->param_names[i] = pname;
          f->param_types[i] = pt;
          f->param_obj_names[i] = pobj;
          f->param_annotated[i] = annotated;
          if (lx->tok.kind != TK_COMMA) break;
          lexer_next(lx);
        }
      }

      if (lx->tok.kind == TK_AS) {
        lexer_next(lx);
        f->ret = parse_type_ex(lx, &f->ret_obj_name);
        f->ret_annotated = true;
      }

      if (lx->tok.kind == TK_ARROW) {
        lexer_next(lx);
        f->ret = parse_type_ex_alias(lx, &f->ret_obj_name);
        f->ret_annotated = true;
      }

      {
        int braced = 0;
        f->body = parse_block_body(lx, &f->body_count, false, &braced);
        finish_block(lx, braced);
      }
      s->u.make.func = f;
      return s;
    }
    case TK_GIVE: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_GIVE, t.line, t.col);
      s->u.give.value = parse_expr(lx);
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_DO: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_DO, t.line, t.col);
      s->u.do_.expr = parse_expr(lx);
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_ADD: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_ADD, t.line, t.col);
      s->u.add.value = parse_expr(lx);
      expect(lx, TK_TO, "TO");
      s->u.add.name = expect_ident(lx);
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_CREATE: {
      lexer_next(lx);
      if (lx->tok.kind == TK_TYPE) {
        lexer_next(lx);
        Stmt *s = stmt_new(ST_CREATE_TYPE, t.line, t.col);
        TypeDef *td = (TypeDef *)xmalloc(sizeof(TypeDef));
        memset(td, 0, sizeof(*td));
        td->name = expect_ident(lx);
        td->line = t.line;
        td->col = t.col;
        td->src = g_srcfile;
        expect(lx, TK_LPAREN, "'('");
        if (lx->tok.kind == TK_RPAREN)
          fatal_at(lx->tok.line, lx->tok.col, "a type needs at least one field");
        int fcap = 4;
        td->fields = (FieldDef *)xmalloc(sizeof(FieldDef) * (size_t)fcap);
        for (;;) {
          if (td->nfields == fcap) {
            fcap *= 2;
            td->fields =
                (FieldDef *)xrealloc(td->fields, sizeof(FieldDef) * (size_t)fcap);
          }
          char *fname = expect_ident(lx);
          if (lx->tok.kind == TK_LIST)
            fatal_at(lx->tok.line, lx->tok.col, "a field cannot be a list");
          EzType ft = parse_scalar_type(lx);
          td->fields[td->nfields].name = fname;
          td->fields[td->nfields].type = ft;
          td->fields[td->nfields].index = td->nfields;
          td->nfields++;
          if (lx->tok.kind != TK_COMMA) break;
          lexer_next(lx);
        }
        expect(lx, TK_RPAREN, "')'");
        expect(lx, TK_SEMI, "';'");
        s->u.create_type.type = td;
        return s;
      }
      expect(lx, TK_TABLE, "TABLE");
      Stmt *s = stmt_new(ST_CREATE, t.line, t.col);
      TableDef *td = (TableDef *)xmalloc(sizeof(TableDef));
      memset(td, 0, sizeof(*td));
      td->name = expect_ident(lx);
      td->line = t.line;
      td->col = t.col;
      td->src = g_srcfile;
      expect(lx, TK_LPAREN, "'('");
      if (lx->tok.kind == TK_RPAREN)
        fatal_at(lx->tok.line, lx->tok.col, "a table needs at least one column");
      int cap = 4;
      td->col_names = (char **)xmalloc(sizeof(char *) * (size_t)cap);
      td->col_types = (EzType *)xmalloc(sizeof(EzType) * (size_t)cap);
      for (;;) {
        if (td->ncols == cap) {
          cap *= 2;
          td->col_names = (char **)xrealloc(td->col_names, sizeof(char *) * (size_t)cap);
          td->col_types = (EzType *)xrealloc(td->col_types, sizeof(EzType) * (size_t)cap);
        }
        td->col_names[td->ncols] = expect_ident(lx);
        td->col_types[td->ncols] = parse_scalar_type(lx);
        td->ncols++;
        if (lx->tok.kind != TK_COMMA) break;
        lexer_next(lx);
      }
      expect(lx, TK_RPAREN, "')'");
      expect(lx, TK_SEMI, "';'");
      s->u.create.table = td;
      return s;
    }
    case TK_INSERT: {
      lexer_next(lx);
      expect(lx, TK_INTO, "INTO");
      Stmt *s = stmt_new(ST_INSERT, t.line, t.col);
      s->u.insert.table = expect_ident(lx);
      expect(lx, TK_VALUES, "VALUES");
      expect(lx, TK_LPAREN, "'('");
      int cap = 4;
      s->u.insert.values = (Expr **)xmalloc(sizeof(Expr *) * (size_t)cap);
      s->u.insert.nvalues = 0;
      if (lx->tok.kind != TK_RPAREN) {
        for (;;) {
          if (s->u.insert.nvalues == cap) {
            cap *= 2;
            s->u.insert.values =
                (Expr **)xrealloc(s->u.insert.values, sizeof(Expr *) * (size_t)cap);
          }
          s->u.insert.values[s->u.insert.nvalues++] = parse_expr(lx);
          if (lx->tok.kind != TK_COMMA) break;
          lexer_next(lx);
        }
      }
      expect(lx, TK_RPAREN, "')'");
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_SELECT: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_SELECT, t.line, t.col);
      if (lx->tok.kind == TK_STAR) {
        s->u.select.star = true;
        lexer_next(lx);
      } else if (lx->tok.kind == TK_COUNT) {
        lexer_next(lx);
        expect(lx, TK_LPAREN, "'('");
        expect(lx, TK_STAR, "'*'");
        expect(lx, TK_RPAREN, "')'");
        s->u.select.count_star = true;
      } else {
        int cap = 4;
        s->u.select.col_names = (char **)xmalloc(sizeof(char *) * (size_t)cap);
        s->u.select.ncols = 0;
        for (;;) {
          if (s->u.select.ncols == cap) {
            cap *= 2;
            s->u.select.col_names =
                (char **)xrealloc(s->u.select.col_names, sizeof(char *) * (size_t)cap);
          }
          s->u.select.col_names[s->u.select.ncols++] = expect_ident(lx);
          if (lx->tok.kind != TK_COMMA) break;
          lexer_next(lx);
        }
      }
      expect(lx, TK_FROM, "FROM");
      s->u.select.table = expect_ident(lx);
      if (lx->tok.kind == TK_WHERE) {
        lexer_next(lx);
        s->u.select.where = parse_expr(lx);
      }
      if (lx->tok.kind == TK_ORDER) {
        lexer_next(lx);
        expect(lx, TK_BY, "BY");
        s->u.select.order_col = expect_ident(lx);
        s->u.select.has_order = true;
        if (lx->tok.kind == TK_ASC) {
          lexer_next(lx);
        } else if (lx->tok.kind == TK_DESC) {
          s->u.select.order_desc = true;
          lexer_next(lx);
        }
      }
      if (lx->tok.kind == TK_LIMIT) {
        lexer_next(lx);
        s->u.select.limit = parse_expr(lx);
      }
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_USE: {
      lexer_next(lx);
      if (lx->tok.kind != TK_STR_LIT)
        fatal_at(lx->tok.line, lx->tok.col, "USE needs a file name string");
      Stmt *s = stmt_new(ST_USE, t.line, t.col);
      s->u.use.path = (char *)xmalloc(lx->tok.slen + 1);
      memcpy(s->u.use.path, lx->tok.sval, lx->tok.slen);
      s->u.use.path[lx->tok.slen] = '\0';
      lexer_next(lx);
      expect(lx, TK_SEMI, "';'");
      return s;
    }
    case TK_TRY: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_TRY, t.line, t.col);
      if (lx->tok.kind == TK_LBRACE) {
        lexer_next(lx);
        s->u.try_.body =
            parse_body_until(lx, &s->u.try_.body_count, TK_RBRACE, TK_EOF);
        expect(lx, TK_RBRACE, "'}'");
        expect(lx, TK_CATCH, "CATCH");
        s->u.try_.catch_name = expect_ident(lx);
        int braced = 0;
        s->u.try_.catch_body =
            parse_block_body(lx, &s->u.try_.catch_count, false, &braced);
        if (!braced)
          fatal_at(lx->tok.line, lx->tok.col,
                   "expected '{' after CATCH in a braced TRY block");
        if (lx->tok.kind == TK_SEMI) lexer_next(lx);
      } else {
        s->u.try_.body = parse_body_until(lx, &s->u.try_.body_count, TK_CATCH, TK_EOF);
        expect(lx, TK_CATCH, "CATCH");
        s->u.try_.catch_name = expect_ident(lx);
        s->u.try_.catch_body = parse_body(lx, &s->u.try_.catch_count, false);
        expect(lx, TK_END, "END");
        expect(lx, TK_SEMI, "';'");
      }
      return s;
    }
    case TK_MATCH: {
      lexer_next(lx);
      Stmt *s = stmt_new(ST_MATCH, t.line, t.col);
      s->u.match.value = parse_expr(lx);
      int cap = 4;
      s->u.match.arms = (MatchArm *)xmalloc(sizeof(MatchArm) * (size_t)cap);
      s->u.match.arm_count = 0;
      if (lx->tok.kind == TK_LBRACE) {
        /* Rust style: match x { 1 => { ... }, _ => { ... } } */
        lexer_next(lx);
        for (;;) {
          while (lx->tok.kind == TK_SEMI || lx->tok.kind == TK_COMMA) lexer_next(lx);
          if (lx->tok.kind == TK_RBRACE) break;
          if (lx->tok.kind == TK_EOF)
            fatal_at(lx->tok.line, lx->tok.col, "expected '}' but found end of file");
          if (s->u.match.arm_count == cap) {
            cap *= 2;
            s->u.match.arms =
                (MatchArm *)xrealloc(s->u.match.arms, sizeof(MatchArm) * (size_t)cap);
          }
          MatchArm *arm = &s->u.match.arms[s->u.match.arm_count];
          memset(arm, 0, sizeof(*arm));
          if (lx->tok.kind == TK_IDENT && strcmp(lx->tok.sval, "_") == 0) {
            lexer_next(lx);
            arm->is_default = true;
          } else {
            arm->pattern = parse_expr(lx);
          }
          expect(lx, TK_FAT_ARROW, "'=>'");
          int braced = 0;
          arm->body = parse_block_body(lx, &arm->body_count, false, &braced);
          if (!braced)
            fatal_at(lx->tok.line, lx->tok.col,
                     "expected '{' after '=>' in a braced MATCH");
          s->u.match.arm_count++;
        }
        expect(lx, TK_RBRACE, "'}'");
        if (lx->tok.kind == TK_SEMI) lexer_next(lx);
      } else {
        if (lx->tok.kind == TK_THEN || lx->tok.kind == TK_COLON) lexer_next(lx);
        for (;;) {
          while (lx->tok.kind == TK_SEMI) lexer_next(lx);
          if (lx->tok.kind == TK_END) break;
          if (lx->tok.kind == TK_EOF)
            fatal_at(lx->tok.line, lx->tok.col, "expected END but found end of file");
          if (s->u.match.arm_count == cap) {
            cap *= 2;
            s->u.match.arms =
                (MatchArm *)xrealloc(s->u.match.arms, sizeof(MatchArm) * (size_t)cap);
          }
          MatchArm *arm = &s->u.match.arms[s->u.match.arm_count];
          memset(arm, 0, sizeof(*arm));
          if (lx->tok.kind == TK_WHEN) {
            lexer_next(lx);
            arm->pattern = parse_expr(lx);
            if (lx->tok.kind == TK_THEN || lx->tok.kind == TK_COLON) lexer_next(lx);
          } else if (lx->tok.kind == TK_OTHERWISE) {
            lexer_next(lx);
            arm->is_default = true;
          } else if (lx->tok.kind == TK_IDENT && strcmp(lx->tok.sval, "_") == 0) {
            lexer_next(lx);
            arm->is_default = true;
          } else {
            fatal_at(lx->tok.line, lx->tok.col,
                     "expected WHEN or OTHERWISE in MATCH but found %s",
                     token_name(lx->tok.kind));
          }
          arm->body = parse_body_until3(lx, &arm->body_count, TK_WHEN, TK_OTHERWISE,
                                        TK_END);
          s->u.match.arm_count++;
        }
        expect(lx, TK_END, "END");
        expect(lx, TK_SEMI, "';'");
      }
      return s;
    }
    default: {
      if (t.kind == TK_IDENT || t.kind == TK_SELF) {
        Expr *e = parse_postfix(lx);
        if (lx->tok.kind == TK_ASSIGN) {
          lexer_next(lx);
          Expr *value = parse_expr(lx);
          expect(lx, TK_SEMI, "';'");
          if (e->kind == EX_NAME) {
            Stmt *s = stmt_new(ST_SET, t.line, t.col);
            s->u.set.name = e->u.name;
            s->u.set.value = value;
            return s;
          }
          if (e->kind == EX_INDEX) {
            Stmt *s = stmt_new(ST_SET_INDEX, t.line, t.col);
            s->u.set_index.target = e;
            s->u.set_index.value = value;
            return s;
          }
          if (e->kind == EX_FIELD) {
            Stmt *s = stmt_new(ST_SET_FIELD, t.line, t.col);
            s->u.set_field.target = e;
            s->u.set_field.value = value;
            return s;
          }
          fatal_at(t.line, t.col,
                   "expected a name, field or list element before '='");
        }
        if (e->kind == EX_CALL || e->kind == EX_METHOD) {
          Stmt *s = stmt_new(ST_DO, t.line, t.col);
          s->u.do_.expr = e;
          expect(lx, TK_SEMI, "';'");
          return s;
        }
      }
      fatal_at(t.line, t.col,
               "expected a statement (SET, SHOW, ASK, WHEN, REPEAT, WHILE, FOR, MAKE, GIVE, DO, "
               "ADD, CREATE, INSERT, SELECT, USE, TRY or MATCH) but found %s",
               token_name(t.kind));
    }
  }
}

Program *parse_program(Lexer *lx) {
  Program *p = (Program *)xmalloc(sizeof(Program));
  memset(p, 0, sizeof(*p));
  for (;;) {
    while (lx->tok.kind == TK_SEMI) lexer_next(lx);
    if (lx->tok.kind == TK_EOF) break;
    if (p->count == p->cap) {
      p->cap = p->cap ? p->cap * 2 : 8;
      p->stmts = (Stmt **)xrealloc(p->stmts, sizeof(Stmt *) * (size_t)p->cap);
    }
    p->stmts[p->count++] = parse_stmt(lx);
  }
  return p;
}
