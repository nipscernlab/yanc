NOP
#PRNAME cmm_ckstep
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
#PIPELN 7
#CKSTEP 5
#arrayd v 1 8 8 5 6 7 8 9 10 11 12
#SHARE main_u main_s
#SHARE main_g main_a
@main LOD 0
SET main_s
LOD 3
SET main_a
LOD 4
SET main_b
LOD 1.5
SET main_f
LOD 0
SET main_k
@__Lwh1 LOD main_k
LDI v
ADD main_s
SET main_s
INC main_k
LES 7
JIZ __Lwh1
@__Lwh1end LOD main_s
OUT 0
LOD main_a
ADD -3
JIZ __Lif1else
LOD 1
OUT 0
JMP __Lif1end
@__Lif1else LOD 2
OUT 0
@__Lif1end LOD main_b
AND main_a
JIZ __Lif2else
LOD 3
OUT 0
JMP __Lif2end
@__Lif2else LOD 4
OUT 0
@__Lif2end LOD main_a
MLT main_b
NOP
NOP
JIZ __Lif3else
LOD 5
OUT 0
JMP __Lif3end
@__Lif3else LOD 6
OUT 0
@__Lif3end LOD main_a
ADD 1
LDI v
OUT 0
LOD 1
SHR main_b
LDI v
OUT 0
LOD main_a
MLT 2
NOP
NOP
LDI v
OUT 0
LOD main_a
MLT main_b
SET main_u
ADD main_u
OUT 0
LOD main_a
ADD 1
P_LOD main_b
ADD 2
S_MLT
NOP
OUT 0
LOD main_f
F_GRE 2.5
JIZ __Lif4else
LOD 7
OUT 0
JMP __Lif4end
@__Lif4else LOD 8
OUT 0
@__Lif4end LOD main_a
MLT main_b
SET main_u
MLT 3
NOP
ADD main_u
OUT 0
LOD main_b
OUT 0
MLT main_a
NOP
OUT 0
LOD 8
P_LEA v
BOT 0
LOD 2000000000
SET main_g
MLH main_g
NOP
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
