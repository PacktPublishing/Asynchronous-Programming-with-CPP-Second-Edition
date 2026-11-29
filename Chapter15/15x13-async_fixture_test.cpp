// 15x13-async_fixture_test.cpp
// ============================
// A GoogleTest fixture for coroutine tests.
// The fixture owns the executor, so every test gets a fresh one
// and its threads are joined in teardown.
// A TEST body is not a coroutine and cannot co_await, so run()
// takes a task, blocks on it with a timeout, and returns its result.
// The test logic itself is an immediately invoked coroutine lambda.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <future>
#include <stdexcept>

#include "async_toolkit.hpp"

using namespace std::chrono_literals;

tk::task<int> fetch_quantity(tk::executor& ex, int sku) {
    co_await tk::schedule_on(ex);
    if (sku < 0) throw std::invalid_argument("negative sku");
    co_return sku % 7;
}

class AsyncTest : public testing::Test {
   protected:
    template <class T>
    T run(tk::task<T> t, std::chrono::milliseconds limit = 5s) {
        auto f = tk::spawn(std::move(t));
        if (f.wait_for(limit) != std::future_status::ready) {
            ADD_FAILURE() << "task did not complete within " << limit.count()
                          << " ms";
            std::abort();  // The frame still references this fixture
        }
        return f.get();
    }

    tk::thread_pool pool{2};  // One per test, joined in teardown
};

TEST_F(AsyncTest, ReturnsTheQuantity) {
    EXPECT_EQ(run(fetch_quantity(pool, 10)), 3);
}

TEST_F(AsyncTest, SeveralAwaitsInOneTest) {
    run([&]() -> tk::task<> {  // [1]
        int a = co_await fetch_quantity(pool, 8);
        int b = co_await fetch_quantity(pool, 9);
        EXPECT_EQ(a + b, 3);  // [2]
    }());
}

TEST_F(AsyncTest, ExceptionReachesTheTest) {
    EXPECT_THROW(run(fetch_quantity(pool, -1)), std::invalid_argument);
}
