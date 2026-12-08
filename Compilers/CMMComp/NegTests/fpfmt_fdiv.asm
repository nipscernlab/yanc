// Negative fixture for asmcomp (regress step 4b2): a 4-bit float with 1
// mantissa bit fills the word, but the float divider halves the mantissa and
// does not elaborate under 2 bits, at any #FROUND (#191).
#PRNAME fpfmt_fdiv
#NUBITS 4
#NBMANT 1
#NBEXPO 2
#NUGAIN 2
#NUIOIN 1
#NUIOOU 1
@main INN 0
I2F
SET x
INN 0
I2F
F_DIV x
NOP
NOP
F_QUO
F2I
OUT 0
@fim JMP fim
