#ifndef EZ_H
#define EZ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define EZ_VERSION "0.9.0"

/* ---------- shared utilities ---------- */

extern const char *g_source;
extern const char *g_file;

typedef struct {
  char *path;
  char *source;
  size_t len;
} SrcFile;

extern SrcFile *g_srcfile;
void src_activate(SrcFile *sf);

void fatal_at(int line, int col, const char *fmt, ...) __attribute__((noreturn));

typedef struct {
  char *data;
  size_t len;
  size_t cap;
} Buf;

void buf_init(Buf *b);
void buf_add(Buf *b, const char *s);
void buf_addn(Buf *b, const char *s, size_t n);
void buf_addf(Buf *b, const char *fmt, ...);
char *buf_take(Buf *b, size_t *out_len);
void buf_free(Buf *b);

char *read_file(const char *path, size_t *out_len);
void write_file(const char *path, const char *data, size_t len);
bool write_file_if_changed(const char *path, const char *data, size_t len);
void mkdir_p(const char *path);
char *path_join(const char *a, const char *b);
char *path_basename_noext(const char *path);
uint64_t hash64(const void *data, size_t len);
char *shell_quote(const char *s);
char *xstrdup(const char *s);
void *xmalloc(size_t n);
void *xrealloc(void *p, size_t n);
char *str_printf(const char *fmt, ...);
int name_distance(const char *a, const char *b);

/* ---------- tokens ---------- */

typedef enum {
  TK_EOF = 0,
  TK_IDENT,
  TK_INT_LIT,
  TK_DEC_LIT,
  TK_STR_LIT,
  TK_SET,
  TK_TO,
  TK_SHOW,
  TK_ASK,
  TK_INTO,
  TK_AND,
  TK_OR,
  TK_NOT,
  TK_DIV,
  TK_MOD,
  TK_CAST,
  TK_AS,
  TK_T_INTEGER,
  TK_T_DECIMAL,
  TK_T_TEXT,
  TK_T_YESNO,
  TK_TRUE,
  TK_FALSE,
  TK_YES,
  TK_NO,
  TK_NOTHING,
  TK_WHEN,
  TK_THEN,
  TK_OTHERWISE,
  TK_END,
  TK_REPEAT,
  TK_TIMES,
  TK_WHILE,
  TK_FOR,
  TK_EACH,
  TK_FROM,
  TK_MAKE,
  TK_WITH,
  TK_GIVE,
  TK_DO,
  TK_ADD,
  TK_IN,
  TK_COUNT,
  TK_LIST,
  TK_OF,
  TK_CREATE,
  TK_TABLE,
  TK_INSERT,
  TK_VALUES,
  TK_SELECT,
  TK_WHERE,
  TK_ORDER,
  TK_BY,
  TK_ASC,
  TK_DESC,
  TK_LIMIT,
  TK_ARGS,
  TK_USE,
  TK_TRY,
  TK_CATCH,
  TK_TYPE,
  TK_SELF,
  TK_LBRACKET,
  TK_RBRACKET,
  TK_DOT,
  TK_PLUS,
  TK_MINUS,
  TK_STAR,
  TK_SLASH,
  TK_PERCENT,
  TK_EQ,
  TK_NE,
  TK_LT,
  TK_LE,
  TK_GT,
  TK_GE,
  TK_LPAREN,
  TK_RPAREN,
  TK_COMMA,
  TK_SEMI,
  /* Python/Rust pilot pair aliases and punctuation */
  TK_ELIF,
  TK_IF,
  TK_MATCH,
  TK_PRINT,
  TK_MUT,
  TK_LBRACE,
  TK_RBRACE,
  TK_COLON,
  TK_ASSIGN,
  TK_QUESTION,
  TK_BANG,
  TK_RANGE,
  TK_RANGE_INCL,
  TK_ARROW,
  TK_FAT_ARROW
} TokenKind;

typedef struct {
  TokenKind kind;
  int line;
  int col;
  char *sval;
  size_t slen;
  int64_t ival;
  double dval;
} Token;

typedef struct {
  const char *src;
  size_t len;
  size_t pos;
  int line;
  int col;
  int prev_line;
  Token tok;
} Lexer;

