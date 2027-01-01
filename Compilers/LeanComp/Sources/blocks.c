// ----------------------------------------------------------------------------
// steps 1 and 2: the blocks, and each run symbolically ------------------------
// ----------------------------------------------------------------------------

#include "../Headers/blocks.h"

#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/processor.h"
#include "../Headers/rotate.h"
#include "../Headers/util.h"
#include "../Headers/messages.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int i_op(int i) {
    return (int)(imem[i] >> NBOPER);
}

static int i_x(int i) {
    return (int)(imem[i] & ((1u << NBOPER) - 1));
}

_Noreturn static void refuse(int i) {
    char path[2048];
    snprintf(path, sizeof path, "%s/%s.sv", prdir, prname);
    fatal(MSG_LEAN_ERR_UNSUPPORTED, MNE[i_op(i)], i, path);
}

void make_blocks(void) {
    char *lead = zalloc((size_t)MINSTS + 1);
    char *seen = zalloc((size_t)MINSTS + 1);
    int *work = zalloc(((size_t)MINSTS + 1) * sizeof *work), nw = 0, i, b;

    // the instructions the program reaches, and where a block starts
    lead[0] = 1;
    work[nw++] = 0;
    while (nw > 0) {
        i = work[--nw];
        while (i < MINSTS && !seen[i]) {
            int op = i_op(i), x = i_x(i);
            seen[i] = 1;
            if (op >= NOPCODES) {
                fatal(MSG_LEAN_ERR_OPCODE, i, op);
            }
            if (op == JMP || op == JIZ || op == JNZ || op == CAL) {
                if (x < MINSTS) {
                    lead[x] = 1;
                    work[nw++] = x;
                }
                if (i + 1 < MINSTS) {
                    lead[i + 1] = 1;
                }
                if (op == JMP) {
                    break;
                }
            }
            if (op == RET) {
                if (i + 1 < MINSTS) {
                    lead[i + 1] = 1;
                }
                break;
            }
            i++;
        }
    }
    blk_at = zalloc((size_t)MINSTS * sizeof *blk_at);
    for (i = 0; i < MINSTS; i++) {
        blk_at[i] = -1;
    }
    for (i = 0; i < MINSTS; i++) {
        if (seen[i] && (lead[i] || i == 0 || !seen[i - 1])) {
            nblk++;
        }
    }
    blks = zalloc((size_t)nblk * sizeof *blks);
    b = -1;
    for (i = 0; i < MINSTS; i++) {
        if (!seen[i]) {
            continue;
        }
        if (lead[i] || i == 0 || !seen[i - 1]) {
            b++;
            blks[b].first = i;
            blk_at[i] = b;
            blks[b].reach = 1;
        }
        blks[b].last = i;
    }
    free(lead);
    free(seen);
    free(work);
}

// by data address: the node a scalar holds now (valid when cur_stamp is the block's)
static int *cur_val;
static int *cur_stamp;
static int *arr_ver; // by array: writes so far in the block
static int *arr_vstamp;
static int *arr_lastw; // by array: the last write's effect in the block (-1)
static int acc_now, acc_in;
static int *sstk, nsstk, csstk, npop_in;

// The arguments of a call. The program pushes them and the function's first
// block stores each in its parameter: here the caller writes the parameter
// itself, and that word never goes through the stack. By block: the variables
// its words of the stack are for (by how far below the top; -1: the word
// comes on the stack), how many, and the one the accumulator is for (-1); by
// a block that calls: the block whose parameters it writes (-1: none).
int **par_x, *par_n, *par_acc, *par_of;
static int npop_all; // the pops of this block so far, those words included

static int get_acc(void) {
    if (acc_now < 0) {
        if (par_acc && par_acc[cur_blk] >= 0) {
            return acc_now = new_node(K_VAR, 0, -1, -1, (u64)par_acc[cur_blk], -1, 0);
        }
        if (acc_in < 0) {
            acc_in = new_node(K_ACCIN, 0, -1, -1, 0, -1, 0);
        }
        acc_now = acc_in;
    }
    return acc_now;
}

