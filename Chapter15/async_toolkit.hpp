// async_toolkit.hpp
// =================
// The shared toolkit for Chapter 15: one executor injection point (submit), one
// thread pool behind it, a lazy task<T> with continuations, a schedule_on()
// hop, and a task-local trace context that survives the hop. Every listing in
// the chapter builds on these pieces and nothing else.
//
// Builds with GCC 14 / Clang 18 (-std=c++23). No third-party dependencies.

#pragma once

#include <atomic>
#include <condition_variable>
#include <coroutine>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <print>
#include <source_location>
#include <stop_token>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace tk {

// --- The injection point: anything that can run a function later ------------
class executor {
   public:
    virtual ~executor() = default;
    virtual void submit(std::function<void()> work) = 0;
};

// --- Task-local trace context -----------------------------------------------
struct trace_context {
    std::uint64_t trace_id = 0;  // Unique per request
    std::uint64_t span_id = 0;   // Unique per unit of work inside it
    std::uint64_t parent_span_id =
        0;  // Span that started this one (0 for a root)
};
// While a coroutine runs, this points at the context in its promise.
// Outside any coroutine, it points at the thread's own default (trace 0).
inline thread_local trace_context thread_default{};
inline thread_local trace_context* current = &thread_default;
inline thread_local int worker_id = -1;  // -1: not a pool thread

inline trace_context& context() noexcept { return *current; }

// --- Structured trace line: who, which request, which span, what ------------
inline std::atomic<std::uint64_t> next_id{1};
inline std::uint64_t new_id() {
    return next_id.fetch_add(1, std::memory_order_relaxed);
}

inline void log(std::string_view what) {
    const auto& c = context();
    if (worker_id >= 0)
        std::println("[w{}] trace={} span={} parent={} {}", worker_id,
                     c.trace_id, c.span_id, c.parent_span_id, what);
    else
        std::println("[main] trace={} span={} parent={} {}", c.trace_id,
                     c.span_id, c.parent_span_id, what);
}

// --- A fixed-size thread pool -----------------------------------------------
class thread_pool final : public executor {
   public:
    explicit thread_pool(unsigned n) {
        for (unsigned i = 0; i < n; ++i)
            workers_.emplace_back(
                [this, i](std::stop_token st) { run(st, i); });
    }

    void submit(std::function<void()> work) override {
        {
            std::lock_guard lk{mtx_};
            queue_.push_back(std::move(work));
        }
        cv_.notify_one();
    }

   private:
    void run(std::stop_token st, unsigned id) {
        worker_id = static_cast<int>(id);
        for (;;) {
            std::function<void()> work;
            {
                std::unique_lock lk{mtx_};
                if (!cv_.wait(lk, st, [this] { return !queue_.empty(); }))
                    return;  // stop requested
                work = std::move(queue_.front());
                queue_.pop_front();
            }
            work();
            current = &thread_default;  // no coroutine owns this thread now
        }
    }

    std::mutex mtx_;
    std::condition_variable_any cv_;
    std::deque<std::function<void()>> queue_;
    std::vector<std::jthread> workers_;  // last: joined before the queue dies
};

// --- task<T>
// ------------------------------------------------------------------
namespace detail {

struct promise_base {
    explicit promise_base(std::source_location where) : origin(where) {}

    std::source_location origin;  // the coroutine's name and line
    std::coroutine_handle<> continuation = std::noop_coroutine();
    std::exception_ptr error;
    trace_context context = tk::context();  // a copy, inherited at creation

    auto initial_suspend() noexcept {
        struct install_context {
            promise_base* self;
            bool await_ready() const noexcept { return false; }
            void await_suspend(std::coroutine_handle<>) const noexcept {}
            void await_resume() const noexcept { current = &self->context; }
        };
        return install_context{this};
    }

    auto final_suspend() noexcept {
        struct resume_continuation {
            std::coroutine_handle<> next;
            bool await_ready() const noexcept { return false; }
            std::coroutine_handle<> await_suspend(
                std::coroutine_handle<>) noexcept {
                return next;  // Symmetric transfer
            }
            void await_resume() const noexcept {}
        };
        return resume_continuation{continuation};
    }

