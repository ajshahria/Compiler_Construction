// flags: --run
// input:
#include <iostream>
using namespace std;

int total = 0, calls;

int main() {
    int a = 1, b = a + 1, c;
    c = a + b;
    float x, y = 2.5;
    x = y * 2;
    char first = 'A', last = 'Z';
    int nums[3] = {4, 5, 6}, count = 3;
    cout << a << " " << b << " " << c << " " << x << " " << first << last << endl;
    for (int i = 0; i < count; i++) {
        int square = nums[i] * nums[i], half = square / 2;
        total = total + half;
    }
    calls = 3;
    cout << total << " " << calls << endl;
    return 0;
}
