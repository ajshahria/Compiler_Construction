// flags: --run
// input: 3 9 1 7
// Array parameters, 2D arrays, sizeof, arrays of strings and array sizes from a const int.
#include <iostream>
#include <string>
using namespace std;

const int ROWS = 2;
const int COLS = 3;

void sortArray(int a[], int n) {
    for (int i = 0; i < n - 1; i++)
        for (int j = 0; j < n - 1 - i; j++)
            if (a[j] > a[j + 1]) {
                int t = a[j];
                a[j] = a[j + 1];
                a[j + 1] = t;
            }
}

int sumMatrix(int m[][COLS], int rows) {
    int s = 0;
    for (int i = 0; i < rows; i++)
        for (int j = 0; j < COLS; j++) s += m[i][j];
    return s;
}

int main() {
    int values[4];
    for (int i = 0; i < 4; i++) cin >> values[i];
    sortArray(values, 4);
    int n = sizeof(values) / sizeof(values[0]);
    for (int i = 0; i < n; i++) cout << values[i] << " ";
    cout << endl;

    int grid[ROWS][COLS] = {{1, 2, 3}, {4, 5}};
    grid[1][2] = 6;
    cout << sumMatrix(grid, ROWS) << " " << grid[1][1] << " " << sizeof(grid) / sizeof(grid[0]) << endl;

    int table[3][3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) table[i][j] = i * j;
    cout << table[2][2] << " " << table[1][2] << endl;

    string names[3] = {"Ana", "Ben", "Cy"};
    names[2] = names[2] + "rus";
    for (int i = 0; i < 3; i++) cout << names[i] << (i < 2 ? ", " : "\n");

    double scores[] = {1.5, 2.5, 3.5};
    double total = 0;
    for (double s : scores) total += s;
    cout << total / (sizeof(scores) / sizeof(scores[0])) << endl;
    return 0;
}
