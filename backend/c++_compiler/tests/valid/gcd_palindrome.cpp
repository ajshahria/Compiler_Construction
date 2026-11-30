#include <iostream>
using namespace std;

int main() {
    int a = 84;
    int b = 36;
    while (b != 0) {
        int r = a % b;
        a = b;
        b = r;
    }
    cout << "GCD = " << a << endl;

    int num = 12321;
    int rev = 0;
    int copy = num;
    while (copy > 0) {
        rev = rev * 10 + copy % 10;
        copy = copy / 10;
    }
    if (rev == num) cout << num << " is a palindrome" << endl;
    else cout << num << " is not a palindrome" << endl;
    return 0;
}
