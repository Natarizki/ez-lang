#include "ez.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
  const char *word;
  TokenKind kind;
} Keyword;

static const Keyword keywords[] = {
  {"SET", TK_SET},       {"TO", TK_TO},         {"SHOW", TK_SHOW},
  {"ASK", TK_ASK},       {"INTO", TK_INTO},     {"AND", TK_AND},
  {"OR", TK_OR},         {"NOT", TK_NOT},       {"DIV", TK_DIV},
  {"MOD", TK_MOD},       {"CAST", TK_CAST},     {"AS", TK_AS},
  {"INTEGER", TK_T_INTEGER}, {"DECIMAL", TK_T_DECIMAL},
  {"TEXT", TK_T_TEXT},   {"YESNO", TK_T_YESNO},
  {"TRUE", TK_TRUE},     {"FALSE", TK_FALSE},   {"YES", TK_YES},
  {"NO", TK_NO},         {"NOTHING", TK_NOTHING}, {"NULL", TK_NOTHING},
  {"WHEN", TK_WHEN},     {"THEN", TK_THEN},     {"OTHERWISE", TK_OTHERWISE},
  {"END", TK_END},       {"REPEAT", TK_REPEAT}, {"TIMES", TK_TIMES},
  {"WHILE", TK_WHILE},   {"FOR", TK_FOR},       {"EACH", TK_EACH},
  {"FROM", TK_FROM},     {"MAKE", TK_MAKE},     {"WITH", TK_WITH},
  {"GIVE", TK_GIVE},     {"DO", TK_DO},         {"ADD", TK_ADD},
  {"IN", TK_IN},         {"COUNT", TK_COUNT},   {"LIST", TK_LIST},
  {"OF", TK_OF},         {"CREATE", TK_CREATE}, {"TABLE", TK_TABLE},
  {"INSERT", TK_INSERT}, {"VALUES", TK_VALUES}, {"SELECT", TK_SELECT},
  {"WHERE", TK_WHERE},   {"ORDER", TK_ORDER},   {"BY", TK_BY},
  {"ASC", TK_ASC},       {"DESC", TK_DESC},     {"LIMIT", TK_LIMIT},
  {"ARGS", TK_ARGS},     {"USE", TK_USE},       {"TRY", TK_TRY},
  {"CATCH", TK_CATCH},   {"TYPE", TK_TYPE},     {"SELF", TK_SELF},
  /* Python/Rust pilot pair aliases (same kinds as the ez spellings) */
  {"LET", TK_SET},       {"FN", TK_MAKE},       {"DEF", TK_MAKE},
  {"IF", TK_IF},         {"ELSE", TK_OTHERWISE}, {"ELIF", TK_ELIF},
  {"MATCH", TK_MATCH},   {"RETURN", TK_GIVE},   {"EXCEPT", TK_CATCH},
  {"PRINT", TK_PRINT},   {"PRINTLN", TK_PRINT}, {"MUT", TK_MUT},
};

