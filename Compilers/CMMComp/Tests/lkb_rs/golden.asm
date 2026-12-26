NOP
#PRNAME lkb_rs
#NUBITS 32
#NUIOIN 1
#NUIOOU 1
#NBMANT 23
#NBEXPO 8
#NUGAIN 128
@main #array main_r 1 8
#array main_q 1 4
LOD 8
P_LEA main_r
CDB 0
LOD 8
P_LEA main_r
BOT 0
LOD 8
P_LEA main_r
CDB 0
LOD 8
P_LEA main_r
BOT 0
LOD 8
P_LEA main_r
CDB 0
LOD_V main_r 0
OUT 0
LOD_V main_r 1
OUT 0
LOD_V main_r 2
OUT 0
LOD 4
P_LEA main_q
CDB 0
LOD 4
P_LEA main_q
BOT 0
CAD 0
OUT 0
@fim JMP fim
#LKSYNC 0
