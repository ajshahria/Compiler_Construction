// References need variables of the same type, overloads must fit one best, default values come
// last, a prototype needs a body, and an array parameter needs an array.
#include <iostream>
using namespace std;

void swapValues(int& a, int& b) { int t = a; a = b; b = t; }
int twice(int x) { return 2 * x; }
float twice(float x) { return 2 * x; }
void grow(long long x) { }
void grow(float x) { }
void show(int x, int y = 1) { cout << x << y; }
void bad(int x = 1, int y) { }
int missing(int x);
void take(int a[], int n) { }

int main() {
    swapValues(1, 2);
    const int c = 3;
    int d = 4;
    swapValues(c, d);
    float f = 1.5;
    swapValues(d, f);
    twice(true);
    grow(d);
    show();
    show(1, 2, 3);
    cout << missing(2);
    take(d, 1);
    return 0;
}
