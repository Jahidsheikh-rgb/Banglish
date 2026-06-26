// ---------------------------------------------------------------
// Banglish runtime helpers
// ---------------------------------------------------------------
#include <iostream>
#include <string>

static std::string __banglish_input() {
    std::string __s;
    std::getline(std::cin, __s);
    return __s;
}

int main() {
    int i = 0;
    for (i = 0; (i < 10); (i++)) {
        std::cout << i << '\n';
    }
    return 0;
}
