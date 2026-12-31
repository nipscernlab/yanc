// the same with no float variable: a conversion needs the float units
#pragma yanc nubits 40
void main(void) {
    out(0, (int)(in(0) * 1.5f));
}
