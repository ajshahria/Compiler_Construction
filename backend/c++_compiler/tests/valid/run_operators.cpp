// flags: --run
// input: 7
// Everyday C++ operators: += -= *= /= %=, ++ and -- inside expressions, ?:, casts,
// bitwise operators, x = y = 0, commas in for, hex and suffixed literals, numbers as conditions.
#include <iostream>
using namespace std;

int main() {
    int n;
    cin >> n;
    int total = 10;
    total += n;
    total -= 2;
    total *= 3;
    total /= 2;
    total %= 7;
    cout << "compound " << total << endl;

    int i = 5;
    int a = i++;
    int b = ++i;
    int c = i--;
    cout << "inc " << a << " " << b << " " << c << " " << i << endl;
    int arr[3] = {1, 2, 3};
    int k = 0;
    arr[k++] += 10;
    cout << "elements " << arr[0] << " " << arr[1] << " " << k << endl;

    int big = n > 5 ? 100 : 200;
    cout << "ternary " << big << " " << (n % 2 == 0 ? "even" : "odd") << endl;

    double avg = (double)n / 2;
    int whole = (int)3.99;
    char letter = (char)66;
    int code = int('A');
    double half = static_cast<double>(n) / 4;
    cout << "casts " << avg << " " << whole << " " << letter << " " << code << " " << half << endl;

    int flags = 0x1F;
    cout << "bits " << (flags & 6) << " " << (flags | 32) << " " << (flags ^ 1) << " "
         << (1 << 4) << " " << (flags >> 2) << " " << (~0) << endl;

    int x, y, z;
    x = y = z = n;
    cout << "chain " << x + y + z << endl;

    for (int p = 0, q = 4; p < q; p++, q--) cout << p << q << " ";
    cout << endl;

    float f = 2.5f;
    long l = 100L;
    double e = 1e3;
    cout << "literals " << f << " " << l << " " << e << endl;

    int count = 3;
    while (count) {
        cout << count;
        count--;
    }
    if (!count && n) cout << " zero" << endl;
    return 0;
}
