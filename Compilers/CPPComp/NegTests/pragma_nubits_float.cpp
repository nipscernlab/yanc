// past 32 bits a word is for int only: a float variable is refused
#pragma yanc nubits 40
void main(void) {
    float x = 1.5f;
    out(0, 1);
}
