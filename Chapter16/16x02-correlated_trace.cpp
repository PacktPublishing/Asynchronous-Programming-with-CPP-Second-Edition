// 16x02-correlated_trace.cpp
// ==========================
// Two requests run concurrently on a three-thread pool. Each request gets a
// trace id and each unit of work inside it a span id that records its parent,
// so the interleaved log can be regrouped by request after the fact. Causality
// comes from the ids, not from the order in which the lines were printed.

#include <format>
#include <string>

#include "async_toolkit.hpp"

using namespace std::chrono_literals;

// A child span: the promise copied the caller's context at creation, so the
// caller's span becomes the parent before this span takes a new id.
tk::task<int> lookup(tk::executor& pool, std::string key) {
    auto& ctx = tk::context();
    ctx.parent_span_id = ctx.span_id;  // The caller's span
    ctx.span_id = tk::new_id();        // This child's own span
    co_await tk::schedule_on(pool);
    tk::log(std::format("lookup {}", key));
    co_return static_cast<int>(key.size());
}

tk::task<int> handle_request(tk::executor& pool, std::string user) {
    tk::context() = {.trace_id = tk::new_id(), .span_id = tk::new_id()};
    tk::log(std::format("request for {}", user));
    co_await tk::schedule_on(pool);
    int a = co_await lookup(pool, user + ".profile");
    int b = co_await lookup(pool, user + ".orders");
    tk::log(std::format("reply {} bytes", a + b));
    co_return a + b;
}

int main() {
    tk::thread_pool pool{3};
    auto r1 = tk::spawn(handle_request(pool, "ada"));
    auto r2 = tk::spawn(handle_request(pool, "grace"));
    r1.get();
    r2.get();
}
