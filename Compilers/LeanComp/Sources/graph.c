// ----------------------------------------------------------------------------
// the program as a graph: nodes, effects, blocks ------------------------------
// ----------------------------------------------------------------------------

#include "../Headers/graph.h"

#include "../Headers/isa.h"
#include "../Headers/processor.h"
#include "../Headers/util.h"

#include <string.h>

Node *nodes;
int nnode;
static int cnode;
Eff *effs;
int neff;
static int ceff;
Blk *blks;
int nblk;
int *blk_at;
int cur_blk;

int new_node(int k, int op, int a, int b, u64 val, int arr, int ver) {
    int i;
    Node *n;
    if (k != K_IN && k != K_CAD && k != K_BWORD) {
        for (i = blks[cur_blk].n0; i < nnode; i++) {
            n = &nodes[i];
            if (n->k == k && n->op == op && n->a == a && n->b == b && n->val == val &&
                n->arr == arr && n->ver == ver) {
                return i;
            }
        }
    }
    if (nnode == cnode) {
        cnode = cnode ? 2 * cnode : 1024;
        nodes = xgrow(nodes, (size_t)cnode * sizeof *nodes);
    }
    n = &nodes[nnode];
    memset(n, 0, sizeof *n);
    n->k = k;
    n->op = op;
    n->a = a;
    n->b = b;
    n->val = val;
    n->arr = arr;
    n->ver = ver;
    n->alias = -1;
    return nnode++;
}

int n_const(u64 w) {
    return new_node(K_CONST, 0, -1, -1, w & MASK, -1, 0);
}

int is_const(int n, u64 v) {
    return nodes[n].k == K_CONST && nodes[n].val == (v & MASK);
}

// a is the memory word or the stack's top, b the accumulator
int n_op2(int op, int a, int b) {
    if (ula_code(op, NULL, NULL)) {
        return new_node(K_OP2, op, a, b, 0, -1, 0);
    }
    if (nodes[a].k == K_CONST && nodes[b].k == K_CONST) {
        return n_const(fold2(op, nodes[a].val, nodes[b].val));
    }
    switch (op) {
    case ADD:
    case ORR:
    case XOR:
        if (is_const(a, 0)) {
            return b;
        }
        if (is_const(b, 0)) {
            return a;
        }
        break;
    case MLT:
        if (is_const(a, 1)) {
            return b;
        }
        if (is_const(b, 1)) {
            return a;
        }
        if (is_const(a, 0) || is_const(b, 0)) {
            return n_const(0);
        }
        break;
    case AND:
        if (is_const(a, 0) || is_const(b, 0)) {
            return n_const(0);
        }
        break;
    case SHL:
    case SHR:
    case SRS:
        if (is_const(b, 0)) {
            return a;
        }
        break;
    }
    // a + b and b + a are one node
    if ((op == ADD || op == MLT || op == AND || op == ORR || op == XOR || op == EQU || op == LAN ||
         op == LOR || op == MLH) &&
        a > b) {
        int t = a;
        a = b;
        b = t;
    }
    return new_node(K_OP2, op, a, b, 0, -1, 0);
}

int n_op1(int op, int x) {
    if (ula_code(op, NULL, NULL)) {
        return new_node(K_OP1, op, x, -1, 0, -1, 0);
    }
    if (nodes[x].k == K_CONST) {
        return n_const(fold1(op, nodes[x].val));
    }
    if (op == NRM && NUGAIN == 1) {
        return x;
    }
    return new_node(K_OP1, op, x, -1, 0, -1, 0);
}

void new_eff(int k, int at, int idx, int val, int ins) {
    Eff *e;
    if (neff == ceff) {
        ceff = ceff ? 2 * ceff : 1024;
        effs = xgrow(effs, (size_t)ceff * sizeof *effs);
    }
    e = &effs[neff++];
    memset(e, 0, sizeof *e);
    e->k = k;
    e->at = at;
    e->idx = idx;
    e->val = val;
    e->pos = nnode;
    e->ins = ins;
}
