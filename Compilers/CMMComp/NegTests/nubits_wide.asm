// Negative fixture for asmcomp (regress step 4b2): a SAPHO word is at most 64
// bits. An .asm: cmmcomp refuses #NUBITS past 64 on its own.
#PRNAME nubits_wide
#NUBITS 65
#NUIOIN 1
#NUIOOU 1
@main LOD 1
OUT 0
@fim JMP fim
