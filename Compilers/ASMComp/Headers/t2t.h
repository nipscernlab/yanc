// ----------------------------------------------------------------------------
// data-type conversion routines ----------------------------------------------
// ----------------------------------------------------------------------------

         char* itob(long long x, int w    ); // converts an integer to binary (string)
     long long word_of(const char *va     ); // the bits of a decimal int, signed or not
unsigned int   f2mf(char *va, float *delta); // converts a float (string) to "my float"
         float mf2f(char *ifl             ); // converts "my float" (string) back to float
