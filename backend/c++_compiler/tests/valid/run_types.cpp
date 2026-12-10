// flags: --run
// input: 20
// double, long long, short, unsigned and const.
#include <iostream>
#include <string>
using namespace std;

const int LIMIT = 3;
const double PI = 3.14159;

long long factorial(int n) {
    long long result = 1;
    for (int i = 2; i <= n; i++) result *= i;
    return result;
}

int main() {
    int n;
    cin >> n;
    cout << n << "! = " << factorial(n) << endl;
    long long big = 10000000000LL;
    cout << big * 3 << " " << big / 7 << endl;
    int overflow = 2147483647;
    overflow = overflow + 1;
    cout << overflow << endl;
    short s = 12;
    unsigned int u = 40;
    unsigned long count = 7;
    cout << s + u + count << endl;
    double area = PI * 2.0 * 2.0;
    cout << area << endl;
    for (int i = 0; i < LIMIT; i++) cout << i;
    cout << endl;
    const string name = "Tricora";
    cout << name << " " << sizeof(int) << " " << sizeof(double) << " " << sizeof(char) << endl;
    return 0;
}
