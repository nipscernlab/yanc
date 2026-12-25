// Negative fixture for asmcomp (regress step 4b2): a division's read comes a
// fixed number of words after its start (#113), and BIN waits in place N + 2
// cycles (#260), as BOT, TOM and CAD do, so it cannot stand between the two:
// the quotient would pass before QUO reads it. Hand-written: the compilers
// never put a burst there.
#PRNAME div_bin
#NUBITS 16
#NUIOIN 1
#NUIOOU 1
#arrayd v 1 2 2 5 6
@main NOP
LOD 7
SET a
LOD 21
DIV a
LOD 2
P_LEA v
BIN 0
QUO
OUT 0
@fim JMP fim
