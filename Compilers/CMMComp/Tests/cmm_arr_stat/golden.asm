NOP
#PRNAME cmm_arr_stat
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
#array R 1 4
#array S 1 4
#arrayo calc_w 1 4 R 0
#arrayo calc2_v 1 4 R 0
#SHARE calc_j main_z
#SHARE calc_s calc_k
#SHARE calc2_k main_z
#SHARE calc2_j calc_k
@main LOD 4
SET main_k
@__Lwh6top LOD main_k
CAL calc
JIZ __Lif3else
LOD_V R 0
OUT 0
LOD_V R 3
OUT 0
@__Lif3else LOD main_k
CAL calc2
SET main_z
LOD_V S 0
P_LOD_V S 3
S_ADD
P_LOD 0
MLT main_z
S_ADD
OUT 0
LOD main_k
ADD 3
SET main_k
LES 8
JIZ __Lwh6top
@__Lwh6end @fim JMP fim
@calc SET calc_k
LOD 0
SET calc_j
@__Lwh1 LOD calc_j
P_LOD calc_k
ADD calc_j
STI calc_w
INC calc_j
LES 3
JIZ __Lwh1
@__Lwh1end LOD calc_k
LES 5
JIZ __Lif1else
LOD 0
RET
@__Lif1else LOD 0
SET calc_s
SET calc_j
@__Lwh2 LOD calc_j
LDI calc_w
ADD calc_s
SET calc_s
INC calc_j
LES 3
JIZ __Lwh2
@__Lwh2end LOD 0
SET calc_j
@__Lwh3 LOD calc_j
P_LOD calc_j
LDI calc_w
MLT 2
ADD calc_s
STI R
INC calc_j
LES 3
JIZ __Lwh3
@__Lwh3end LOD 1
RET
@calc2 SET calc2_k
LOD 0
SET calc2_j
@__Lwh4 LOD calc2_j
P_LOD calc2_k
MLT calc2_j
STI calc2_v
INC calc2_j
LES 3
JIZ __Lwh4
@__Lwh4end LOD calc2_k
LES 5
JIZ __Lif2else
LOD 0
RET
@__Lif2else LOD 0
SET calc2_j
@__Lwh5 LOD calc2_j
P_LOD calc2_j
LDI calc2_v
ADD 1
STI S
INC calc2_j
LES 3
JIZ __Lwh5
@__Lwh5end LOD 1
RET
