// Bitwise operators need ints, casts go between numbers, both sides of ?: need one type,
// ++ needs a number, a condition needs a bool or a number, and 2D arrays take two indexes.
#include <iostream>
#include <string>
using namespace std;

int main() {
    string s = "hi";
    float f = 2.5;
    int a = f & 1;
    int b = ~f;
    int c = (int)s;
    int d = a > 0 ? 1 : s;
    s++;
    if (s) cout << 1;
    int m[2][2];
    m[0] = 1;
    int v[3];
    v[0][1] = 2;
    return 0;
}
