// flags: --run
// input: Ada Lovelace
#include <iostream>
#include <string>
using namespace std;

string greet(string who) {
    return "Hello, " + who + "!";
}

int main() {
    string first;
    string last;
    cin >> first >> last;
    string full = first + ' ' + last;
    cout << greet(full) << endl;
    string copy = full;
    if (copy == full) cout << "same" << endl;
    if (first != "Ada") cout << "not Ada" << endl;
    else cout << "Ada again" << endl;
    string empty;
    cout << "[" << empty << "]" << endl;
    return 0;
}
