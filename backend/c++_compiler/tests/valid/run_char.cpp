// flags: --run
// input: y Q
#include <iostream>
using namespace std;

int main() {
    char c = 'A';
    cout << c << " " << c + 1 << endl;
    char next = c + 2;
    cout << next << '\n';
    int code = c;
    cout << "code " << code << endl;
    char answer;
    cin >> answer;
    switch (answer) {
        case 'y': cout << "yes" << endl; break;
        case 'n': cout << "no" << endl; break;
        default: cout << "?" << endl;
    }
    char letter;
    cin >> letter;
    if (letter >= 'A' && letter <= 'Z') {
        char lower = letter - 'A' + 'a';
        cout << letter << " -> " << lower << endl;
    }
    char word[4] = {'a', 'b', 'c', '\0'};
    for (int i = 0; i < 3; i++) cout << word[i];
    cout << endl;
    return 0;
}
