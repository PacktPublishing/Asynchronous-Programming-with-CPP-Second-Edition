// 15x07-traced_run.cpp
// ====================
// Two requests, each a chain of three traced coroutines, run on a two-thread
// pool. Every coroutine's creation, suspensions, resumptions, and destruction
// are written to trace_clean.json in Chrome Trace Event format. 
// Open it in https://ui.perfetto.dev to see which thread ran each slice and 
// how long each coroutine spent suspended.

#include <print>

#include "coro_trace.hpp"

template <class T>
using traced_task = tk::task<T, tk::traced>;

traced_task<int> read_record(tk::executor& pool, int id) {
    co_await tk::schedule_on(pool);  // I/O
    co_return id * 10;
}

traced_task<int> load_user(tk::executor& pool, int id) {
    int record = co_await read_record(pool, id);
    co_await tk::schedule_on(pool);         // Post-processing
    co_return record + 1;
}

traced_task<int> handle_request(tk::executor& pool, int id) {
    co_await tk::schedule_on(pool);
    int user = co_await load_user(pool, id);  // Suspended @29 in the trace
    co_return user;
}

int main() {
    {
        tk::thread_pool pool{2};
        auto a = tk::spawn(handle_request(pool, 1));
        auto b = tk::spawn(handle_request(pool, 2));
        std::println("results: {} {}", a.get(), b.get());
    }
    auto& sink = tk::trace_sink::instance();
    std::println("live coroutine frames at exit: {}", sink.live.load());
    sink.write("trace_clean.json");
}
