// 16x01-lost_context.cpp
// ======================
// A thread_local trace id does not survive a scheduler hop. naive_hop resumes
// the coroutine on a pool thread and leaves that thread's context in place, so
// every log line after the hop is attributed to no request at all. The
// toolkit's schedule_on() carries the context in the promise and reinstalls it.

#include "async_toolkit.hpp"

// Resumes on the pool but restores nothing.
struct naive_hop {
    tk::executor& target;
    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<> h) {
        target.submit([h] { h.resume(); });
    }
    void await_resume() const noexcept {}
};

tk::task<> handle_naive(tk::executor& pool) {
    tk::log("before the hop");
    co_await naive_hop{pool};
    tk::log("after naive_hop");
}

tk::task<> handle_carried(tk::executor& pool) {
    tk::log("before the hop");
    co_await tk::schedule_on(pool);
    tk::log("after schedule_on");
}

int main() {
    tk::thread_pool pool{1};

    tk::context() = {.trace_id = 41, .span_id = 1};
    tk::sync_wait(handle_naive(pool));

    tk::context() = {.trace_id = 42, .span_id = 1};
    tk::sync_wait(handle_carried(pool));
}