    void unhandled_exception() noexcept { error = std::current_exception(); }
};

template <class T>
struct result_store {
    std::optional<T> value;
    void return_value(T v) { value.emplace(std::move(v)); }
    T take() { return std::move(*value); }
};

template <>
struct result_store<void> {
    void return_void() noexcept {}
    void take() noexcept {}
};

template <class Base>
using untraced = Base;  // the default: no extra behavior on the promise

}  // namespace detail

template <class T = void, template <class> class Mixin = detail::untraced>
class [[nodiscard]] task {
   public:
    struct promise_type : Mixin<detail::promise_base>, detail::result_store<T> {
        // The default argument is evaluated where the promise is created, which
        // is inside the coroutine, so origin names the coroutine itself.
        promise_type(
            std::source_location where = std::source_location::current())
            : Mixin<detail::promise_base>(where) {}

        task get_return_object() {
            return task{
                std::coroutine_handle<promise_type>::from_promise(*this)};
        }
    };
    using handle_type = std::coroutine_handle<promise_type>;

    task(task&& other) noexcept : h_(std::exchange(other.h_, {})) {}
    ~task() {
        if (h_) h_.destroy();
    }

    struct awaiter {
        handle_type child;
        trace_context* parent_context = nullptr;

        bool await_ready() const noexcept { return false; }
        template <class P>
        std::coroutine_handle<> await_suspend(
            std::coroutine_handle<P> parent) noexcept {
            parent_context = &parent.promise().context;
            child.promise().continuation = parent;
            return child;  // start the child now
        }
        T await_resume() {
            current = parent_context;  // back in the parent
            if (child.promise().error)
                std::rethrow_exception(child.promise().error);
            return child.promise().take();
        }
    };
    awaiter operator co_await() && noexcept { return awaiter{h_}; }

   private:
    explicit task(handle_type h) : h_(h) {}
    handle_type h_;
};

// --- schedule_on(): resume the current coroutine on another executor
// ----------
struct hop_awaiter {
    executor& target;
    trace_context* context = nullptr;

    bool await_ready() const noexcept { return false; }
    template <class P>
    void await_suspend(std::coroutine_handle<P> h) {
        context = &h.promise().context;  // [1] before the handle escapes
        target.submit([h] { h.resume(); });
    }
    void await_resume() const noexcept { current = context; }  // [2]
};
inline hop_awaiter schedule_on(executor& ex) noexcept {
    return hop_awaiter{ex};
}

// --- event: a one-shot signal one coroutine can wait on (single-threaded)
// -----
class event {
   public:
    bool await_ready() const noexcept { return set_; }
    template <class P>
    void await_suspend(std::coroutine_handle<P> h) noexcept {
        context_ = &h.promise().context;
        waiter_ = h;
    }
    void await_resume() const noexcept {
        if (context_) current = context_;
    }

    void set() {
        set_ = true;
        if (auto h = std::exchange(waiter_, {})) h.resume();  // resumes inline
    }

   private:
    bool set_ = false;
    std::coroutine_handle<> waiter_;
    trace_context* context_ = nullptr;
};

// --- spawn(): start a task from ordinary code and get a future for it
// ---------
namespace detail {
// Starts suspended, and spawn() resumes it once the coroutine call has
// returned. If it started eagerly, a pool thread could resume and finish it
// while that call was still running, and GCC 15 updates a frame reference
// count on both sides without synchronization (a data race TSan reports).
struct detached {
    struct promise_type : promise_base {
        promise_type(
            std::source_location where = std::source_location::current())
            : promise_base(where) {}
        detached get_return_object() noexcept {
            return {std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
    };
    std::coroutine_handle<promise_type> start;
};
}  // namespace detail

template <class T, template <class> class M>
std::future<T> spawn(task<T, M> t) {
    std::promise<T> p;
    auto f = p.get_future();
    trace_context* caller = current;
    auto d = [](task<T, M> t, std::promise<T> p) -> detail::detached {
        try {
            if constexpr (std::is_void_v<T>) {
                co_await std::move(t);
                p.set_value();
            } else {
                p.set_value(co_await std::move(t));
            }
        } catch (...) {
            p.set_exception(std::current_exception());
        }
    }(std::move(t), std::move(p));
    d.start.resume();  // runs the task up to its first suspension
    current = caller;  // the task may have run inline
    return f;
}

template <class T, template <class> class M>
T sync_wait(task<T, M> t) {
    return spawn(std::move(t)).get();
}

}  // namespace tk
