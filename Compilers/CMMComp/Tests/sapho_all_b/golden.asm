NOP
#PRNAME sapho_all_b
#NUBITS 32
#NDSTAC 8
#SDEPTH 8
#NUIOIN 1
#NUIOOU 2
#NBMANT 23
#NBEXPO 8
#NUGAIN 128
#FFTSIZ 3
#FROUND 2
#array ia 1 8
#array fa 2 8
#SHARE main_k main_z
#SHARE __aux_var main_w
#SHARE __aux_var1 main_t
#SHARE __aux_var2 main_fx
#SHARE __dk0_main main_y
#SHARE twice_v main_w
#SHARE diff_b main_w
#SHARE diff_a main_t
#SHARE __sqrt_num main_w
#SHARE __exp_x main_w
#SHARE __exp_q main_t
#SHARE __exp_n main_t
#SHARE __exp_r main_w
#SHARE __log_x main_t
#SHARE __log_e main_w
#SHARE __log_ne main_fx
#SHARE __log_m main_t
#SHARE __log_t1 main_fx
#SHARE __log_u main_t
#SHARE __log_w main_fx
#SHARE __log_lm main_t
@main LOD 0
SET main_z
SET main_t
@__Lwh1 LOD main_t
P_LOD 3
MLT main_t
ADD 1
STI ia
INC main_t
LES 7
JIZ __Lwh1
@__Lwh1end LOD 8
P_LEA ia
TMB 0
LOD 8
P_LEA ia
CDB 0
LOD 0
SET main_t
@__Lwh2 LOD main_t
LDI ia
P_LOD main_t
ADD 1
S_XOR
JIZ __Lif1else
LOD 32768
SET main_z
@__Lif1else INC main_t
LES 7
JIZ __Lwh2
@__Lwh2end LOD 8
P_LEA ia
TMB 1
LOD 8
P_LEA ia
CDB 1
LOD 0
SET main_t
@__Lwh3 LOD main_t
LDI ia
P_LOD main_t
ADD 11
S_XOR
JIZ __Lif2else
LOD 32768
SET main_z
@__Lif2else INC main_t
LES 7
JIZ __Lwh3
@__Lwh3end LOD 77
TOM 1
CAD 1
XOR 99
JIZ __Lif3else
LOD 32768
SET main_z
@__Lif3else LOD main_z
SET lerr
#ITRAD
@__Lwh4 LOD 0
SET s
SET main_w
SET_V ia 3
CAD 2
SET main_k
INN 0
SET main_x
XOR main_k
JIZ __Lif4else
LOD s
ADD 4096
SET s
@__Lif4else F_INN 0
SET main_fx
LOD main_x
GRE 5
JIZ __Lif5else
LOD main_x
ADD 8
SET main_x
@__Lif5else LOD main_fx
F_GRE 5.0
JIZ __Lif6else
LOD main_fx
F_ADD 8.0
SET main_fx
@__Lif6else LOD main_x
ADD -4
SET main_y
NEG_M main_x
SET main_z
LOD main_fx
F_MLT 0.5
SET main_fy
LOD main_fx
F_SU1 10.0
SET main_fz
LOD main_x
ADD main_y
SET main_t
ADD s
SET s
LOD main_x
MLT main_y
SET main_t
ADD s
SET s
LOD main_y
DIV main_z
NOP
NOP
NOP
QUO
SET main_t
ADD s
SET s
LOD main_y
MOD main_z
NOP
NOP
NOP
REM
SET main_t
ADD s
SET s
LOD main_y
AND main_x
SET main_t
ADD s
SET s
LOD main_y
ORR main_x
SET main_t
ADD s
SET s
LOD main_y
XOR main_x
SET main_t
ADD s
SET s
LOD main_y
LAN main_x
SET main_t
ADD s
SET s
LOD main_w
LOR main_x
SET main_t
ADD s
SET s
LOD main_y
SHL main_x
SET main_t
ADD s
SET s
LOD main_y
SHR main_z
SET main_t
ADD s
SET s
LOD main_y
SRS main_z
SET main_t
ADD s
SET s
LOD main_z
SGN main_y
SET main_t
ADD s
SET s
LOD main_y
MLH main_z
SET main_t
ADD s
SET s
LOD main_y
LES main_x
JIZ __Lif7else
INC s
@__Lif7else LOD main_y
GRE main_x
JIZ __Lif8else
LOD s
ADD 2
SET s
@__Lif8else LOD main_y
EQU main_x
JIZ __Lif9else
LOD s
ADD 4
SET s
@__Lif9else LOD main_y
MLT 2
ADD main_x
ADD 1
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD 2
S_MLT
SET main_t
ADD s
SET s
LOD main_z
ADD -1
P_LOD main_y
ADD 1
S_DIV
NOP
NOP
NOP
QUO
SET main_t
ADD s
SET s
LOD main_z
ADD -1
P_LOD main_y
ADD 1
S_MOD
NOP
NOP
NOP
REM
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD 2
S_AND
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD 2
S_ORR
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD 2
S_XOR
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD -3
S_LAN
SET main_t
ADD s
SET s
LOD main_x
ADD -7
P_LOD main_y
ADD 2
S_LOR
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD -1
S_SHL
SET main_t
ADD s
SET s
LOD main_z
ADD -1
P_LOD main_y
ADD -1
S_SHR
SET main_t
ADD s
SET s
LOD main_z
ADD -1
P_LOD main_y
ADD -1
S_SRS
SET main_t
ADD s
SET s
LOD main_y
ADD 1
P_LOD main_z
ADD -1
S_SGN
SET main_t
ADD s
SET s
LOD main_z
ADD -1
P_LOD main_y
ADD 2
S_MLH
SET main_t
ADD s
SET s
LOD main_x
ADD 1
P_LOD main_y
ADD 2
S_LES
JIZ __Lif10else
LOD s
ADD 8
SET s
@__Lif10else LOD main_x
ADD 1
P_LOD main_y
ADD 2
S_GRE
JIZ __Lif11else
LOD s
ADD 16
SET s
@__Lif11else LOD main_x
ADD 1
P_LOD main_y
ADD 5
S_EQU
JIZ __Lif12else
LOD s
ADD 32
SET s
@__Lif12else LOD main_x
ADD main_y
NEG
SET main_t
ADD s
SET s
NEG_M main_x
SET main_t
ADD s
SET s
NEG_M main_x
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
LOD main_z
ADD -1
ABS
SET main_t
ADD s
SET s
ABS_M main_z
SET main_t
ADD s
SET s
ABS_M main_z
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
LOD main_z
ADD -1
PST
SET main_t
ADD s
SET s
PST_M main_x
SET main_t
ADD s
SET s
PST_M main_z
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
LOD main_x
MLT 1000
NRM
SET main_t
ADD s
SET s
NRM_M main_z
SET main_t
ADD s
SET s
NRM_M main_x
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
LOD main_x
ADD main_y
INV
SET main_t
ADD s
SET s
INV_M main_x
SET main_t
ADD s
SET s
INV_M main_x
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
LOD main_x
ADD -7
LIN
SET main_t
ADD s
SET s
LIN_M main_x
SET main_t
ADD s
SET s
LIN_M main_x
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
LOD main_y
MLT 2
P_NEG_M main_x
NEG
S_ADD
SET main_t
NEG_M main_x
ADD main_t
P_LOD main_y
ADD main_y
S_XOR
JIZ __Lif13else
LOD s
ADD 4096
SET s
@__Lif13else LOD main_y
MLT 2
P_ABS_M main_z
NEG
S_ADD
SET main_t
ABS_M main_z
ADD main_t
P_LOD main_y
ADD main_y
S_XOR
JIZ __Lif14else
LOD s
ADD 4096
SET s
@__Lif14else LOD main_y
MLT 2
P_PST_M main_z
NEG
S_ADD
SET main_t
PST_M main_z
ADD main_t
P_LOD main_y
ADD main_y
S_XOR
JIZ __Lif15else
LOD s
ADD 4096
SET s
@__Lif15else LOD main_y
MLT 2
P_NRM_M main_x
NEG
S_ADD
SET main_t
NRM_M main_x
ADD main_t
P_LOD main_y
ADD main_y
S_XOR
JIZ __Lif16else
LOD s
ADD 4096
SET s
@__Lif16else LOD main_y
MLT 2
P_INV_M main_x
NEG
S_ADD
SET main_t
INV_M main_x
ADD main_t
P_LOD main_y
ADD main_y
S_XOR
JIZ __Lif17else
LOD s
ADD 4096
SET s
@__Lif17else LOD main_y
MLT 2
P_LIN_M main_x
NEG
S_ADD
SET main_t
LIN_M main_x
ADD main_t
P_LOD main_y
ADD main_y
S_XOR
JIZ __Lif18else
LOD s
ADD 4096
SET s
@__Lif18else LOD main_fx
F_ADD main_fy
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_MLT main_fy
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_DIV main_fx
NOP
NOP
NOP
F_QUO
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_SU1 main_fy
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fz
F_SGN main_fy
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_ADD 1.0
P_LOD main_fy
F_MLT 2.0
SF_ADD
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_ADD 1.0
P_LOD main_fy
F_ADD 2.0
SF_MLT
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_ADD 1.0
P_LOD main_fy
F_ADD 2.0
SF_DIV
NOP
NOP
NOP
F_QUO
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_ADD 1.0
P_LOD main_fy
F_ADD 2.0
SF_SU2
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_MLT 2.0
F_SU2 main_fy
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
P_LOD main_fz
F_SU1 1.0
SF_SGN
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_GRE main_fy
JIZ __Lif19else
LOD s
ADD 64
SET s
@__Lif19else LOD main_fx
F_LES main_fy
JIZ __Lif20else
LOD s
ADD 128
SET s
@__Lif20else LOD main_fx
F_ADD 1.0
P_LOD main_fy
F_ADD 2.0
SF_LES
JIZ __Lif21else
LOD s
ADD 256
SET s
@__Lif21else LOD main_fx
F_ADD 1.0
P_LOD main_fy
F_ADD 2.0
SF_GRE
JIZ __Lif22else
LOD s
ADD 512
SET s
@__Lif22else LOD main_fx
F_ADD main_fy
F_NEG
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
F_NEG_M main_fx
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
PF_NEG_M main_fx
SF_SU2
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fz
F_SU1 1.0
F_ABS
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
F_ABS_M main_fz
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
PF_ABS_M main_fz
SF_SU2
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fz
F_SU1 1.0
F_PST
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
F_PST_M main_fx
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
PF_PST_M main_fz
SF_SU2
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_x
ADD main_y
I2F
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
I2F_M main_x
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
P_I2F_M main_x
SF_SU2
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
P_I2F_M main_x
SF_SU1
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_fx
F_ADD main_fy
F2I
SET main_t
ADD s
SET s
F2I_M main_fy
SET main_t
ADD s
SET s
LOD main_y
ADD 1
I2F
F_SU1 main_fy
F2I
SET main_t
ADD s
SET s
LOD main_fy
AND 8388607
LIN
NEG
ADD main_y
ADD 1
SET main_t
ADD s
SET s
F2I_M main_fy
LDI ia
P_F2I_M main_fy
LDI ia
NEG
S_ADD
SET main_t
ADD s
SET s
LOD main_y
ADD 1
P_INN 0
NEG
S_ADD
SET main_t
ADD s
SET s
LOD main_fy
F_ADD 1.0
PF_INN 0
SF_SU2
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD 7
AND main_y
P_LOD main_x
STI ia
SET main_t
ADD s
SET s
LOD 7
AND main_y
P_LOD main_z
ISI ia
LOD 7
AND main_y
ILI ia
SET main_t
ADD s
SET s
LOD 7
AND main_y
P_LOD main_fx
STI fa
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_x
CAL twice
SET main_t
ADD s
SET s
LOD main_x
P_LOD main_y
CAL diff
SET main_t
ADD s
SET s
LOD 2.0
P_LOD 1.0
P_LOD 1.0
P_LOD 0.0
SET_P __aux_var
SET_P __aux_var1
SET_P __aux_var2
F_ADD __aux_var1
P_LOD __aux_var2
F_ADD __aux_var
POP
F2I
LDI ia
SET main_t
ADD s
SET s
LOD 4.0
CAL __float_sqrt
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD 0.0
CAL __float_exp
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD 1.0
CAL __float_log
F_MLT 4194304.0
F2I
SET main_t
ADD s
SET s
LOD main_x
CAL n1
SET main_t
LOD main_x
ADD 7
XOR main_t
JIZ __Lif23else
LOD s
ADD 1024
SET s
@__Lif23else LOD main_x
MLT 2
P_LOD main_y
MLT 2
P_LOD main_x
MLT 3
P_LOD main_y
MLT 3
P_LOD main_x
MLT 4
P_LOD main_y
MLT 4
P_LOD main_x
MLT 5
P_LOD main_y
MLT 5
NEG
S_ADD
NEG
S_ADD
NEG
S_ADD
NEG
S_ADD
NEG
S_ADD
NEG
S_ADD
NEG
S_ADD
SET main_t
NEG_M main_y
ADD main_x
MLT 14
XOR main_t
JIZ __Lif24else
LOD s
ADD 2048
SET s
@__Lif24else LOD 0
SET main_t
@__Lwh5 INC main_t
GRE 3
JNZ __Lwh5
@__Lwh5end LOD 3
XOR main_t
JIZ __Lif25else
LOD s
ADD 8192
SET s
@__Lif25else LOD 8
P_LEA ia
BIN 0
LOD 0
SET main_y
@__Lwh6 LOD main_y
LDI ia
P_INN 0
S_XOR
JIZ __Lif26else
LOD s
ADD 16384
SET s
@__Lif26else INC main_y
LES 7
JIZ __Lwh6
@__Lwh6end LOD ia
MLT ia
P_LOD -7
SET __dk0_main
@__Ld0 LDI_V ia 8
P_LOD __dk0_main
LDI_V ia 8
S_MLT
S_ADD
P_INC __dk0_main
JNZ __Ld0
@__Ld0e POP
SET main_t
INN 0
SET main_y
LOD 8
MLT main_y
MLT main_y
XOR main_t
JIZ __Lif27else
LOD s
ADD 65536
SET s
@__Lif27else LOD main_x
SET_V ia 0
LOD main_z
SET_V ia 7
LOD 8
P_LEA ia
BOT 1
LOD s
ADD lerr
SET s
LOD 16
SHR s
XOR s
SET main_t
LOD 8
SHR main_t
XOR main_t
SET main_t
LOD 4
SHR main_t
XOR main_t
SET main_t
LOD 15
AND main_t
OUT 0
#TOAQUI
JMP __Lwh4
@__Lwh4end @fim JMP fim
#LKSYNC 0
@twice SET twice_v
ADD twice_v
RET
@diff SET_P diff_b
SET diff_a
NEG_M diff_b
ADD diff_a
RET
@n7 ADD 1
RET
@n6 CAL n7
ADD 1
RET
@n5 CAL n6
ADD 1
RET
@n4 CAL n5
ADD 1
RET
@n3 CAL n4
ADD 1
RET
@n2 CAL n3
ADD 1
RET
@n1 CAL n2
ADD 1
RET