void lexer_init(Lexer *lx, const char *src);
void lexer_next(Lexer *lx);
const char *token_name(TokenKind k);

/* ---------- types / scopes ---------- */

typedef enum {
  TY_UNKNOWN = 0,
  TY_INT,
  TY_DEC,
  TY_TEXT,
  TY_BOOL,
  TY_NOTHING,
  TY_LIST_INT,
  TY_LIST_DEC,
  TY_LIST_TEXT,
  TY_LIST_BOOL,
  TY_LIST_NOTHING,
  TY_LIST_UNKNOWN,
  TY_OBJECT
} EzType;

const char *type_name(EzType t);
bool is_list_type(EzType t);
EzType list_elem_type(EzType t);
EzType list_type_of(EzType t);

typedef struct TypeDef TypeDef;

typedef struct FieldDef {
  char *name;
  EzType type;
  int index;
} FieldDef;

struct TypeDef {
  char *name;
  char *cname;
  int nfields;
  FieldDef *fields;
  int line;
  int col;
  SrcFile *src;
};

typedef struct Scope Scope;

typedef struct Var {
  char *name;
  char *cname;
  EzType type;
  TypeDef *obj;
  bool initialized;
  bool declared;
  bool is_param;
  bool ask_target;
  int line;
  int id;
  Scope *scope;
  SrcFile *src;
} Var;

struct Scope {
  Scope *parent;
  Var **vars;
  int count;
  int cap;
};

/* ---------- AST ---------- */

typedef enum {
  BI_NONE = 0,
  BI_LEN,
  BI_UPPER,
  BI_LOWER,
  BI_TRIM,
  BI_SUBSTR,
  BI_CONTAINS,
  BI_REPLACE,
  BI_ABS,
  BI_SQRT,
  BI_POW,
  BI_FLOOR,
  BI_CEIL,
  BI_ROUND,
  BI_MIN,
  BI_MAX,
  BI_READ_FILE,
  BI_WRITE_FILE,
  BI_APPEND_FILE,
  BI_WRITE_BYTES,
  BI_SIN,
  BI_COS,
  BI_TAN,
  BI_ASIN,
  BI_ACOS,
  BI_ATAN,
  BI_ATAN2,
  BI_PI,
  BI_RANDOM,
  BI_RANDOM_INT,
  BI_RANGE,
  BI_APPEND,
  BI_LENANY
} Builtin;

typedef enum {
  EX_INT,
  EX_DEC,
  EX_STR,
  EX_BOOL,
  EX_NOTHING,
  EX_NAME,
  EX_UNARY,
  EX_BINARY,
  EX_CAST,
  EX_CALL,
  EX_LIST,
  EX_INDEX,
  EX_COUNT,
  EX_ARGS,
  EX_FIELD,
  EX_METHOD,
  EX_TERNARY,
  EX_RANGE
} ExprKind;

typedef struct Expr Expr;
typedef struct Stmt Stmt;
typedef struct FuncDef FuncDef;
typedef struct TableDef TableDef;

struct Expr {
  ExprKind kind;
  EzType type;
  TypeDef *obj;
  int line;
  int col;
  Var *var;
  bool is_column;
  int col_index;
  SrcFile *src;
  union {
    int64_t ival;
    double dval;
    struct { char *data; size_t len; } str;
    bool bval;
    char *name;
    struct { TokenKind op; Expr *a; } unary;
    struct { TokenKind op; Expr *a; Expr *b; } binary;
    struct { Expr *a; EzType to; } cast;
    struct { char *name; Expr **args; int argc; FuncDef *func; int builtin; TypeDef *ctor; } call;
    struct { Expr **items; int count; } list;
    struct { Expr *a; Expr *index; } index;
    struct { Expr *a; } count;
    struct { Expr *recv; char *name; FieldDef *field; } field;
    struct { Expr *recv; char *name; Expr **args; int argc; FuncDef *func; } method;
    struct { Expr *cond; Expr *a; Expr *b; } ternary;
    struct { Expr *a; Expr *b; bool inclusive; } range;
  } u;
};

