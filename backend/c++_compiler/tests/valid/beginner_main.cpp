#include <iostream>
using namespace std;

int main() {
    int a;
    int b = 3;
    cin >> a;
    cout << "Sum: " << a + b << endl;
    if (a > b) cout << "greater\n"; else cout << "not greater\n";

    for (int i = 0; i < 6; i = i + 1) {
        if (i == 2) continue;
        if (i == 4) break;
        cout << i << " ";
    }
    cout << endl;

    int n = 5;
    int f = 1;
    while (n > 0) {
        f = f * n;
        n = n - 1;
    }
    cout << "5! = " << f << endl;

    float avg = (a + b) / 2.0;
    cout << "avg " << avg << endl;
    cout << "ok? " << (avg > 2) << endl;
    return 0;
}
