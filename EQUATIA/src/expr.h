#ifndef EXPR_H
#define EXPR_H

#include <stdbool.h>
#include <stdint.h>

#define NSLOT 53
#define SLOT_X 23
#define SLOT_Y 24
#define SLOT_T 19
#define SLOT_R 17
#define SLOT_THETA 52

#define BIT(s) ((uint64_t)1 << (s))

enum {
    N_NUM, N_VAR, N_NEG, N_ADD, N_SUB, N_MUL, N_DIV, N_POW, N_F1, N_F2, N_FN, N_UFN,
    N_PIECE, N_CMP, N_AND, N_SUM, N_PROD, N_INT, N_DERIV, N_DERIV2, N_FACT, N_TUPLE, N_LIST
};

enum { R_LT, R_GT, R_LE, R_GE, R_EQ, R_NE };

enum {
    K_EMPTY, K_NOTE, K_FUNC, K_PARAM, K_COMPUTED, K_EXPLICIT, K_EXPLICIT_X, K_IMPLICIT,
    K_INEQ, K_PARAMETRIC, K_POLAR, K_POINT, K_POINTS, K_VALUE, K_ERROR
};

typedef struct Node Node;

struct Node {
    int op;
    int aux;
    int fn;
    double val;
    Node *a, *b, *c;
    Node **args;
};

typedef struct Chunk Chunk;
typedef struct Extra Extra;

typedef struct {
    Chunk *chunks;
    Extra *extras;
} Arena;

typedef struct {
    int kind;
    Node *a, *b;
    int nrel;
    Node *chain[6];
    int rel[5];
    Node *restrict_;
    int slot;
    int nargs;
    int argslot[2];
    uint64_t used;
    uint64_t used_restrict;
    char err[112];
    Arena arena;
} Parsed;

typedef struct {
    int nargs;
    int arg[2];
    Node *body;
    bool defined;
} FnDef;

typedef struct {
    double v[NSLOT];
    bool defined[NSLOT];
    FnDef fn[NSLOT];
    bool deg;
    int depth;
} Env;

extern Env env;

typedef struct {
    const char *name;
    int arity;
    int trig;
    const char *help;
} BuiltinInfo;

int builtin_count(void);
const BuiltinInfo *builtin_info(int i);

double ev(const Node *n);
bool parse_row(const char *text, Parsed *out);
void parsed_free(Parsed *p);
void expr_normalize(const char *src, char *dst, int cap);
bool expr_prescan(const char *text, int *kind, int *slot, int *nargs, int *argslot);
bool parse_single(const char *text, Node **root, Arena *ar, uint64_t *used, char *err);
double eval_text(const char *text, char *err);
bool node_uses(const Node *n, int slot);
int slot_of_letter(int ch);
char letter_of_slot(int slot);
double fn_integrate(const Node *body, double a, double b);
double fn_deriv_at(const Node *body, double x);
double fn_gamma(double x);
double nCr(double n, double k);
double fn_gcd(double a, double b);

#endif
