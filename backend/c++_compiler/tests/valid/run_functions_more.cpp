// flags: --run
// input: 4 9
// Prototypes, pass-by-reference, default arguments and overloading.
#include <iostream>
using namespace std;

void swapValues(int& a, int& b);
int area(int w, int h = 1);
int add(int a, int b) { return a + b; }
double add(double a, double b) { return a + b; }
int add(int a, int b, int c) { return a + b + c; }

void countDown(int& n) {
    while (n > 0) n--;
}

int main() {
    int x, y;
    cin >> x >> y;
    swapValues(x, y);
    cout << x << " " << y << endl;
    int nums[2] = {1, 2};
    swapValues(nums[0], nums[1]);
    cout << nums[0] << nums[1] << endl;
    cout << area(3) << " " << area(3, 4) << endl;
    cout << add(1, 2) << " " << add(1.5, 2.25) << " " << add(1, 2, 3) << endl;
    countDown(x);
    cout << x << endl;
    return 0;
}

void swapValues(int& a, int& b) {
    int t = a;
    a = b;
    b = t;
}

int area(int w, int h) {
    return w * h;
}
