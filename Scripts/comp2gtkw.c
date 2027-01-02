// ----------------------------------------------------------------------------
// translator from complex number to gtkwave ----------------------------------
// ----------------------------------------------------------------------------

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// binary (in ascii) to internal float
float b2mf(const char *ifl, int nbm, int nbe) {
    // sign -------------------------------------------------------------------

    int s = ifl[0] == '1';

    // exponent ---------------------------------------------------------------

    char exb[64];
    for (int i = 0; i < nbe; i++) {
        exb[i] = ifl[i + 1];
    }
    exb[nbe] = 0;

    int es = exb[0] == '1';
    if (es) {
        for (int i = 0; i < nbe; i++) {
            exb[i] = (exb[i] == '1') ? '0' : '1';
        }
    }

    char *endp;
    int e = strtol(exb, &endp, 2);
    if (es) {
        e = -(e + 1);
    }

    // mantissa ---------------------------------------------------------------

    char mab[64];
    for (int i = 0; i < nbm; i++) {
        mab[i] = ifl[nbe + 1 + i];
    }
    mab[nbm] = 0;

    long long m = strtoll(mab, &endp, 2);

    // build the float --------------------------------------------------------

    float f = m * pow(2, e);
    if (s) {
        f = -f;
    }

    return f;
}

// the two counts at the start of a word, and the longest float a build allows
enum { HEADER = 16, MAX_BITS = 64 };

// the 8 bits at s as a count; 0 when the word ends before, or is not bits
static int count8(const char *s) {
    int n = 0;
    for (int i = 0; i < 8; i++) {
        if (s[i] != '0' && s[i] != '1') {
            return 0;
        }
        n = 2 * n + (s[i] - '0');
    }
    return n;
}

int main(void) {
    char word[1025];

    while (scanf("%1024s", word) == 1) {
        size_t length = strlen(word);
        int nbm = count8(word);
        int nbe = nbm > 0 ? count8(word + 8) : 0;
        int nbits = nbm + nbe + 1;

        // GTKWave waits for one line a word: what is not a number goes back as
        // it came
        if (nbm < 1 || nbe < 1 || nbits > MAX_BITS || length < (size_t)(HEADER + 2 * nbits)) {
            printf("%s\n", word);
        } else {
            float fre = b2mf(word + HEADER, nbm, nbe);
            float fim = b2mf(word + HEADER + nbits, nbm, nbe);
            printf("%.3f %.3fi\n", fre, fim);
        }
        fflush(stdout);
    }

    return 0;
}
