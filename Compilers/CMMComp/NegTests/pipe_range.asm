// Negative fixture for asmcomp (regress step 4b2): #PIPE 5, a pipeline level
// the processor does not have (0, 1 or 2, #237). Hand-written: cmmcomp and
// cppcomp refuse it first.
#PRNAME pipe_range
#NUBITS 16
#NUIOIN 1
#NUIOOU 1
#PIPE 5
@main NOP
LOD 1
OUT 0
@fim JMP fim
