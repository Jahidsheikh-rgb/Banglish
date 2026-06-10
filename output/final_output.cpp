#include <iostream>
using namespace std;
int main() {
    int check = 85;
    if (check == 100) {
    cout << "Perfect Score!" << endl;
    }
    else if (check > 80) {
    cout << "Great Job!" << endl;
    }
    else {
    cout << "Keep Trying!" << endl;
    }
    for (int i = 0; i < 3; i++) {
    cout << "Loop Index:" << endl;
    cout << i << endl;
    }
    return 0;
}