static void s_push(int n) {
    if (nsstk == csstk) {
        csstk = csstk ? 2 * csstk : 64;
        sstk = xgrow(sstk, (size_t)csstk * sizeof *sstk);
    }
    sstk[nsstk++] = n;
}

static int s_pop(void) {
    if (nsstk > 0) {
        return sstk[--nsstk];
    }
    if (par_x && npop_all < par_n[cur_blk] && par_x[cur_blk][npop_all] >= 0) {
        return new_node(K_VAR, 0, -1, -1, (u64)par_x[cur_blk][npop_all++], -1, 0);
    }
    npop_all++;
    return new_node(K_STKIN, 0, -1, -1, (u64)npop_in++, -1, 0);
}

static int a_ver(int a) {
    if (arr_vstamp[a] != cur_blk) {
        arr_vstamp[a] = cur_blk;
        arr_ver[a] = 0;
        arr_lastw[a] = -1;
    }
    return arr_ver[a];
}

static int scalar_rd(int x) {
    if (cur_stamp[x] == cur_blk) {
        return cur_val[x];
    }
    if (!v_written[x]) {
        return n_const(x < MDATAS ? dmem[x] : 0);
    }
    return new_node(K_VAR, 0, -1, -1, (u64)x, -1, 0);
}

static void scalar_wr(int x, int n, int ins) {
    cur_stamp[x] = cur_blk;
    cur_val[x] = n;
    new_eff(E_VARW, x, -1, n, ins);
}

// the word at index node idx of array a, as the block has left it
static int a_read(int a, int idx) {
    int v = a_ver(a);
    if (rot_dir && rot_dir[a]) {
        idx = n_op2(ADD, idx, scalar_rd(base_var(a)));
    }
    // the word the block's last write put there
    if (arr_lastw[a] >= 0 && effs[arr_lastw[a]].idx == idx) {
        return effs[arr_lastw[a]].val;
    }
    arrs[a].used = 1;
    return new_node(K_ARD, 0, idx, -1, 0, a, v);
}

static void a_write(int a, int idx, int val, int ins) {
    (void)a_ver(a);
    if (rot_dir && rot_dir[a]) {
        idx = n_op2(ADD, idx, scalar_rd(base_var(a)));
    }
    arrs[a].used = 1;
    new_eff(E_AWR, a, idx, val, ins);
    arr_lastw[a] = neff - 1;
    arr_ver[a]++;
}

// The array instruction i's operand x is in (-1: a scalar). The operand of
// an instruction with a constant offset may be past its array's last word
// (LDI_V x 3, the index going from -3 up), where the next array starts:
// data_map.txt says which array the instruction names
static int cur_ins;

static int arr_at(int x) {
    if (cur_ins >= 0 && base_of[cur_ins] >= 0) {
        return arr_of[base_of[cur_ins]];
    }
    return (x < MDATAS) ? arr_of[x] : -1;
}

// the array an indirect instruction i with base x reaches (-1: none): with a
// number for a base (a pointer), the memory of the words a pointer reaches
static int arr_ind(int i, int x) {
    int k;
    for (k = 0; k < n_ptr; k++) {
        if (ptr_ins[k] == i) {
            return narr - 1;
        }
    }
    cur_ins = i;
    return arr_at(x);
}

// the word at data address x
static int rd(int x) {
    int a = arr_at(x);
    if (a >= 0) {
        return a_read(a, n_const((u64)(x - arrs[a].base)));
    }
    if (x >= MDATAS) {
        return n_const(0);
    }
    return scalar_rd(x);
}

static void wr(int x, int n, int ins) {
    int a = arr_at(x);
    if (a >= 0) {
        a_write(a, n_const((u64)(x - arrs[a].base)), n, ins);
        return;
    }
    if (x >= MDATAS) {
        return;
    }
    scalar_wr(x, n, ins);
}

// the array an indirect instruction with base x reaches, and its index node
// from the index the program computed
static int ind(int i, int x, int idx, int *arr) {
    int a = arr_ind(i, x), off;
    if (a < 0) {
        fatal(MSG_LEAN_ERR_POINTER, i, MNE[i_op(i)], x);
    }
    off = x - arrs[a].base;
    *arr = a;
    return (off == 0) ? idx : n_op2(ADD, n_const((u64)off), idx);
}