typedef enum {
  ST_SET,
  ST_SHOW,
  ST_ASK,
  ST_WHEN,
  ST_REPEAT,
  ST_WHILE,
  ST_FOR,
  ST_FORIN,
  ST_MAKE,
  ST_GIVE,
  ST_DO,
  ST_ADD,
  ST_CREATE,
  ST_INSERT,
  ST_SELECT,
  ST_USE,
  ST_TRY,
  ST_SET_FIELD,
  ST_SET_INDEX,
  ST_CREATE_TYPE,
  ST_MATCH
} StmtKind;

typedef struct MatchArm {
  Expr *pattern;
  bool is_default;
  Stmt **body;
  int body_count;
  Scope *scope;
} MatchArm;

struct Stmt {
  StmtKind kind;
  int line;
  int col;
  SrcFile *src;
  union {
    struct { char *name; Var *var; Expr *value; } set;
    struct { Expr **items; int count; } show;
    struct { Expr *prompt; char *name; Var *var; } ask;
    struct {
      Expr *cond;
      Stmt **body;
      int body_count;
      Stmt **otherwise;
      int otherwise_count;
      Scope *then_scope;
      Scope *otherwise_scope;
    } when;
    struct { Expr *count; Stmt **body; int body_count; Scope *body_scope; } repeat;
    struct { Expr *cond; Stmt **body; int body_count; Scope *body_scope; } whileloop;
    struct {
      char *name;
      Var *var;
      Expr *from;
      Expr *to;
      Stmt **body;
      int body_count;
      Scope *body_scope;
    } forloop;
    struct {
      char *name;
      Var *var;
      Expr *list;
      Stmt **body;
      int body_count;
      Scope *body_scope;
    } forin;
    struct { FuncDef *func; } make;
    struct { Expr *value; } give;
    struct { Expr *expr; } do_;
    struct { char *name; Var *var; Expr *value; } add;
    struct { TableDef *table; } create;
    struct {
      char *table;
      TableDef *table_def;
      Expr **values;
      int nvalues;
    } insert;
    struct {
      char *table;
      TableDef *table_def;
      char **col_names;
      int ncols;
      int *col_indices;
      bool star;
      bool count_star;
      Expr *where;
      char *order_col;
      int order_index;
      bool order_desc;
      bool has_order;
      Expr *limit;
    } select;
    struct { char *path; } use;
    struct {
      Stmt **body;
      int body_count;
      Scope *body_scope;
      char *catch_name;
      Var *catch_var;
      Stmt **catch_body;
      int catch_count;
      Scope *catch_scope;
    } try_;
    struct { Expr *target; Expr *value; } set_field;
    struct { Expr *target; Expr *value; } set_index;
    struct { TypeDef *type; } create_type;
    struct { Expr *value; MatchArm *arms; int arm_count; } match;
  } u;
};

struct FuncDef {
  char *name;
  char *cname;
  int line;
  int col;
  int nparams;
  char **param_names;
  EzType *param_types;
  char **param_obj_names;
  TypeDef **param_objs;
  bool *param_annotated;
  Var **params;
  EzType ret;
  TypeDef *ret_obj;
  char *ret_obj_name;
  char *recv_name;
  TypeDef *recv;
  Var *self_var;
  bool ret_annotated;
  bool has_give;
  Stmt **body;
  int body_count;
  Scope *scope;
  int id;
  SrcFile *src;
};

struct TableDef {
  char *name;
  char *cname;
  int ncols;
  char **col_names;
  EzType *col_types;
  int line;
  int col;
  SrcFile *src;
};

typedef struct {
  Stmt **stmts;
  int count;
  int cap;
} Program;

typedef struct {
  Scope *global_scope;
  FuncDef **funcs;
  int func_count;
  int func_cap;
  Var **all_vars;
  int var_count;
  int var_cap;
  TableDef **tables;
  int table_count;
  int table_cap;
  TypeDef **types;
  int type_count;
  int type_cap;
} ProgramInfo;

Program *parse_program(Lexer *lx);
void check_program(Program *p, ProgramInfo *info);
char *generate_c(Program *p, ProgramInfo *info, const char *file);

#endif
