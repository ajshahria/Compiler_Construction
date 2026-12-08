// Reads two numbers with cin, then prints. See how cin becomes 'read' in the TAC.
#include <iostream>
using namespace std;

int main() {
    int count;
    float price;
    cin >> count >> price;
    cout << count << " items x " << price << " = " << count * price << endl;
    return 0;
}
