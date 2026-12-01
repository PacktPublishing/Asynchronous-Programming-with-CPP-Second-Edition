// 16x20-sender_channels_test.cpp
// ==============================
// Driving the error and stopped channels on purpose. 
// when_all() runs a shipping lookup and a price lookup. 
// When one fails, when_all() requests stop on the other. 
// On the manual scheduler the order is fixed, so the test can assert exactly 
// which step of the sibling ran and which was cancelled. 
// A lookup whose caller gives up while it is queued completes with set_stopped(), 
// which is not an error: sync_wait() returns an empty optional instead of throwing.
//
// Requires NVIDIA stdexec. CMake builds it only when STDEXEC_FOUND.

#include <gtest/gtest.h>

#include <stdexcept>

#include "executor_scheduler.hpp"
#include "manual_scheduler.hpp"

TEST(SenderChannels, ErrorInOneBranchStopsTheOther) {
    manual_scheduler sched;
    executor_scheduler s{sched};
    int steps = 0;

    auto shipping = ex::schedule(s)    // Two hops
                    | ex::then([&] {
                          ++steps;
                          return 3;
                      }) |
                    ex::continues_on(s) | ex::then([&](int cost) {
                        ++steps;
                        return cost * 2;
                    });
    auto price = ex::schedule(s)       // Fails on its first hop
                 | ex::then([]() -> int {
                       throw std::runtime_error("price service unavailable");
                   });

    ex::counting_scope scope;
    auto both = ex::spawn_future(
        ex::when_all(std::move(shipping), std::move(price)), scope.get_token());
    EXPECT_EQ(sched.run_all(), 3u);  // shipping, price, shipping's second hop

    EXPECT_EQ(steps, 1);             // The second step saw the stop request and never ran
    EXPECT_THROW(ex::sync_wait(std::move(both)), std::runtime_error);
    ex::sync_wait(scope.join());
}

TEST(SenderChannels, StoppedIsNotAnError) {
    manual_scheduler sched;
    executor_scheduler s{sched};
    ex::inplace_stop_source caller;
    bool ran = false;

    auto lookup =
        ex::write_env(ex::schedule(s) | ex::then([&] {
                          ran = true;
                          return 3;
                      }),
                      ex::prop{ex::get_stop_token, caller.get_token()});  // [1]

    ex::counting_scope scope;
    auto result = ex::spawn_future(std::move(lookup), scope.get_token());
    caller.request_stop();              // [2] The caller gives up while the hop is queued
    sched.run_all();

    EXPECT_FALSE(ran);
    EXPECT_FALSE(ex::sync_wait(std::move(result))
                     .has_value());     // [3] No value, and no exception
    ex::sync_wait(scope.join());
}
