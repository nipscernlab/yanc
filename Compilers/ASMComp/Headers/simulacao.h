// ----------------------------------------------------------------------------
// routines for simulation with iverilog/gtkwave ------------------------------
// ----------------------------------------------------------------------------

// access to simulation parameters --------------------------------------------

int   sim_clk    ();                                // returns the simulation clock frequency
int   sim_clk_num();                                // returns the number of clocks to simulate
// translation file operations ------------------------------------------------

void  sim_init   (int clk, int clk_n);              // creates the translation file
void  sim_add    (char *opc, char *opr);            // adds an opcode and operand
void  sim_set_fim(int   fim);                       // sets the @fim address
int   sim_get_fim();                                // returns the @fim address
void  sim_finish ();                                // closes the translation file

// user variable operations ---------------------------------------------------

int   sim_regi   (char *va);                        // registers a variable
char* sim_name   (int    i);                        // gets the variable name
int   sim_addr   (int    i);                        // gets the variable address
int   sim_type   (int    i);                        // gets the variable type
int   sim_cont   (        );                        // gets the number of registered variables
int   sim_regi_at(char *va, int addr);              // registers a variable whose word is at addr (#SHARE)
int   sim_has    (char *va);                        // whether a variable is already registered
void  sim_store  (char *va, int late);              // the next instruction writes va (#SHARE groups), late cycles after its own
int   sim_shared (int    i);                        // whether the variable is in a #SHARE group
int   sim_nstore (int    i);                        // how many SETs write it
int   sim_store_at(int i, int k);                   // instruction index of the k-th write (an INC's: its own + 1)
char *sim_mem    (int addr);                       // the data word at addr (the caller frees it)

// user array operations ------------------------------------------------------

void  sim_regi_arr(char *va, int addr, int ovl);    // registers an array (addr: its first word; ovl: an #arrayo)
void  sim_store_arr(char *va);                      // the next instruction writes an element of the array va
void  sim_arr_follow(char *va);                     // va holds an #arrayo: its mirror follows its own stores
int   sim_ovl_arr (int i);                          // the array is an #arrayo, followed by its writes
int   sim_nstore_arr  (int i);                      // how many stores write it
int   sim_store_at_arr(int i, int k);               // instruction index of the k-th
char* sim_name_arr(int    i);                       // gets the array name
int   sim_addr_arr(int    i);                       // gets the array address
int   sim_type_arr(int    i);                       // gets the array type
int   sim_cont_arr(        );                       // gets the number of registered arrays
int   sim_size_arr(int    i);                       // gets the array size
