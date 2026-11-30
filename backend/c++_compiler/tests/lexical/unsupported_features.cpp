// The C++ operators this compiler leaves out (+= -= *= /= and ?:) are reported clearly.
#include <iostream>
using namespace std;

int main() {
    int i = 0;
    i++;
    i += 2;
    i *= 3;
    int m = i > 0 ? 1 : 2;
    return 0;
}
