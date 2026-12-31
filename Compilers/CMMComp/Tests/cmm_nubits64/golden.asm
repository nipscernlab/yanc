NOP
#PRNAME cmm_nubits64
#NUBITS 64
#NUIOIN 1
#NUIOOU 1
#NUGAIN 64
#SHARE main_k g
#SHARE main_c g
LOD 4611686018427400249
SET g
@main #arrayd main_t 1 3 3 9223372036854775807 -9223372036854775808 -5
#arrayd main_s 1 4 4 9223372036854775807 -9223372036854775808 4611686018427400249 3
#arrays main_f 1 3 "cmm_nubits64.txt"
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
LOD 61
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
LOD 61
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
LOD 61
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
LOD 61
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
LOD 61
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
LOD 9223372036854775807
OUT 0
NEG_M 9223372036854775808
OUT 0
NEG_M 5
OUT 0
NEG_M 9223372036854775807
ADD -1
OUT 0
LOD 9223372036854775807
ADD 1
OUT 0
LOD 4611686018427400249
MLT 4611686018427400249
OUT 0
NEG_M 9223372036854775802
OUT 0
LOD 4611686018427387904
OUT 0
LOD 63
SHL 1
OUT 0
NEG_M 9223372036854775807
ADD -9223372036854775807
OUT 0
LOD 4611686018427375558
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
ADD -9223372036854775807
JIZ __sw_body_1_1
ADD 9223372036854775804
JIZ __sw_body_1_2
ADD -4611686018427400246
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
LOD 4611686018427400246
SET main_a
@__Lwh2 INC main_c
LOD main_a
ADD 1
SET main_a
LES 4611686018427400248
JIZ __Lwh2
@__Lwh2end LOD main_c
OUT 0
LOD 0
SET main_c
LOD 9223372036854775807
SET main_a
@__Lwh3 INC main_c
LOD main_a
ADD -1
SET main_a
GRE 9223372036854775804
JIZ __Lwh3
@__Lwh3end LOD main_c
OUT 0
@fim JMP fim
