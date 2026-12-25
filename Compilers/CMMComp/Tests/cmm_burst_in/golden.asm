NOP
#PRNAME cmm_burst_in
#NUBITS 32
#NUIOIN 2
#NUIOOU 1
#array a 1 5
#array one 1 1
#array two 1 2
#array m 1 4
#array b 1 3
#arrayo f_q 1 3 a 0
#arrayo f_p 1 3 m 0
#SHARE f_k __dk0_main
@main LOD 5
P_LEA a
BIN 0
LOD 5
P_LEA a
BOT 0
LOD 5
P_LEA a
BIN 0
LOD_V a 4
OUT 0
LOD 1
P_LEA one
BIN 0
LOD 1
P_LEA one
BOT 0
LOD 2
P_LEA two
BIN 0
LOD 2
P_LEA two
BOT 0
LOD 2
P_LEA two
BIN 0
LOD 2
P_LEA two
BOT 0
LOD 4
P_LEA m
BIN 0
LOD 4
P_LEA m
BOT 0
LOD 3
P_LEA b
BIN 1
LOD 3
P_LEA b
BOT 0
LOD 3
P_LEA b
BOT 0
LOD 3
P_LEA b
BIN 0
LOD 3
P_LEA b
BOT 0
INN 0
OUT 0
CAL f
LOD -2
SET __dk0_main
@__Ld0 PSH
LDI_V two 2
P_INN 0
S_ADD
STI_V two 2
INC __dk0_main
JNZ __Ld0
@__Ld0e LOD 2
P_LEA two
BOT 0
@fim JMP fim
@f LOD 0
SET f_k
@__Lwh1 LOD f_k
P_LOD f_k
ADD 1
STI f_q
INC f_k
LES 2
JIZ __Lwh1
@__Lwh1end LOD 3
P_LEA f_p
BIN 0
LOD 3
P_LEA f_q
BOT 0
LOD 3
P_LEA f_p
BOT 0
RET
