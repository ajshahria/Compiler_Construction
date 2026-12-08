// flags: --run
// input: Ada
#include <iostream>
using namespace std;

int main() {
    char name[50];
    cout << "Enter your first name: ";
    cin >> name;
    cout << "Hello, " << name << "!" << endl;
    char greeting[] = "Hi";
    cout << greeting << ' ' << name[0] << name[1] << endl;
    return 0;
}
