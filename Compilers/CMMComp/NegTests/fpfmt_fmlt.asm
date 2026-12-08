// Negative fixture for asmcomp (regress step 4b2): an 8-bit float with 3
// mantissa bits fills the word and its exponent reaches the mantissa's scale,
// but the float multiplier at #FROUND 2 keeps a guard, a round and a sticky
// bit below the mantissa and does not elaborate under 4 (#191). The same
// program at #FROUND 0 or 1 builds.
#PRNAME fpfmt_fmlt
#NUBITS 8
#NBMANT 3
#NBEXPO 4
#FROUND 2
#NUGAIN 4
#NUIOIN 1
#NUIOOU 1
@main INN 0
I2F
SET x
INN 0
I2F
F_MLT x
F2I
OUT 0
@fim JMP fim
