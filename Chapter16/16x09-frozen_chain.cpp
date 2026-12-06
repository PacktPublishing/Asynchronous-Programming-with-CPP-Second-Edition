// 16x09-frozen_chain.cpp
// ======================
// A three-deep chain of coroutines, all suspended on one event, for 
// inspecting frozen and in-flight coroutine frames in GDB. 
// Build with Clang 21 or newer at -O0 -g so the frames carry __promise, 
// __coro_frame, and the suspension-point labels that Clang's 
// gdb_coro_debugging.py maps back to source lines:
//
//   clang++ -std=c++23 -O0 -g 16x09-frozen_chain.cpp -o 16x09-frozen_chain
//   gdb -q -x gdb_coro_debugging.py ./16x09-frozen_chain

#include <print>
#include <string>

#include "async_toolkit.hpp"

tk::event reply;

tk::task<int> read_record(int id) {
    int attempt = 1;
    co_await reply;     // All three freeze here
    int value = id * 100 + attempt;
    co_return value;    // In-flight breakpoint
}

tk::task<int> load_user(int id) {
    int cached = 0;
    int record = co_await read_record(id);
    co_return record + cached;
}

tk::task<int> handle_request(int id) {
    std::string route = "/users/" + std::to_string(id);
    int user = co_await load_user(id);
    co_return user;
}

[[gnu::noinline]] void frozen_here() { asm volatile(""); }  // Breakpoint target

int main() {
    auto result = tk::spawn(handle_request(7));
    frozen_here();      // Every frame is suspended
    reply.set();        // Resumes read_record inline
    std::println("result: {}", result.get());
}
