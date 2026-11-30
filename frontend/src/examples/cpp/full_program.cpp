// A full C++ program: for, if/else, nested blocks and cout.
#include <iostream>
using namespace std;

int main() {
    int sum = 0;
    for (int i = 1; i <= 5; i = i + 1) {
        sum = sum + i * i;
    }
    float average = sum / 5.0;
    bool big = sum > 50;

    if (sum % 3 == 0) {
        cout << "divisible by 3" << endl;
    } else {
        cout << "not divisible by 3" << endl;
    }
    if (big) {
        cout << "sum = " << sum << ", average = " << average << endl;
    }
    return 0;
}
