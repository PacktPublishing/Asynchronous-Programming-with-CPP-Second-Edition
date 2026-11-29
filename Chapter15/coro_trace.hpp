// coro_trace.hpp
// ==============
// A promise_type mixin that records every coroutine's life as Chrome Trace
// Event JSON: creation and destruction as an async span keyed by the frame
// address, every suspension as a nested span labeled with its source line, and
// every running interval as a slice on the thread that ran it. Load the file
// that trace_sink::write() produces into https://ui.perfetto.dev.
//
// Usage:  tk::task<int, tk::traced> my_coroutine() { ... }

#pragma once

#include <atomic>
#include <chrono>
#include <coroutine>
#include <cstdint>
#include <cstdio>
#include <format>
#include <mutex>
#include <set>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "async_toolkit.hpp"

namespace tk {

// --- Where the events go
// ------------------------------------------------------
class trace_sink {
   public:
    static trace_sink& instance() {
        static trace_sink s;
        return s;
    }

    void emit(char phase, std::string_view name, const void* frame,
              int line = 0) {
        using namespace std::chrono;
        const double us =
            duration<double, std::micro>(steady_clock::now() - t0_).count();
        const int tid = worker_id + 2;  // main = 1, worker n = n + 2
        std::string ev;
        if (phase == 'B' || phase == 'E')  // running slice on a thread
            ev = std::format(
                R"({{"ph":"{}","name":"{}","ts":{:.1f},"pid":1,"tid":{}}})",
                phase, name, us, tid);
        else  // async span: b / e / n
            ev = std::format(
                R"({{"ph":"{}","cat":"coro","name":"{}","id":"{}",)"
                R"("ts":{:.1f},"pid":1,"tid":{},"args":{{"line":{}}}}})",
                phase, name, frame, us, tid, line);
        std::lock_guard lk{mtx_};
        events_.push_back(std::move(ev));
        tids_.insert(tid);
    }

    std::atomic<int> live{0};  // frames created, not yet destroyed

    void write(const char* path) {
        std::lock_guard lk{mtx_};
        std::FILE* f = std::fopen(path, "w");
        std::fputs("[\n", f);
        for (int tid : tids_)
            std::fprintf(
                f,
                R"({"ph":"M","name":"thread_name","pid":1,"tid":%d,)"
                R"("args":{"name":"%s"}},)"
                "\n",
                tid,
                tid == 1 ? "main" : std::format("worker {}", tid - 2).c_str());
        for (std::size_t i = 0; i < events_.size(); ++i)
            std::fprintf(f, "%s%s\n", events_[i].c_str(),
                         i + 1 < events_.size() ? "," : "");
        std::fputs("]\n", f);
        std::fclose(f);
    }

   private:
    std::chrono::steady_clock::time_point t0_ =
        std::chrono::steady_clock::now();
    std::mutex mtx_;
    std::vector<std::string> events_;
    std::set<int> tids_;
};

// --- Short coroutine name from source_location::function_name()
// ---------------
inline std::string coro_name(std::source_location where) {
    std::string_view f = where.function_name();  // "tk::task<int> load(int)"
    f = f.substr(0, f.find('('));
    if (auto sp = f.rfind(' '); sp != std::string_view::npos)
        f = f.substr(sp + 1);
    return std::string(f);
}

// --- The mixin
// ----------------------------------------------------------------
template <class Base>
struct traced : Base {
    std::string name;

    explicit traced(std::source_location where)
        : Base(where), name(coro_name(where)) {
        ++sink().live;
        sink().emit('b', name, this);  // [1] Created
        sink().emit('b', "suspended @start", this, where.line());
    }
    ~traced() {
        --sink().live;
        sink().emit('e', name, this);  // [2] Destroyed
    }

    auto initial_suspend() noexcept { return wrap(Base::initial_suspend(), 0); }
    auto final_suspend() noexcept {
        sink().emit('E', name, this);  // [3] Last slice ends
        return Base::final_suspend();
    }
    template <class A>
    auto await_transform(
        A&& a, std::source_location at = std::source_location::current()) {
        return wrap(get_awaiter(std::forward<A>(a)),
                    at.line());  // [4] Every co_await
    }

   private:
    static trace_sink& sink() { return trace_sink::instance(); }

    template <class A>
    static decltype(auto) get_awaiter(A&& a) {
        if constexpr (requires { std::forward<A>(a).operator co_await(); })
            return std::forward<A>(a).operator co_await();
        else
            return std::forward<A>(a);
    }

    template <class Inner>
    struct awaiter {
        Inner inner;
        traced* self;
        int line;
        std::string label =
            line ? std::format("suspended @{}", line) : "suspended @start";

        bool await_ready() { return inner.await_ready(); }
        template <class P>
        decltype(auto) await_suspend(std::coroutine_handle<P> h) {
            if (line != 0) {  // [5] Leaves the thread
                self->sink().emit('E', self->name, self);
                self->sink().emit('b', label, self, line);
            }
            return inner.await_suspend(h);  // May resume elsewhere
        }
        decltype(auto) await_resume() {
            self->sink().emit('e', label, self);  // [6] Back on a thread
            self->sink().emit('B', self->name, self);
            return inner.await_resume();
        }
    };

    template <class Inner>
    auto wrap(Inner&& inner, int line) {
        return awaiter<std::remove_cvref_t<Inner>>{std::forward<Inner>(inner),
                                                   this, line};
    }
};

}  // namespace tk