const char *token_name(TokenKind k) {
  switch (k) {
    case TK_EOF: return "end of file";
    case TK_IDENT: return "a name";
    case TK_INT_LIT: return "a whole number";
    case TK_DEC_LIT: return "a decimal number";
    case TK_STR_LIT: return "text";
    case TK_SET: return "SET";
    case TK_TO: return "TO";
    case TK_SHOW: return "SHOW";
    case TK_ASK: return "ASK";
    case TK_INTO: return "INTO";
    case TK_AND: return "AND";
    case TK_OR: return "OR";
    case TK_NOT: return "NOT";
    case TK_DIV: return "DIV";
    case TK_MOD: return "MOD";
    case TK_CAST: return "CAST";
    case TK_AS: return "AS";
    case TK_T_INTEGER: return "INTEGER";
    case TK_T_DECIMAL: return "DECIMAL";
    case TK_T_TEXT: return "TEXT";
    case TK_T_YESNO: return "YESNO";
    case TK_TRUE: return "TRUE";
    case TK_FALSE: return "FALSE";
    case TK_YES: return "YES";
    case TK_NO: return "NO";
    case TK_NOTHING: return "NOTHING";
    case TK_WHEN: return "WHEN";
    case TK_THEN: return "THEN";
    case TK_OTHERWISE: return "OTHERWISE";
    case TK_END: return "END";
    case TK_REPEAT: return "REPEAT";
    case TK_TIMES: return "TIMES";
    case TK_WHILE: return "WHILE";
    case TK_FOR: return "FOR";
    case TK_EACH: return "EACH";
    case TK_FROM: return "FROM";
    case TK_MAKE: return "MAKE";
    case TK_WITH: return "WITH";
    case TK_GIVE: return "GIVE";
    case TK_DO: return "DO";
    case TK_ADD: return "ADD";
    case TK_IN: return "IN";
    case TK_COUNT: return "COUNT";
    case TK_LIST: return "LIST";
    case TK_OF: return "OF";
    case TK_CREATE: return "CREATE";
    case TK_TABLE: return "TABLE";
    case TK_INSERT: return "INSERT";
    case TK_VALUES: return "VALUES";
    case TK_SELECT: return "SELECT";
    case TK_WHERE: return "WHERE";
    case TK_ORDER: return "ORDER";
    case TK_BY: return "BY";
    case TK_ASC: return "ASC";
    case TK_DESC: return "DESC";
    case TK_LIMIT: return "LIMIT";
    case TK_ARGS: return "ARGS";
    case TK_USE: return "USE";
    case TK_TRY: return "TRY";
    case TK_CATCH: return "CATCH";
    case TK_TYPE: return "TYPE";
    case TK_SELF: return "SELF";
    case TK_LBRACKET: return "[";
    case TK_RBRACKET: return "]";
    case TK_DOT: return ".";
    case TK_PLUS: return "+";
    case TK_MINUS: return "-";
    case TK_STAR: return "*";
    case TK_SLASH: return "/";
    case TK_PERCENT: return "%";
    case TK_EQ: return "==";
    case TK_NE: return "<>";
    case TK_LT: return "<";
    case TK_LE: return "<=";
    case TK_GT: return ">";
    case TK_GE: return ">=";
    case TK_LPAREN: return "(";
    case TK_RPAREN: return ")";
    case TK_COMMA: return ",";
    case TK_SEMI: return ";";
    case TK_ELIF: return "ELIF";
    case TK_IF: return "IF";
    case TK_MATCH: return "MATCH";
    case TK_PRINT: return "PRINT";
    case TK_MUT: return "MUT";
    case TK_LBRACE: return "{";
    case TK_RBRACE: return "}";
    case TK_COLON: return ":";
    case TK_ASSIGN: return "=";
    case TK_QUESTION: return "?";
    case TK_BANG: return "!";
    case TK_RANGE: return "..";
    case TK_RANGE_INCL: return "..=";
    case TK_ARROW: return "->";
    case TK_FAT_ARROW: return "=>";
  }
  return "?";
}

static void advance(Lexer *lx) {
  if (lx->src[lx->pos] == '\0') return;
  if (lx->src[lx->pos] == '\n') {
    lx->line++;
    lx->col = 1;
  } else {
    lx->col++;
  }
  lx->pos++;
}

static char peek(Lexer *lx) { return lx->src[lx->pos]; }
static char peek2(Lexer *lx) { return lx->src[lx->pos] ? lx->src[lx->pos + 1] : '\0'; }

static void skip_space(Lexer *lx) {
  for (;;) {
    char c = peek(lx);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      advance(lx);
      continue;
    }
    if (c == '-' && peek2(lx) == '-') {
      while (peek(lx) && peek(lx) != '\n') advance(lx);
      continue;
    }
    if (c == '/' && peek2(lx) == '/') {
      while (peek(lx) && peek(lx) != '\n') advance(lx);
      continue;
    }
    if (c == '#') {
      while (peek(lx) && peek(lx) != '\n') advance(lx);
      continue;
    }
    if (c == '/' && peek2(lx) == '*') {
      int line = lx->line, col = lx->col;
      advance(lx);
      advance(lx);
      while (peek(lx) && !(peek(lx) == '*' && peek2(lx) == '/')) advance(lx);
      if (!peek(lx)) fatal_at(line, col, "unterminated comment");
      advance(lx);
      advance(lx);
      continue;
    }
    break;
  }
}

