// 15x05-dangling_reference.cpp
// ============================
// A lazy task that takes its argument by reference outlives the argument. 
// The temporary string dies at the end of the full-expression that created 
// the task, but the coroutine body does not run until the task is awaited, 
// so it reads freed memory. AddressSanitizer reports it (CMake builds the
// 15x05-dangling_reference-asan target with -fsanitize=address).

#include <algorithm>
#include <print>
#include <string>

#include "async_toolkit.hpp"

tk::task<long> count_words(
    const std::string& text) {                        // [1] Reference parameter
    co_return std::ranges::count(text, ' ') + 1;
}

int main() {
    auto words = count_words(std::string(64, 'x') +
                             " and more words");       // [2] Temporary dies here
    std::println("{} words",
                 tk::sync_wait(std::move(words)));  // [3] Body runs now
}
