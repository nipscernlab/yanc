// Negative fixture for asmcomp (regress step 4b2): #PIPELN 9, past the sum of
// the pipeline options 1, 2 and 4 (#237, #240). Hand-written: cmmcomp and
// cppcomp refuse it first.
#PRNAME pipe_range
#NUBITS 16
#NUIOIN 1
#NUIOOU 1
#PIPELN 9
@main NOP
LOD 1
OUT 0
@fim JMP fim
