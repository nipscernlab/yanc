// Negative fixture for asmcomp (regress step 4b2): #CKSTEP 17, past the 16
// clocks a step may take (#270). Hand-written: cmmcomp and cppcomp refuse it
// first.
#PRNAME ckstep_range
#NUBITS 16
#NUIOIN 1
#NUIOOU 1
#CKSTEP 17
@main NOP
LOD 1
OUT 0
@fim JMP fim
