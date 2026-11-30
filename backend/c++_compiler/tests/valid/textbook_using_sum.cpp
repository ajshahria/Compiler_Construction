#include <iostream>
using namespace std;

int main() {
    int num1;
    int num2;
    int sum;

    num1 = 3;

    num2 = 4;

    sum = num1 + num2;

    // Notice how clean it is to chain outputs together
    cout << "The sum of " << num1 << " and " << num2 << " is " << sum << endl;

    return 0;
}