static void lex_ident(Lexer *lx) {
  int line = lx->line, col = lx->col;
  size_t start = lx->pos;
  while (isalnum((unsigned char)peek(lx)) || peek(lx) == '_') advance(lx);
  size_t len = lx->pos - start;
  const char *text = lx->src + start;

  for (size_t i = 0; i < sizeof(keywords) / sizeof(keywords[0]); i++) {
    size_t kwlen = strlen(keywords[i].word);
    if (kwlen == len && strncasecmp(text, keywords[i].word, len) == 0) {
      lx->tok.kind = keywords[i].kind;
      lx->tok.line = line;
      lx->tok.col = col;
      lx->tok.sval = NULL;
      lx->tok.slen = 0;
      return;
    }
  }

  char *name = (char *)xmalloc(len + 1);
  memcpy(name, text, len);
  name[len] = '\0';
  lx->tok.kind = TK_IDENT;
  lx->tok.line = line;
  lx->tok.col = col;
  lx->tok.sval = name;
  lx->tok.slen = len;
}

static void lex_number(Lexer *lx) {
  int line = lx->line, col = lx->col;
  size_t start = lx->pos;
  bool is_dec = false;

  if (peek(lx) == '.') {
    is_dec = true;
    advance(lx);
  }
  while (isdigit((unsigned char)peek(lx))) advance(lx);
  if (!is_dec && peek(lx) == '.' && peek2(lx) != '.') {
    is_dec = true;
    advance(lx);
    if (!isdigit((unsigned char)peek(lx)))
      fatal_at(lx->line, lx->col, "expected a digit after '.'");
    while (isdigit((unsigned char)peek(lx))) advance(lx);
  }
  if (peek(lx) == 'e' || peek(lx) == 'E') {
    is_dec = true;
    advance(lx);
    if (peek(lx) == '+' || peek(lx) == '-') advance(lx);
    if (!isdigit((unsigned char)peek(lx)))
      fatal_at(lx->line, lx->col, "expected a digit in the exponent");
    while (isdigit((unsigned char)peek(lx))) advance(lx);
  }
  if (isalnum((unsigned char)peek(lx)) || peek(lx) == '_')
    fatal_at(lx->line, lx->col, "unexpected character after a number");

  size_t len = lx->pos - start;
  char *tmp = (char *)xmalloc(len + 1);
  memcpy(tmp, lx->src + start, len);
  tmp[len] = '\0';

  lx->tok.line = line;
  lx->tok.col = col;
  lx->tok.sval = NULL;
  lx->tok.slen = 0;

  if (is_dec) {
    errno = 0;
    lx->tok.dval = strtod(tmp, NULL);
    if (errno == ERANGE) fatal_at(line, col, "decimal number is out of range");
    lx->tok.kind = TK_DEC_LIT;
  } else {
    errno = 0;
    lx->tok.ival = strtoll(tmp, NULL, 10);
    if (errno == ERANGE) fatal_at(line, col, "whole number is out of range");
    lx->tok.kind = TK_INT_LIT;
  }
  free(tmp);
}

static void lex_string(Lexer *lx) {
  int line = lx->line, col = lx->col;
  char quote = peek(lx);
  advance(lx);

  Buf b;
  buf_init(&b);
  for (;;) {
    char c = peek(lx);
    if (!c) fatal_at(line, col, "unterminated text literal");
    if (c == '\n') fatal_at(line, col, "unterminated text literal");
    if (c == quote) {
      advance(lx);
      break;
    }
    if (c == '\\') {
      advance(lx);
      char e = peek(lx);
      if (!e) fatal_at(line, col, "unterminated text literal");
      switch (e) {
        case 'n': buf_addn(&b, "\n", 1); break;
        case 't': buf_addn(&b, "\t", 1); break;
        case 'r': buf_addn(&b, "\r", 1); break;
        case '\\': buf_addn(&b, "\\", 1); break;
        case '\'': buf_addn(&b, "'", 1); break;
        case '"': buf_addn(&b, "\"", 1); break;
        case '0': buf_addn(&b, "\0", 1); break;
        default:
          fatal_at(lx->line, lx->col, "unknown escape '\\%c'", e);
      }
      advance(lx);
      continue;
    }
    buf_addn(&b, &c, 1);
    advance(lx);
  }

  size_t len = 0;
  char *decoded = buf_take(&b, &len);
  lx->tok.kind = TK_STR_LIT;
  lx->tok.line = line;
  lx->tok.col = col;
  lx->tok.sval = decoded;
  lx->tok.slen = len;
}

