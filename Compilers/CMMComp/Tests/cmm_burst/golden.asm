NOP
#PRNAME cmm_burst
#NUBITS 32
#NUIOIN 1
#NUIOOU 2
#arrayd a 1 5 5 11 22 33 44 55
#arrayd one 1 1 1 9
#arrayd m 1 6 6 1 2 3 4 5 6
#arrayd b 1 2 2 100 200
#array c 1 3
#arrayo f_p 1 3 a 0
#arrayo f_q 1 3 m 0
#SHARE main_k main_x
#SHARE f_k main_x
@main LOD 7
SET main_x
LOD 5
P_LEA a
BOT 0
LOD main_x
OUT 0
LOD 1
P_LEA one
BOT 0
LOD 6
P_LEA m
BOT 0
LOD 2
P_LEA b
BOT 0
LOD 5
P_LEA a
BOT 0
CAL f
LOD 0
SET main_k
@__Lwh3 LOD main_k
P_LOD 0
STI c
INC main_k
LES 2
JIZ __Lwh3
@__Lwh3end LOD 0
SET main_k
@__Lwh4 LOD main_k
P_LOD main_k
ADD 1
STI c
LOD 3
P_LEA c
BOT 0
INC main_k
LES 2
JIZ __Lwh4
@__Lwh4end LOD 2
P_LEA b
BOT 1
@fim JMP fim
@f LOD 0
SET f_k
@__Lwh1 LOD f_k
P_LOD f_k
ADD 1
STI f_p
INC f_k
LES 2
JIZ __Lwh1
@__Lwh1end LOD 0
SET f_k
@__Lwh2 LOD f_k
P_LOD f_k
ADD 1
MLT 10
STI f_q
INC f_k
LES 2
JIZ __Lwh2
@__Lwh2end LOD 3
P_LEA f_p
BOT 0
LOD 3
P_LEA f_q
BOT 0
RET
