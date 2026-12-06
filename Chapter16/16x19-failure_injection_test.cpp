// 16x19-failure_injection_test.cpp
// ================================
// A scripted fake dependency. 
// fake_prices answers each item according to a script: a value, a failure, 
// one failure and then a value, or a hang. 
// The code under test, order_total(), retries each lookup once. 
// Running everything on the manual scheduler makes a hang deterministic: 
// nothing is queued and the task has not finished, so no timeout is needed 
// to detect it.

#include <gtest/gtest.h>

#include <chrono>
#include <future>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "async_toolkit.hpp"
#include "manual_scheduler.hpp"

using namespace std::chrono_literals;

class price_source {
   public:
    virtual ~price_source() = default;
    virtual tk::task<int> price(std::string item) = 0;
};

enum class behavior { answer, fail, fail_once, hang };

class fake_prices : public price_source {
   public:
    explicit fake_prices(tk::executor& ex) : ex_(ex) {}

    void script(std::string item, behavior b, int value = 0) {
        script_[std::move(item)] = {b, value};
    }
    void release_hung() { hung_.set(); }  // lets a hung call finish

    tk::task<int> price(std::string item) override {
        co_await tk::schedule_on(ex_);  // every answer is asynchronous
        auto& [b, value] = script_.at(item);
        switch (b) {
            case behavior::fail:
                throw std::runtime_error("price service unavailable: " + item);
            case behavior::fail_once:
                b = behavior::answer;
                throw std::runtime_error("transient failure: " + item);
            case behavior::hang:
                co_await hung_;
                break;
            case behavior::answer:
                break;
        }
        co_return value;
    }

   private:
    tk::executor& ex_;
    std::map<std::string, std::pair<behavior, int>> script_;
    tk::event hung_;
};

// Code under test: sum the prices, retrying each lookup once.
tk::task<int> order_total(price_source& prices,
                          std::vector<std::string> items) {
    int total = 0;
    for (const auto& item : items) {
        std::optional<int> p;
        try {
            p = co_await prices.price(item);
        } catch (const std::runtime_error&) { }   // No co_await in a handler
        if (!p) p = co_await prices.price(item);  // One retry
        total += *p;
    }
    co_return total;
}

TEST(FailureInjection, TransientFailureIsRetried) {
    manual_scheduler sched;
    fake_prices prices{sched};
    prices.script("apple", behavior::answer, 3);
    prices.script("pear", behavior::fail_once, 5);
    auto total = tk::spawn(order_total(prices, {"apple", "pear"}));
    sched.run_all();
    EXPECT_EQ(total.get(), 8);
}

TEST(FailureInjection, PersistentFailureReachesTheCaller) {
    manual_scheduler sched;
    fake_prices prices{sched};
    prices.script("apple", behavior::fail);
    auto total = tk::spawn(order_total(prices, {"apple"}));
    sched.run_all();
    EXPECT_THROW(total.get(), std::runtime_error);
}

TEST(FailureInjection, HangIsVisibleWithoutATimeout) {
    manual_scheduler sched;
    fake_prices prices{sched};
    prices.script("apple", behavior::hang, 3);
    auto total = tk::spawn(order_total(prices, {"apple"}));
    sched.run_all();
    EXPECT_EQ(sched.pending(), 0u);                                   // Nothing left to run
    EXPECT_EQ(total.wait_for(0s), std::future_status::timeout);  // And not done
    prices.release_hung();                                                     // Do not leak the frames
    EXPECT_EQ(total.get(), 3);
}
