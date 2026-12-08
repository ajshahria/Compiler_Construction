#include <iostream>
#include <string>
using namespace std;

int main() {
    char c = 'x';
    char s[] = "ok";
    string t = "a\tb";
    t = t + c;
    cin >> s;
    cout << s << t << c + 1 << endl;
    return 0;
}
