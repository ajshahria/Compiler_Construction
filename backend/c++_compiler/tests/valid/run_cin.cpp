// flags: --run
// input: 6 2.5 true
#include <iostream>
using namespace std;

int fact(int n) {
    if (n <= 1) return 1;
    return n * fact(n - 1);
}

int main() {
    int n;
    float price;
    bool member;
    int a[3];
    int i;
    cin >> n >> price >> member;
    for (i = 0; i < 3; i++) a[i] = n * i;
    cout << n << "! = " << fact(n) << endl;
    cout << "total: " << n * price << endl;
    cout << "member: " << member << endl;
    cout << a[0] << " " << a[1] << " " << a[2] << endl;
    return 0;
}