void lexer_next(Lexer *lx) {
  lx->prev_line = lx->tok.line;
  skip_space(lx);
  int line = lx->line, col = lx->col;
  lx->tok.line = line;
  lx->tok.col = col;
  lx->tok.sval = NULL;
  lx->tok.slen = 0;

  char c = peek(lx);
  if (!c) {
    lx->tok.kind = TK_EOF;
    return;
  }

  if (isalpha((unsigned char)c) || c == '_') {
    lex_ident(lx);
    return;
  }
  if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)peek2(lx)))) {
    lex_number(lx);
    return;
  }
  if (c == '\'' || c == '"') {
    lex_string(lx);
    return;
  }

  advance(lx);
  switch (c) {
    case '+': lx->tok.kind = TK_PLUS; break;
    case '-':
      if (peek(lx) == '>') {
        advance(lx);
        lx->tok.kind = TK_ARROW;
      } else {
        lx->tok.kind = TK_MINUS;
      }
      break;
    case '*': lx->tok.kind = TK_STAR; break;
    case '/': lx->tok.kind = TK_SLASH; break;
    case '%': lx->tok.kind = TK_PERCENT; break;
    case '(': lx->tok.kind = TK_LPAREN; break;
    case ')': lx->tok.kind = TK_RPAREN; break;
    case '[': lx->tok.kind = TK_LBRACKET; break;
    case ']': lx->tok.kind = TK_RBRACKET; break;
    case '{': lx->tok.kind = TK_LBRACE; break;
    case '}': lx->tok.kind = TK_RBRACE; break;
    case ',': lx->tok.kind = TK_COMMA; break;
    case ';': lx->tok.kind = TK_SEMI; break;
    case ':':
      if (peek(lx) == '=') {
        advance(lx);
        lx->tok.kind = TK_ASSIGN;
      } else {
        lx->tok.kind = TK_COLON;
      }
      break;
    case '?': lx->tok.kind = TK_QUESTION; break;
    case '.':
      if (peek(lx) == '.') {
        advance(lx);
        if (peek(lx) == '=') {
          advance(lx);
          lx->tok.kind = TK_RANGE_INCL;
        } else {
          lx->tok.kind = TK_RANGE;
        }
      } else {
        lx->tok.kind = TK_DOT;
      }
      break;
    case '=':
      if (peek(lx) == '=') {
        advance(lx);
        lx->tok.kind = TK_EQ;
      } else if (peek(lx) == '>') {
        advance(lx);
        lx->tok.kind = TK_FAT_ARROW;
      } else {
        lx->tok.kind = TK_ASSIGN;
      }
      break;
    case '!':
      if (peek(lx) == '=') {
        advance(lx);
        lx->tok.kind = TK_NE;
      } else {
        lx->tok.kind = TK_BANG;
      }
      break;
    case '<':
      if (peek(lx) == '=') {
        advance(lx);
        lx->tok.kind = TK_LE;
      } else if (peek(lx) == '>') {
        advance(lx);
        lx->tok.kind = TK_NE;
      } else {
        lx->tok.kind = TK_LT;
      }
      break;
    case '>':
      if (peek(lx) == '=') {
        advance(lx);
        lx->tok.kind = TK_GE;
      } else {
        lx->tok.kind = TK_GT;
      }
      break;
    case '&':
    case '|':
      fatal_at(line, col, "use AND / OR for logic");
      break;
    default:
      fatal_at(line, col, "unexpected character '%c'", c);
  }
}

void lexer_init(Lexer *lx, const char *src) {
  lx->src = src;
  lx->len = strlen(src);
  lx->pos = 0;
  lx->line = 1;
  lx->col = 1;
  lexer_next(lx);
}
