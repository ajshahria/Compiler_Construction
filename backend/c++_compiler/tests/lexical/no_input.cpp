// This language has no input: cin is reported as a lexical error.
#include <iostream>
using namespace std;

int main() {
    int n;
    cin >> n;
    std::cin >> n;
    cout << n << endl;
    return 0;
}
