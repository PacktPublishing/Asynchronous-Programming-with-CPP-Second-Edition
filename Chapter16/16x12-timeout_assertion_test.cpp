// 16x12-timeout_assertion_test.cpp
// ================================
// A timeout as an assertion. completes_within() waits for a future and turns
// "still not done" into an ordinary test failure with a message, so a lost
// completion fails one test instead of hanging the whole CI job. It never
// asserts on elapsed time: the limit is a ceiling, not an expectation.
//
// LostReply is DISABLED_ because it demonstrates a failure. Run it with
//   ./16x12-timeout_assertion_test --gtest_also_run_disabled_tests

#include <gtest/gtest.h>

#include <chrono>
#include <future>

#include "async_toolkit.hpp"

using namespace std::chrono_literals;

template <class T>
testing::AssertionResult completes_within(std::future<T>& f,
                                          std::chrono::milliseconds limit) {
    if (f.wait_for(limit) == std::future_status::ready)
        return testing::AssertionSuccess();
    return testing::AssertionFailure()
           << "the operation did not complete within " << limit.count()
           << " ms";
}

tk::task<int> fetch_status(tk::executor& ex, tk::event& reply) {
    co_await tk::schedule_on(ex);
    co_await reply;
    co_return 200;
}

TEST(Timeouts, ReplyArrives) {
    tk::thread_pool pool{1};
    tk::event reply;
    reply.set();       // Already signaled
    auto status = tk::spawn(fetch_status(pool, reply));
    ASSERT_TRUE(completes_within(status, 2s));
    EXPECT_EQ(status.get(), 200);
}

TEST(Timeouts, DISABLED_LostReply) {
    tk::thread_pool pool{1};
    tk::event reply;  // Never signaled
    auto status = tk::spawn(fetch_status(pool, reply));
    ASSERT_TRUE(completes_within(status, 200ms));
}
