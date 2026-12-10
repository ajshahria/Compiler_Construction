// flags: --run
// input:
#include <iostream>
using namespace std;

int main() {
    int arr[] = {10, 20, 30, 40, 50};
    for (int x : arr) {
        cout << x << " ";
    }
    cout << endl;

    int sum = 0;
    for (int x : arr) {
        if (x == 20) continue;
        if (x == 50) break;
        sum = sum + x;
    }
    cout << "sum = " << sum << endl;

    int small[3] = {1, 2, 3};
    for (int a : small)
        for (int b : small)
            cout << a * b << " ";
    cout << endl;

    float scaled[2] = {1.5, 2.5};
    for (float f : scaled) cout << f * 2 << " ";
    cout << endl;

    char word[] = "hey";
    for (char c : word)
        if (c != '\0') cout << c << '-';
    cout << endl;
    return 0;
}
