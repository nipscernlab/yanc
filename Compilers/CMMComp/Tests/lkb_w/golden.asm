NOP
#PRNAME lkb_w
#NUBITS 32
#NUIOIN 1
#NUIOOU 1
#NBMANT 23
#NBEXPO 8
#NUGAIN 128
@main #array main_w 1 8
#array main_s 1 3
LOD 0
SET main_n
@__Lwh1 LOD main_n
P_LOD 10
ADD main_n
STI main_w
INC main_n
LES 7
JIZ __Lwh1
@__Lwh1end LOD 8
P_LEA main_w
TMB 0
LOD 0
SET main_n
@__Lwh2 LOD main_n
P_LOD 20
ADD main_n
STI main_w
INC main_n
LES 7
JIZ __Lwh2
@__Lwh2end LOD 8
P_LEA main_w
TMB 0
LOD 30
SET_V main_s 0
LOD 31
SET_V main_s 1
LOD 32
SET_V main_s 2
LOD 3
P_LEA main_s
TMB 0
LOD 8
P_LEA main_w
TMB 0
LOD 99
TOM 0
LOD 0
SET main_n
@__Lwh3 LOD main_n
P_LOD 40
ADD main_n
STI main_w
INC main_n
LES 7
JIZ __Lwh3
@__Lwh3end LOD 8
P_LEA main_w
TMB 1
LOD 8
P_LEA main_w
TMB 1
LOD 3
P_LEA main_s
TMB 1
LOD 5
TOM 1
LOD 6
TOM 1
LOD 7
TOM 1
LOD 3
P_LEA main_s
TMB 1
LOD 77
TOM 1
LOD 1
OUT 0
@fim JMP fim
#LKSYNC 0
