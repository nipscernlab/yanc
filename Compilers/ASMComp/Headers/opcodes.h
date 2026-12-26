// ----------------------------------------------------------------------------
// opcode handling routines ---------------------------------------------------
// ----------------------------------------------------------------------------

void  opc_add (char *mne); // registers an opcode
char* opc_get (int i);     // returns the registered opcode name
int   opc_cnt ();          // returns the number of registered opcodes
int   opc_ucnt();          // returns the number of registered ALU operations
int   opc_total();         // returns how many opcode parameters exist
int   opc_utotal();        // returns how many ALU blocks exist
int   opc_inn ();          // checks whether the INN instruction is present
int   opc_out ();          // checks whether the OUT instruction is present
int   opc_tom ();          // checks whether TOM or TMB is present (toma, docs/design/toma-and-cade.md; #262)
int   opc_tmb ();          // checks whether TMB, the burst toma, is present (#262)
int   opc_cdb ();          // checks whether CDB, the burst cade, is present (#262)
int   opc_cal ();          // checks whether the CAL instruction is present
int   opc_float();         // checks whether any float opcode is present
int   opc_fft ();          // checks whether ILI or ISI (the FFT's v[k)) is used
int   opc_norm();          // checks whether norm() is used (NRM, NRM_M, P_NRM_M)
int   opc_unit(const char *op, int fl);   // an opcode with op in its name, float ones (fl 1) or not (0)
