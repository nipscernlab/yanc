NOP
#PRNAME cmm_pipe4
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
#PIPELN 4
#arrayd v 1 8 8 5 6 7 8 9 10 11 12
#SHARE main_w main_u
#SHARE main_k main_h
#SHARE main_m main_g
#SHARE main_gm main_a
#SHARE f64_l main_n
#SHARE inteiro_x main_n
@main LOD 3
SET main_a
LOD 0
SET main_n
LOD 1.5
SET main_f
LOD 0.0
SET main_s
LOD main_f
F_ADD 2.0
NOP
SET main_g
F2I_M main_g
OUT 0
LOD main_g
F_MLT 2.0
NOP
SET main_h
F2I_M main_h
OUT 0
LOD main_a
SET main_u
I2F_M main_u
NOP
SET main_w
F2I_M main_w
OUT 0
LOD main_f
F_ADD 1.0
NOP
P_LOD main_g
F_SU1 0.5
NOP
SF_MLT
NOP
F2I
OUT 0
LOD main_g
F_DIV main_h
NOP
NOP
F_QUO
NOP
F2I
OUT 0
LOD main_f
F_MLT 2.0
NOP
F2I
SET main_k
LDI v
OUT 0
LOD main_g
F_MLT 2.0
NOP
F_LES 6.5
JIZ __Lif2else
LOD 1
OUT 0
JMP __Lif2end
@__Lif2else LOD 0
OUT 0
@__Lif2end LOD main_f
F_MLT 4.0
SET main_m
F_ADD main_m
SET main_w
F2I
OUT 0
LOD 0
SET main_k
@__Lwh1 LOD main_s
F_ADD 0.5
NOP
SET main_s
LOD main_k
LDI v
ADD main_n
SET main_n
INC main_k
LES 3
JIZ __Lwh1
@__Lwh1end F2I_M main_s
OUT 0
LOD main_n
OUT 0
LOD main_w
F_MLT 1.5
SET main_m
F_SU1 2.0
NOP
F_ADD main_m
NOP
F2I
OUT 0
LOD main_f
P_LOD 0.25
CAL f64
F2I
OUT 0
LOD main_f
F_MLT 3.0
NOP
CAL inteiro
OUT 0
LOD 0.0
F_SU1 main_f
NOP
CAL inteiro
OUT 0
LOD main_f
F_SU1 4.0
NOP
F_GRE 0.0
JIZ __Lif3else
LOD 1
OUT 0
JMP __Lif3end
@__Lif3else LOD 0
OUT 0
@__Lif3end LOD main_a
OUT 0
I2F_M main_a
NOP
F_ADD 0.5
SET main_w
F2I
OUT 0
LOD 8
P_LEA v
BOT 0
LOD 2000000000
SET main_gm
MLH main_gm
OUT 0
LOD 8
P_LEA v
BIN 0
LOD_V v 7
OUT 0
LOD 8
P_LEA v
BOT 0
@fim JMP fim
@f64 SET_P f64_l
F_MLT 16.0
NOP
F_ADD f64_l
NOP
RET
@inteiro SET inteiro_x
F_GRE 0.0
JIZ __Lif1else
LOD inteiro_x
F_SU1 0.5
NOP
F2I
RET
@__Lif1else LOD inteiro_x
F_ADD 0.5
NOP
F2I
RET
