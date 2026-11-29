// 15x06-signed_overflow.cpp
// =========================
// A completion counter accumulates bytes in an int. 
// UndefinedBehaviorSanitizer reports the overflow at the addition 
// that causes it (CMake builds the 15x06-signed_overflow-ubsan 
// target with -fsanitize=undefined).

#include <print>

int main(int argc, char**) {
    const int chunk = 900'000 * argc;  // Bytes per completion, not a constant
    int total = 0;
    for (int i = 0; i < 3000; ++i)
        total += chunk;                // Overflows after 2386 completions
    std::println("total bytes: {}", total);
}
