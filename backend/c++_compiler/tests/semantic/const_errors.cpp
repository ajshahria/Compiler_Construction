// const variables cannot change, must start with a value, and only a const int can size an array.
#include <iostream>
using namespace std;

const int SIZE = 3;

int main() {
    const int limit = 10;
    limit = 5;
    limit++;
    const double rate;
    int n = 4;
    int a[n];
    const int nums[] = {1, 2};
    nums[0] = 7;
    cin >> limit;
    int ok[SIZE];
    ok[0] = limit;
    return 0;
}
