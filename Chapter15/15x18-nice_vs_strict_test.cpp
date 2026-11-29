// 15x18-nice_vs_strict_test.cpp
// =============================
// Choosing mock strictness for an executor. A NiceMock accepts unexpected hops
// silently, and its default action for submit() does nothing, which drops the
// continuation: the task is left suspended forever. A StrictMock turns an
// unexpected hop into a test failure. The DISABLED_ test shows that failure:
//   ./15x18-nice_vs_strict_test --gtest_also_run_disabled_tests

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <future>
#include <utility>

#include "async_toolkit.hpp"
#include "manual_scheduler.hpp"

using namespace std::chrono_literals;
using testing::_;
using testing::NiceMock;
using testing::StrictMock;

class mock_executor : public tk::executor {
   public:
    MOCK_METHOD(void, submit, (std::function<void()> work), (override));
};

// After a refactoring, the audit log is written on the CPU executor, 
// adding one more hop.
tk::task<int> handle_request(tk::executor& io, tk::executor& cpu, int payload) {
    co_await tk::schedule_on(io);
    co_await tk::schedule_on(cpu);
    int reply = payload * 2;
    co_await tk::schedule_on(cpu);  // The new hop
    co_await tk::schedule_on(io);
    co_return reply;
}

TEST(Strictness, NiceMockWithoutDefaultDropsTheContinuation) {
    manual_scheduler runner;
    NiceMock<mock_executor> io, cpu;  // No ON_CALL: submit() does nothing
    auto reply = tk::spawn(handle_request(io, cpu, 21));
    runner.run_all();
    EXPECT_EQ(runner.pending(), 0u);
    EXPECT_EQ(reply.wait_for(0s),
              std::future_status::timeout);  // suspended forever
}

TEST(Strictness, NiceMockWithForwardingDefaultRuns) {
    manual_scheduler runner;
    NiceMock<mock_executor> io, cpu;
    auto forward = [&](std::function<void()> work) {
        runner.submit(std::move(work));
    };
    ON_CALL(io, submit).WillByDefault(forward);
    ON_CALL(cpu, submit).WillByDefault(forward);
    auto reply = tk::spawn(handle_request(io, cpu, 21));
    runner.run_all();
    EXPECT_EQ(reply.get(), 42);  // The extra hop went unnoticed
}

TEST(Strictness, DISABLED_StrictMockCatchesTheExtraHop) {
    manual_scheduler runner;
    StrictMock<mock_executor> io, cpu;
    auto forward = [&](std::function<void()> work) {
        runner.submit(std::move(work));
    };
    EXPECT_CALL(io, submit).Times(2).WillRepeatedly(forward);
    EXPECT_CALL(cpu, submit)
        .Times(1)
        .WillRepeatedly(forward);  // The contract: one CPU hop
    auto reply = tk::spawn(handle_request(io, cpu, 21));
    runner.run_all();
    ASSERT_EQ(reply.wait_for(0s),
              std::future_status::ready);  // The rejected hop was dropped
    EXPECT_EQ(reply.get(), 42);
}