// before the blocks are run, for the first time or again: no node, no effect
void start_run(void) {
    int i, b, words = MDATAS + narr + 2;
    if (!cur_val) {
        cur_val = zalloc((size_t)words * sizeof *cur_val);
        cur_stamp = zalloc((size_t)words * sizeof *cur_stamp);
        arr_ver = zalloc(((size_t)narr + 1) * sizeof *arr_ver);
        arr_vstamp = zalloc(((size_t)narr + 1) * sizeof *arr_vstamp);
        arr_lastw = zalloc(((size_t)narr + 1) * sizeof *arr_lastw);
    }
    nnode = 0;
    neff = 0;
    for (i = 0; i < words; i++) {
        cur_stamp[i] = -1;
    }
    for (i = 0; i <= narr; i++) {
        arr_vstamp[i] = -1;
    }
    for (b = 0; b < nblk; b++) {
        free(blks[b].push);
        blks[b].push = NULL;
    }
}

void run_block(int b) {
    Blk *B = &blks[b];
    int i, a, base, n, arr;
    int dv_a = -1, dv_b = -1, dv_k = 0; // the division started and not read yet

    cur_blk = b;
    B->n0 = nnode;
    B->e0 = neff;
    acc_now = -1;
    acc_in = -1;
    nsstk = 0;
    npop_in = 0;
    npop_all = 0;
    B->term = T_FALL;
    B->target = -1;
    B->cond = -1;
    B->next = (B->last + 1 < MINSTS) ? blk_at[B->last + 1] : -1;

    // the loop that shifted an array: the base moves, the loop's variable
    // gets the value the loop left in it, and the block after comes next
    if (rot_arr && rot_arr[b] >= 0) {
        int bv = base_var(rot_arr[b]);
        cur_ins = -1;
        scalar_wr(bv, n_op2(ADD, scalar_rd(bv), n_const(rot_dir[rot_arr[b]] < 0 ? MASK : 1)),
                  B->first);
        scalar_wr(rot_k[b], n_const(rot_final[b]), B->first);
        B->term = T_JMP;
        B->target = rot_exit[b];
        B->accin = -1;
        B->accout = -2;
        B->npop = 0;
        B->npush = 0;
        B->push = zalloc(sizeof *B->push);
        B->n1 = nnode;
        B->e1 = neff;
        return;
    }

    for (i = B->first; i <= B->last; i++) {
        int op = i_op(i), x = i_x(i);
        cur_ins = i;
        switch (op) {
        case NOP:
            break;
        case LOD:
            acc_now = rd(x);
            break;
        case P_LOD:
            s_push(get_acc());
            acc_now = rd(x);
            break;
        case LDI:
            n = ind(i, x, get_acc(), &arr);
            acc_now = a_read(arr, n);
            break;
        case ILI:
            n = ind(i, x, n_op1(O_FFTREV, get_acc()), &arr);
            acc_now = a_read(arr, n);
            break;
        case SET:
            wr(x, get_acc(), i);
            break;
        case SET_P:
            wr(x, get_acc(), i);
            acc_now = s_pop();
            break;
        case STI:
            a = s_pop();
            n = ind(i, x, a, &arr);
            a_write(arr, n, get_acc(), i);
            break;
        case ISI:
            a = s_pop();
            n = ind(i, x, n_op1(O_FFTREV, a), &arr);
            a_write(arr, n, get_acc(), i);
            break;
        case PSH:
            s_push(get_acc());
            break;
        case POP:
            acc_now = s_pop();
            break;
        case INN:
        case P_INN:
        case F_INN:
        case PF_INN:
            if (op == P_INN || op == PF_INN) {
                s_push(get_acc());
            }
            acc_now = new_node(K_IN, 0, -1, -1, (u64)x, -1, 0);
            new_eff(E_IN, x, -1, acc_now, i);
            if (op == F_INN || op == PF_INN) {
                acc_now = n_op1(I2F, acc_now);
            }
            break;
        // a division starts here and is read by QUO, REM or F_QUO, a few
        // words on in the same block (the compilers' sequence, #113)
        case DIV:
        case MOD:
            dv_a = rd(x);
            dv_b = get_acc();
            dv_k = 1;
            break;
        case S_DIV:
        case S_MOD:
            dv_a = s_pop();
            dv_b = get_acc();
            dv_k = 1;
            break;
        case F_DIV:
            dv_a = rd(x);
            dv_b = get_acc();
            dv_k = 2;
            break;
        case SF_DIV:
            dv_a = s_pop();
            dv_b = get_acc();
            dv_k = 2;
            break;
        case QUO:
        case REM:
        case F_QUO:
            if (dv_k != ((op == F_QUO) ? 2 : 1)) {
                refuse(i);
            }
            acc_now = n_op2(op == QUO ? O_QUO : op == REM ? O_REM : O_FQUO, dv_a, dv_b);
            dv_k = 0;
            break;
        case OUT:
            new_eff(E_OUT, x, -1, get_acc(), i);
            break;
        // the links (docs/design/toma-and-cade-links.md): TOM k offers the
        // accumulator and waits until the partner takes it, CAD k waits for
        // a word and takes it
        // the bursts (docs/design/burst.md): N words of an array to or from
        // a port, a word a clock; N comes off the stack and the accumulator
        // has the array's address, which has to be one the program wrote
        case BOT:
        case BIN:
        case TMB:
        case CDB: {
            int cnt = s_pop(), ptr = get_acc(), ad;
            int wr = (op == BIN || op == CDB);
            if (nodes[ptr].k != K_CONST || nodes[ptr].val >= (u64)MDATAS ||
                arr_of[ad = (int)nodes[ptr].val] < 0) {
                refuse(i);
            }
            if (op == TMB && (x >= 64 || !BIT(TOMS, x) || !PIN_TMB)) {
                refuse(i);
            }
            if (op == CDB && (x >= 64 || !BIT(CADS, x) || !PIN_CDB)) {
                refuse(i);
            }
            arr = arr_of[ad];
            (void)a_ver(arr);
            arrs[arr].used = 1;
            new_eff(op == BOT   ? E_BOT
                    : op == BIN ? E_BIN
                    : op == TMB ? E_TMB
                                : E_CDB,
                    x, n_const((u64)(ad - arrs[arr].base)), cnt, i);
            effs[neff - 1].arr = arr;
            if (wr) {
                // the accumulator ends with the last word read (the address, if there was none)
                acc_now = new_node(K_BWORD, 0, -1, -1, (u64)ad, -1, 0);
                effs[neff - 1].aux = acc_now;
                arrs[arr].written = 1;
                arr_ver[arr]++;
                arr_lastw[arr] = -1;
            }
            break;
        }
        case TOM:
            if (x >= 64 || !BIT(TOMS, x)) {
                refuse(i);
            }
            new_eff(E_TOM, x, -1, get_acc(), i);
            break;
        case CAD:
            if (x >= 64 || !BIT(CADS, x)) {
                refuse(i);
            }
            acc_now = new_node(K_CAD, 0, -1, -1, (u64)x, -1, 0);
            new_eff(E_CAD, x, -1, acc_now, i);
            break;
        case JMP:
            B->term = T_JMP;
            B->target = blk_at[x];
            break;
        case JIZ:
        case JNZ:
            B->term = T_COND;
            B->target = blk_at[x];
            B->cond = get_acc();
            B->condz = (op == JIZ);
            break;
        case CAL:
            B->term = T_CALL;
            B->target = blk_at[x];
            break;
        case RET:
            B->term = T_RET;
            break;
        case INC:
        case P_INC:
            if (op == P_INC) {
                s_push(get_acc());
            }
            acc_now = n_op2(ADD, rd(x), n_const(1));
            wr(x, acc_now, i);
            break;
        default:
            switch (op_form(op, &base)) {
            case F_BIN_M:
                n = rd(x);
                acc_now = n_op2(base, n, get_acc());
                break;
            case F_BIN_S:
                a = s_pop();
                acc_now = n_op2(base, a, get_acc());
                break;
            case F_UN_A:
                acc_now = n_op1(base, get_acc());
                break;
            case F_UN_M:
                acc_now = n_op1(base, rd(x));
                break;
            case F_UN_PM:
                s_push(get_acc());
                acc_now = n_op1(base, rd(x));
                break;
            default:
                refuse(i);
            }
        }
    }
    if (par_of && par_of[b] >= 0) {
        // the arguments of this call, each into its parameter
        int f = par_of[b], p, top = nsstk, keep = 0;
        int *arg = zalloc((size_t)(par_n[f] + 1) * sizeof *arg),
            ac = (par_acc[f] >= 0) ? get_acc() : -1;
        for (p = 0; p < par_n[f]; p++) {
            if (par_x[f][p] >= 0) {
                arg[p] = sstk[top - 1 - p];
                sstk[top - 1 - p] = -1;
            }
        }
        for (p = 0; p < top; p++) {
            if (sstk[p] >= 0) {
                sstk[keep++] = sstk[p];
            }
        }
        nsstk = keep;
        for (p = 0; p < par_n[f]; p++) {
            if (par_x[f][p] >= 0) {
                scalar_wr(par_x[f][p], arg[p], B->last);
            }
        }
        if (ac >= 0) {
            scalar_wr(par_acc[f], ac, B->last);
        }
        free(arg);
    }
    if (dv_k) {
        refuse(B->last); // a division read in another block
    }
    if (B->term == T_FALL && B->next < 0) {
        B->term = T_JMP;
        B->target = b;
    } // past the end: stay
    if (B->term != T_FALL && B->term != T_RET && B->target < 0) {
        B->target = b; // a jump to no instruction
    }
    if ((B->term == T_COND || B->term == T_CALL) && B->next < 0) {
        B->next = b;
    }
    B->accin = acc_in;
    B->accout = (acc_now < 0) ? acc_in : acc_now;
    if (acc_now < 0) {
        B->accout = -2; // the block never touched the accumulator
    }
    B->npop = npop_in;
    B->npush = nsstk;
    B->push = zalloc((size_t)nsstk * sizeof *B->push);
    memcpy(B->push, sstk, (size_t)nsstk * sizeof *B->push);
    B->n1 = nnode;
    B->e1 = neff;
}

