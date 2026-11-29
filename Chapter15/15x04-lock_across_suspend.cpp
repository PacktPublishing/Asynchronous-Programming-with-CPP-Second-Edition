// 15x04-lock_across_suspend.cpp
// =============================
// Suspending while holding a lock deadlocks the executor. On a one-thread
// pool, task A takes the lock and hops, which queues its resumption behind
// task B. B runs on the only worker and blocks on the lock, so A can never 
// be resumed to release it. A watchdog in main reports the hang instead of
// waiting forever.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <mutex>
#include <print>

#include "async_toolkit.hpp"

using namespace std::chrono_literals;

std::mutex m;

tk::task<> holder(tk::executor& pool) {
    co_await tk::schedule_on(pool);
    std::unique_lock lk{m};
    std::println("A: locked, now suspending");
    co_await tk::schedule_on(pool);     // Suspends with the lock held
    std::println("A: resumed");         // Never printed
}

tk::task<> waiter(tk::executor& pool) {
    co_await tk::schedule_on(pool);
    std::println("B: waiting for the lock on the only worker");
    std::lock_guard lk{m};                // Blocks the thread A needs
    std::println("B: got the lock");    // Never printed
}

int main() {
    auto* pool =
        new tk::thread_pool{1};  // leaked on purpose: its worker never returns
    auto a = tk::spawn(holder(*pool));
    auto b = tk::spawn(waiter(*pool));
    if (a.wait_for(1s) == std::future_status::timeout &&
        b.wait_for(0s) == std::future_status::timeout) {
        std::println("watchdog: no progress after 1s, executor is deadlocked");
        std::fflush(stdout);
        std::_Exit(1);
    }
}
