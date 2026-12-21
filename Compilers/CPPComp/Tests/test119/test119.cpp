// Page Up and Page Down while std::cin reads a line (2026-12-21): myKeyPS2
// gives -2 and -3 for them, and the line editor of <iostream>
// (Compilers/CPPComp/Includes/yanc_term) writes -126 and -125 to the screen,
// which show the lines that left its top (myVGAText with HIST_LINES), and
// keeps neither in the line. With YANC_ECHO 1, what is typed shows too.
// The keys, from cade_0.txt: 'a', 'b', Page Up, Page Down, 'c', Backspace,
// 'd', Enter. On the screen (golden_toma_1.txt): a b -126 -125 c, the
// backspace (8), d, the Enter (10), then the line written back, "abd", and
// its Enter. Out (golden.txt): the line's length, 3, and its first and last
// characters, 97 and 100.

#define YANC_LINK_SYNC 0
#define YANC_ECHO 1
#include <iostream>
using namespace std;

void main(void)
{
    char s[10];
    cin.getline(s, 10);
    int n = 0;
    while (s[n] != 0) n = n + 1;
    out(0, n); out(0, s[0]); out(0, s[n - 1]);
    cout << s << endl;
}