// sqrt function --------------------------------------------------------------

@__float_sqrt     SET __sqrt_num       // get the parameter
              F_ROT                // first estimate (nearest power of 2)

              F_DIV __sqrt_num       // iteration 1
                PSH                // update x
NOP
NOP
F_QUO
             SF_ADD
              F_MLT 0.5

              F_DIV __sqrt_num       // iteration 2
                PSH                // update x
NOP
NOP
F_QUO
             SF_ADD
              F_MLT 0.5

              F_DIV __sqrt_num       // iteration 3
                PSH                // update x
NOP
NOP
F_QUO
             SF_ADD
              F_MLT 0.5

              F_DIV __sqrt_num       // iteration 4
                PSH                // update x
NOP
NOP
F_QUO
             SF_ADD
              F_MLT 0.5

                RET

// Exponential function -------------------------------------------------------
// exp(x) = 2^n * exp(r),  n = round(x/ln2),  r = x - n*ln2 in [-ln2/2, ln2/2].
// O(1): n via F2I (round-to-nearest with a sign-half bias, since F2I truncates),
// 2^n via a single F_SCL (no loop). exp(r) is a degree-6 Taylor polynomial.

@__float_exp  SET   __exp_x                 // save x
            F_MLT 1.4426950409          // q = x / ln2   (1/ln2 = log2 e)
            SET   __exp_q
            LOD   0.5
            F_SGN __exp_q                 // copysign(0.5, q)
            F_ADD __exp_q                 // q + copysign(0.5,q)
            F2I                         // n = round(q)   (F2I truncates toward 0)
            SET   __exp_n
            I2F                         // float(n)
            F_MLT 0.6931471806          // n * ln2
            F_SU2 __exp_x                 // r = x - n*ln2   (F_SU2 X = X - acc)
            SET   __exp_r
            F_MLT 0.0013888889          // Horner, exp(r) = sum r^k/k! (k=0..6): r * 1/6!
            F_ADD 0.0083333333          // 1/5!
            F_MLT __exp_r
            F_ADD 0.0416666667          // 1/4!
            F_MLT __exp_r
            F_ADD 0.1666666667          // 1/3!
            F_MLT __exp_r
            F_ADD 0.5                    // 1/2!
            F_MLT __exp_r
            F_ADD 1.0                    // 1/1!
            F_MLT __exp_r
            F_ADD 1.0                    // 1/0!  -> exp(r)
            F_SCL __exp_n                  // * 2^n  -> exp(x)
            RET

