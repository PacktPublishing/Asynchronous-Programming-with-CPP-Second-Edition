// 16x11-sleep_vs_completion_test.cpp
// ==================================
// The same asynchronous call tested two ways. The sleep-based test guesses how
// long the work takes and fails whenever the guess is wrong. The dependency's
// latency has a tail, so it fails a few percent of the time.
// The completion-based test waits for the result itself, returns as soon as
// it arrives, and uses a generous timeout only to turn a hang into a failure.
//
// The sleep-based test is DISABLED_ so the suite stays green. Measure it with
//   ./16x11-sleep_vs_completion_test --gtest_also_run_disabled_tests
//       --gtest_filter='*Sleep*' --gtest_repeat=200 --gtest_brief=1

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <random>
#include <thread>

#include "async_toolkit.hpp"

using namespace std::chrono_literals;

// Simulated dependency: usually 5-15 ms, one call in twenty 40-80 ms.
std::chrono::milliseconds latency() {
    thread_local std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<int> pick{1, 20}, fast{5, 15}, slow{40, 80};
    return std::chrono::milliseconds{pick(rng) == 1 ? slow(rng) : fast(rng)};
}

void fetch_price(tk::executor& ex, std::function<void(int)> on_done) {
    ex.submit([on_done = std::move(on_done)] {
        std::this_thread::sleep_for(latency());
        on_done(42);
    });
}

TEST(FetchPrice, DISABLED_SleepThenCheck) {
    std::atomic<int> price{0};  // Outlives the pool, which joins a late callback
    tk::thread_pool pool{1};
    fetch_price(pool, [&](int p) { price = p; });
    std::this_thread::sleep_for(30ms);  // Guessed waiting time
    EXPECT_EQ(price.load(), 42);
}

TEST(FetchPrice, WaitForCompletion) {
    std::promise<int> done;
    auto price = done.get_future();
    tk::thread_pool pool{1};
    fetch_price(pool, [&](int p) { done.set_value(p); });
    ASSERT_EQ(price.wait_for(5s), std::future_status::ready)
        << "fetch_price never completed";
    EXPECT_EQ(price.get(), 42);
}
