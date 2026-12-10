// flags: --run
// input: hello
// The library: max, min, abs, fabs, sqrt (also std::), s.length(), s.size()
// and s[i] (output identical to g++).
#include <bits/stdc++.h>
using namespace std;

int main() {
    string word;
    cin >> word;
    int a = 7, b = -12;
    double d = -2.25;
    cout << max(a, b) << " " << min(a, b) << " " << abs(b) << endl;
    cout << std::max(2.5, 1.5) << " " << fabs(d) << " " << abs(d) << endl;
    cout << sqrt(16) << " " << sqrt(2.0) << endl;
    cout << word.length() << " " << word.size() << endl;
    for (int i = word.length() - 1; i >= 0; i--)
        cout << word[i];
    cout << endl;
    int vowels = 0;
    for (int i = 0; i < word.size(); i++)
        if (word[i] == 'a' || word[i] == 'e' || word[i] == 'o')
            vowels++;
    cout << "vowels: " << vowels << endl;
    char big = max('a', word[0]);
    cout << big << endl;
    return 0;
}
