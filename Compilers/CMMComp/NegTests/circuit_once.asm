// Accepted by asmcomp (regress step 4b2): PF_INN and I2F_M use the same int to
// float converter, so the report names it once. It named it twice, and
// counted one ALU block too many, when PF_INN was the first to use it.
#PRNAME circuit_once
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
@main INN 0
SET n
PF_INN 0
SF_ADD
F_ADD n
P_I2F_M n
SF_ADD
OUT 0
@fim JMP fim
