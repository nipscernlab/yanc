NOP
#PRNAME cmm_arr_live
#array __ovl 1 8
#arrayo g1_t 1 3 __ovl 4
#arrayo h_a 1 4 __ovl 0
#arrayo h_b 1 4 __ovl 4
#arrayo h_c 1 4 __ovl 0
#arrayo lp_u 1 2 __ovl 0
#arrayo lp_v 1 2 __ovl 2
#arrayo carry_w 1 1 __ovl 0
#arrayo carry_z 1 1 __ovl 1
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
#SHARE h_j g1_k
#SHARE lp_r g1_k
#SHARE lp_j lp_k
#SHARE carry_k lp_k
#SHARE carry_r g1_k
#SHARE carry_j lp_k
@main LOD 2
CAL h
OUT 0
LOD 4
CAL lp
OUT 0
LOD 1
CAL carry
OUT 0
LOD 1
CAL h
OUT 0
@fim JMP fim
@g1 SET g1_k
SET_V g1_t 0
ADD 1
SET_V g1_t 1
LOD g1_k
ADD 2
SET_V g1_t 2
LOD_V g1_t 0
P_LOD_V g1_t 1
S_ADD
P_LOD_V g1_t 2
S_ADD
RET
@h SET h_k
LOD 0
SET h_j
@__Lwh1 LOD h_j
P_LOD h_k
ADD h_j
STI h_a
INC h_j
LES 3
JIZ __Lwh1
@__Lwh1end LOD h_k
CAL g1
SET h_s
LOD 0
SET h_j
@__Lwh2 LOD h_j
P_NEG_M h_j
ADD 3
LDI h_a
MLT 2
STI h_b
INC h_j
LES 3
JIZ __Lwh2
@__Lwh2end LOD 0
SET h_j
@__Lwh3 LOD h_j
P_LOD h_j
LDI h_b
ADD 1
STI h_c
INC h_j
LES 3
JIZ __Lwh3
@__Lwh3end LOD h_k
ADD 1
CAL g1
ADD h_s
SET h_s
LOD 0
SET h_j
@__Lwh4 LOD h_j
LDI h_c
ADD h_s
SET h_s
INC h_j
LES 3
JIZ __Lwh4
@__Lwh4end LOD h_s
RET
@lp SET lp_k
LOD 0
SET lp_r
LOD lp_k
SET_V lp_u 0
ADD 1
SET_V lp_u 1
LOD 0
SET lp_j
@__Lwh5 LOD_V lp_u 0
ADD lp_j
SET_V lp_v 0
LOD_V lp_u 1
ADD lp_j
SET_V lp_v 1
LOD_V lp_v 0
ADD lp_r
P_LOD_V lp_v 1
S_ADD
SET lp_r
INC lp_j
LES 2
JIZ __Lwh5
@__Lwh5end LOD lp_r
RET
@carry SET carry_k
LOD 0
SET carry_r
LOD carry_k
SET_V carry_w 0
LOD 0
SET carry_j
@__Lwh6 LOD_V carry_w 0
ADD 1
SET_V carry_z 0
LOD_V carry_w 0
MLT 2
SET_V carry_w 0
LOD_V carry_z 0
ADD carry_r
SET carry_r
INC carry_j
LES 2
JIZ __Lwh6
@__Lwh6end LOD_V carry_w 0
ADD carry_r
RET
