// Negative fixture for asmcomp (regress step 4b2): 31 + 8 + 1 = 40 adds up,
// but a word past 32 bits is for int only. An .asm: cmmcomp and cppcomp refuse
// the float on their own.
#PRNAME fpfmt_wide
#NUBITS 40
#NBMANT 31
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
@main LOD 1.5
F_MLT 2.0
F2I_M 3.0
@fim JMP fim
