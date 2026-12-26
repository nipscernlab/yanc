NOP
#PRNAME lkb_ra
#NUBITS 32
#NUIOIN 1
#NUIOOU 1
#NBMANT 23
#NBEXPO 8
#NUGAIN 128
@main #array main_r 1 8
#array main_a 1 5
#array main_b 1 3
LOD 8
P_LEA main_r
CDB 0
LOD 8
P_LEA main_r
BOT 0
LOD 5
P_LEA main_a
CDB 0
LOD 3
P_LEA main_b
CDB 0
LOD 5
P_LEA main_a
BOT 0
LOD 3
P_LEA main_b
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
LOD 3
P_LEA main_b
CDB 0
LOD 3
P_LEA main_b
BOT 0
CAD 0
OUT 0
CAD 0
OUT 0
CAD 0
OUT 0
CAD 0
OUT 0
@fim JMP fim
