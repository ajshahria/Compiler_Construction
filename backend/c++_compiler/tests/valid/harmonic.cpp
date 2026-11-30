#include <iostream>
#include <cmath>
using namespace std;
int main() {
    int n = 5;
    float total = 0.0;
    for (int i = 1; i <= n; i = i + 1) total = total + 1.0 / i;
    cout << "H5 = " << total << endl;
    int x = 17;
    cout << x % 2 << endl;
    return 0;
}