// Natural logarithm ----------------------------------------------------------
// log(x) = e*ln2 + log(m),  e = XPO(x) = floor(log2 x),  m = x*2^-e in [1,2).
// O(1): e via XPO, m via a single F_SCL (no halve/double loop). log(m) is the
// atanh series 2u(1 + u^2/3 + u^4/5 + u^6/7 + u^8/9), u = (m-1)/(m+1); its
// factor 2 is in the coefficients (2/9 ... 2/3, 2): a power of two only moves
// the exponent, so each step is exactly twice the one of 2u(...) and the
// result is the same word.
// x <= 0 returns 0.

@__float_log  SET   __log_x                 // save x (acc still = x)
            F_LES 0.0                    // (x > 0) ?   [F_LES true when acc > X]
            JIZ   __L_log_zero             // x <= 0 -> bail out with 0

            XPO_M __log_x                  // e = floor(log2 x)   (int)
            SET   __log_e
            NEG                          // -e
            SET   __log_ne
            LOD   __log_x
            F_SCL __log_ne                 // m = x * 2^(-e)  -> [1,2)
            SET   __log_m

            F_ADD -1.0                   // m-1: the same sum as F_SU1 1.0, on the adder log uses anyway (#178)
            SET   __log_t1
            LOD   __log_m
            F_ADD 1.0                    // m+1
            F_DIV __log_t1                 // u = (m-1)/(m+1)   [F_DIV X = X/acc]
NOP
NOP
NOP
F_QUO
            SET   __log_u
            F_MLT __log_u
            SET   __log_w                  // w = u^2
            F_MLT 0.2222222222           // Horner in w (2/9, 2/7, 2/5, 2/3, 2): w * 2/9
            F_ADD 0.2857142858
            F_MLT __log_w
            F_ADD 0.4
            F_MLT __log_w
            F_ADD 0.6666666666
            F_MLT __log_w
            F_ADD 2.0
            F_MLT __log_u                   // log(m)
            SET   __log_lm

            I2F_M __log_e                   // float(e)
            F_MLT 0.6931471806            // e * ln2
            F_ADD __log_lm                  // + log(m)  -> log(x)
            RET

@__L_log_zero LOD   0.0
            RET
