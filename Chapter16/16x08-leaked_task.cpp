// 16x08-leaked_task.cpp
// =====================
// A request waits for a reply that never arrives. main gives up on it after a
// deadline and exits, and the suspended frames are never destroyed. 
// In the trace, handle_request and fetch_reply have a start and no end, and 
// the live counter reports the leak before the program exits.

#include <chrono>
#include <future>
#include <print>

#include "coro_trace.hpp"

using namespace std::chrono_literals;

template <class T>
using traced_task = tk::task<T, tk::traced>;

tk::event reply_arrived;       // Nobody ever calls set()

traced_task<int> fetch_reply(tk::executor& pool) {
    co_await tk::schedule_on(pool);
    co_await reply_arrived;    // Suspended @23 in the trace
    co_return 200;
}

traced_task<int> handle_request(tk::executor& pool, int id) {
    co_await tk::schedule_on(pool);
    if (id == 2) co_return co_await fetch_reply(pool);  // The lost request
    co_return 200;
}

int main() {
    {
        tk::thread_pool pool{2};
        auto a = tk::spawn(handle_request(pool, 1));
        auto b = tk::spawn(handle_request(pool, 2));
        std::println("request 1: {}", a.get());
        if (b.wait_for(100ms) == std::future_status::timeout)
            std::println("request 2: no reply after 100ms, giving up");
    }
    auto& sink = tk::trace_sink::instance();
    std::println("live coroutine frames at exit: {}", sink.live.load());
    sink.write("trace_leak.json");
}
