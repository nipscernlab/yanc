// Negative fixture for asmcomp (regress step 4b2): #arrayo <name> <type>
// <size> <base> <offset> puts an array in the words of another (cmmcomp's
// __ovl, #234); here the array runs past the end of its base (words 2 to 4 of a base of 4). Hand-written: cmmcomp writes __ovl first and sizes
// it for every array it holds.
#PRNAME arrayo_past
#NUBITS 16
#NUIOIN 1
#NUIOOU 1
#array __ovl 1 4
#arrayo t 1 3 __ovl 2
@main NOP
LOD 1
STI_V t 1
LDI_V t 1
OUT 0
@fim JMP fim
