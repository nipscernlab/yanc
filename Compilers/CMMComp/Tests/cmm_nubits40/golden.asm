NOP
#PRNAME cmm_nubits40
#NUBITS 40
#NUIOIN 1
#NUIOOU 1
#NUGAIN 64
#SHARE main_k g
#SHARE main_c g
LOD 274877919289
SET g
@main #arrayd main_t 1 3 3 549755813887 -549755813888 -5
#arrayd main_s 1 4 4 549755813887 -549755813888 274877919289 3
#arrays main_f 1 3 "cmm_nubits40.txt"
INN 0
SET main_a
INN 0
SET main_b
LOD main_a
OUT 0
ADD main_b
OUT 0
NEG_M main_b
ADD main_a
OUT 0
LOD main_a
MLT main_b
OUT 0
LOD main_b
DIV main_a
NOP
NOP
NOP
QUO
OUT 0
LOD main_b
MOD main_a
NOP
NOP
NOP
REM
OUT 0
LOD main_b
AND main_a
OUT 0
LOD main_b
XOR main_a
OUT 0
INV_M main_a
OUT 0
LOD 3
SHL main_a
OUT 0
LOD 2
SHR main_a
OUT 0
LOD 37
SRS main_a
OUT 0
LOD main_b
LES main_a
OUT 0
LOD main_b
GRE main_a
OUT 0
ABS_M main_a
OUT 0
NEG_M main_a
OUT 0
LOD main_b
MLH main_a
OUT 0
NRM_M main_a
OUT 0
INN 0
SET main_a
INN 0
SET main_b
LOD main_a
OUT 0
ADD main_b
OUT 0
NEG_M main_b
ADD main_a
OUT 0
LOD main_a
MLT main_b
OUT 0
LOD main_b
DIV main_a
NOP
NOP
NOP
QUO
OUT 0
LOD main_b
MOD main_a
NOP
NOP
NOP
REM
OUT 0
LOD main_b
AND main_a
OUT 0
LOD main_b
XOR main_a
OUT 0
INV_M main_a
OUT 0
LOD 3
SHL main_a
OUT 0
LOD 2
SHR main_a
OUT 0
LOD 37
SRS main_a
OUT 0
LOD main_b
LES main_a
OUT 0
LOD main_b
GRE main_a
OUT 0
ABS_M main_a
OUT 0
NEG_M main_a
OUT 0
LOD main_b
MLH main_a
OUT 0
NRM_M main_a
OUT 0
INN 0
SET main_a
INN 0
SET main_b
LOD main_a
OUT 0
ADD main_b
OUT 0
NEG_M main_b
ADD main_a
OUT 0
LOD main_a
MLT main_b
OUT 0
LOD main_b
DIV main_a
NOP
NOP
NOP
QUO
OUT 0
LOD main_b
MOD main_a
NOP
NOP
NOP
REM
OUT 0
LOD main_b
AND main_a
OUT 0
LOD main_b
XOR main_a
OUT 0
INV_M main_a
OUT 0
LOD 3
SHL main_a
OUT 0
LOD 2
SHR main_a
OUT 0
LOD 37
SRS main_a
OUT 0
LOD main_b
LES main_a
OUT 0
LOD main_b
GRE main_a
OUT 0
ABS_M main_a
OUT 0
NEG_M main_a
OUT 0
LOD main_b
MLH main_a
OUT 0
NRM_M main_a
OUT 0
INN 0
SET main_a
INN 0
SET main_b
LOD main_a
OUT 0
ADD main_b
OUT 0
NEG_M main_b
ADD main_a
OUT 0
LOD main_a
MLT main_b
OUT 0
LOD main_b
DIV main_a
NOP
NOP
NOP
QUO
OUT 0
LOD main_b
MOD main_a
NOP
NOP
NOP
REM
OUT 0
LOD main_b
AND main_a
OUT 0
LOD main_b
XOR main_a
OUT 0
INV_M main_a
OUT 0
LOD 3
SHL main_a
OUT 0
LOD 2
SHR main_a
OUT 0
LOD 37
SRS main_a
OUT 0
LOD main_b
LES main_a
OUT 0
LOD main_b
GRE main_a
OUT 0
ABS_M main_a
OUT 0
NEG_M main_a
OUT 0
LOD main_b
MLH main_a
OUT 0
NRM_M main_a
OUT 0
INN 0
SET main_a
INN 0
SET main_b
LOD main_a
OUT 0
ADD main_b
OUT 0
NEG_M main_b
ADD main_a
OUT 0
LOD main_a
MLT main_b
OUT 0
LOD main_b
DIV main_a
NOP
NOP
NOP
QUO
OUT 0
LOD main_b
MOD main_a
NOP
NOP
NOP
REM
OUT 0
LOD main_b
AND main_a
OUT 0
LOD main_b
XOR main_a
OUT 0
INV_M main_a
OUT 0
LOD 3
SHL main_a
OUT 0
LOD 2
SHR main_a
OUT 0
LOD 37
SRS main_a
OUT 0
LOD main_b
LES main_a
OUT 0
LOD main_b
GRE main_a
OUT 0
ABS_M main_a
OUT 0
NEG_M main_a
OUT 0
LOD main_b
MLH main_a
OUT 0
NRM_M main_a
OUT 0
LOD 549755813887
OUT 0
NEG_M 549755813888
OUT 0
NEG_M 5
OUT 0
NEG_M 549755813887
ADD -1
OUT 0
LOD 549755813887
ADD 1
OUT 0
LOD 274877919289
MLT 274877919289
OUT 0
NEG_M 549755813882
OUT 0
LOD 274877906944
OUT 0
LOD 39
SHL 1
OUT 0
NEG_M 549755813887
ADD -549755813887
OUT 0
LOD 274877894598
OUT 0
LOD_V main_t 0
OUT 0
LOD_V main_t 1
OUT 0
LOD_V main_t 2
OUT 0
LOD_V main_f 0
OUT 0
LOD_V main_f 1
OUT 0
LOD_V main_f 2
OUT 0
LOD g
OUT 0
LOD 0
SET main_k
@__Lwh1 LOD main_k
LDI main_s
SET main_a
ADD -549755813887
JIZ __sw_body_1_1
ADD 549755813884
JIZ __sw_body_1_2
ADD -274877919286
JIZ __sw_body_1_3
JMP __sw_body_1_4
@__sw_body_1_1 LOD 1
OUT 0
JMP __switch_end_1
@__sw_body_1_2 LOD 2
OUT 0
JMP __switch_end_1
@__sw_body_1_3 LOD 3
OUT 0
JMP __switch_end_1
@__sw_body_1_4 LOD 4
OUT 0
@__switch_end_1 INC main_k
LES 3
JIZ __Lwh1
@__Lwh1end LOD 0
SET main_c
LOD 274877919286
SET main_a
@__Lwh2 INC main_c
LOD main_a
ADD 1
SET main_a
LES 274877919288
JIZ __Lwh2
@__Lwh2end LOD main_c
OUT 0
LOD 0
SET main_c
LOD 549755813887
SET main_a
@__Lwh3 INC main_c
LOD main_a
ADD -1
SET main_a
GRE 549755813884
JIZ __Lwh3
@__Lwh3end LOD main_c
OUT 0
@fim JMP fim
