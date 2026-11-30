#include <iostream>
using namespace std;

int main() {
    float c = -10;
    for (int row = 0; row < 4; row = row + 1) {
        float f = c * 9 / 5 + 32;
        cout << c << "C = " << f << "F" << endl;
        c = c + 15.5;
    }
    int steps = 0;
    int n = 27;
    while (n != 1) {
        if (n % 2 == 0) n = n / 2; else n = 3 * n + 1;
        steps = steps + 1;
    }
    cout << "collatz steps: " << steps << endl;
    return 0;
}
