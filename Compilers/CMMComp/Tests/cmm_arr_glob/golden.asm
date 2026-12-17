NOP
#PRNAME cmm_arr_glob
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
#array G3 1 4
#array G1 1 4
#array G2 1 4
#arrayo sum1_t 1 4 G1 0
#arrayo inplace_u 1 4 G3 0
#arrayo keep_v 1 4 G3 0
#arrayo dead_a 1 3 G3 0
#arrayo dead_b 1 3 G1 0
#SHARE sum1_s main_j
#SHARE inplace_j main_j
#SHARE inplace_s sum1_j
#SHARE keep_j main_j
#SHARE keep_s sum1_j
#SHARE dead_j main_j
@main LOD 0
SET main_j
@__Lwh10 LOD main_j
P_LOD 5
MLT main_j
ADD 1
STI G2
INC main_j
LES 3
JIZ __Lwh10
@__Lwh10end LOD 0
SET main_r
@__Lwh11 LOD 0
SET main_j
@__Lwh12 LOD main_j
P_LOD main_r
ADD main_j
STI G3
LOD main_j
P_LOD main_r
MLT 10
ADD main_j
STI G1
INC main_j
LES 3
JIZ __Lwh12
@__Lwh12end CAL sum1
OUT 0
CAL inplace
OUT 0
CAL keep
OUT 0
CAL dead
OUT 0
LOD_V G2 0
P_LOD_V G2 3
S_ADD
OUT 0
INC main_r
LES 1
JIZ __Lwh11
@__Lwh11end @fim JMP fim
@sum1 LOD 0
SET sum1_s
SET sum1_j
@__Lwh1 LOD sum1_j
LDI G1
ADD sum1_s
SET sum1_s
INC sum1_j
LES 3
JIZ __Lwh1
@__Lwh1end LOD 0
SET sum1_j
@__Lwh2 LOD sum1_j
P_LOD sum1_s
ADD sum1_j
STI sum1_t
INC sum1_j
LES 3
JIZ __Lwh2
@__Lwh2end LOD 0
SET sum1_s
SET sum1_j
@__Lwh3 NEG_M sum1_j
ADD 3
LDI sum1_t
P_LOD sum1_j
ADD 1
S_MLT
ADD sum1_s
SET sum1_s
INC sum1_j
LES 3
JIZ __Lwh3
@__Lwh3end LOD sum1_s
RET
@inplace LOD 0
SET inplace_j
@__Lwh4 LOD inplace_j
P_LOD inplace_j
LDI G3
MLT 2
STI inplace_u
INC inplace_j
LES 3
JIZ __Lwh4
@__Lwh4end LOD 0
SET inplace_s
SET inplace_j
@__Lwh5 LOD inplace_j
LDI inplace_u
P_LOD inplace_j
ADD 1
S_MLT
ADD inplace_s
SET inplace_s
INC inplace_j
LES 3
JIZ __Lwh5
@__Lwh5end LOD inplace_s
RET
@keep LOD 0
SET keep_j
@__Lwh6 LOD keep_j
P_LOD keep_j
LDI G2
ADD keep_j
STI keep_v
INC keep_j
LES 3
JIZ __Lwh6
@__Lwh6end LOD 0
SET keep_s
SET keep_j
@__Lwh7 LOD keep_j
LDI keep_v
ADD keep_s
SET keep_s
INC keep_j
LES 3
JIZ __Lwh7
@__Lwh7end LOD keep_s
RET
@dead LOD 0
SET dead_j
@__Lwh8 LOD dead_j
P_LOD dead_j
ADD 1
STI dead_a
INC dead_j
LES 2
JIZ __Lwh8
@__Lwh8end LOD 0
SET dead_j
@__Lwh9 LOD dead_j
P_LOD 7
STI dead_b
INC dead_j
LES 2
JIZ __Lwh9
@__Lwh9end LOD_V dead_a 0
P_LOD_V dead_a 1
S_ADD
P_LOD_V dead_a 2
S_ADD
RET
