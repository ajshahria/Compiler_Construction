#include <iostream>
using namespace std;
int main() {
    int n = 20;
    int a = 0;
    int b = 1;
    cout << "Fibonacci: ";
    for (int i = 0; i < n; i = i + 1) {
        cout << a << " ";
        int t = a + b;
        a = b;
        b = t;
    }
    cout << endl;
    return 0;
}