// which scalars the reachable program writes and reads
void scan_data(void) {
    int b, i, base;
    v_written = zalloc((size_t)MDATAS + (size_t)narr +
                       2); // the data words, then a base per array (base_var)
    v_read = zalloc((size_t)MDATAS + (size_t)narr + 2);
    for (b = 0; b < nblk; b++) {
        for (i = blks[b].first; i <= blks[b].last; i++) {
            int op = i_op(i), x = i_x(i), f, a;
            if (op == STI || op == ISI) {
                a = arr_ind(i, x);
                if (a >= 0) {
                    arrs[a].written = 1;
                }
                continue;
            }
            cur_ins = i;
            a = arr_at(x);
            if (a < 0 && x >= MDATAS) {
                continue;
            }
            switch (op) {
            case SET:
            case SET_P:
                if (a >= 0) {
                    arrs[a].written = 1;
                } else {
                    v_written[x] = 1;
                }
                break;
            case DIV:
            case MOD:
            case S_DIV:
            case S_MOD:
                HAS_IDIV = 1;
                if ((op == DIV || op == MOD) && a < 0) {
                    v_read[x] = 1;
                }
                break;
            case F_DIV:
                if (a < 0) {
                    v_read[x] = 1;
                }
                break;
            case INC:
            case P_INC:
                if (a >= 0) {
                    arrs[a].written = 1;
                } else {
                    v_written[x] = 1;
                    v_read[x] = 1;
                }
                break;
            case LOD:
            case P_LOD:
                if (a < 0) {
                    v_read[x] = 1;
                }
                break;
            default:
                f = op_form(op, &base);
                if ((f == F_BIN_M || f == F_UN_M || f == F_UN_PM) && a < 0) {
                    v_read[x] = 1;
                }
            }
        }
    }
}
