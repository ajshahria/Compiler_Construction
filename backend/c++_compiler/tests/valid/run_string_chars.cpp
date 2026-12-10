// flags: --run
// input: hello
// s[i] = c, s[i] += 1, s[i]++ and --s[i] change one character of a string
// (output identical to g++).
#include <iostream>
#include <string>
using namespace std;

int main() {
    string s;
    cin >> s;
    s[0] = 'J';
    cout << s << endl;
    for (int i = 0; i < s.length(); i++)
        if (s[i] >= 'a' && s[i] <= 'z')
            s[i] = s[i] - 32;
    cout << s << endl;
    s[1] += 1;
    s[2]++;
    --s[3];
    cout << s << endl;
    string t = s;
    t[0] = 'x';
    cout << s << " " << t << endl;
    return 0;
}
