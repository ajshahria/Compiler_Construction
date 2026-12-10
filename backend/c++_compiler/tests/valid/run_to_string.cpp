// flags: --run
// input:
#include <iostream>
#include <string>
using namespace std;

int main() {
    std::string sum = std::to_string(5) + "3";
    cout << "Sum: " << sum << endl;
    int n = 42;
    float f = 2.5;
    char c = '3';
    bool b = true;
    cout << to_string(n) + "|" + to_string(f) + "|" + to_string(c) + "|" + to_string(b) << endl;
    string label = "n*2 = " + to_string(n * 2);
    cout << label << endl;
    return 0;
}
