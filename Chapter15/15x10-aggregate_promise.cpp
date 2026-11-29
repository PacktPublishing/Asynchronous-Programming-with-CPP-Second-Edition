// 15x10-aggregate_promise.cpp
// ===========================
// A promise_type with no user-declared constructor is an aggregate, and 
// since C++20 (P0960) an aggregate can be initialized with parentheses. 
// The promise is therefore constructible from the coroutine's arguments, 
// so [dcl.fct.def.coroutine]/5 uses them and they overwrite the default 
// member initializers. Declaring a default constructor makes the type a 
// non-aggregate and restores the defaults.

#include <coroutine>
#include <print>

template <class Promise>
struct probe {
    using promise_type = Promise;
    std::coroutine_handle<Promise> h;
    ~probe() { h.destroy(); }
};

struct aggregate_promise {
    int value_ = 999;  // the intended default
    probe<aggregate_promise> get_return_object() {
        return {std::coroutine_handle<aggregate_promise>::from_promise(*this)};
    }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
};

struct declared_promise : aggregate_promise {
    declared_promise() = default;  // no longer an aggregate
    probe<declared_promise> get_return_object() {
        return {std::coroutine_handle<declared_promise>::from_promise(*this)};
    }
};

probe<aggregate_promise> with_aggregate(int seed) {
    (void)seed;
    co_return;
}
probe<declared_promise> with_declared(int seed) {
    (void)seed;
    co_return;
}

int main() {
    std::println("aggregate promise: value_ = {}",
                 with_aggregate(7).h.promise().value_);
    std::println("declared ctor:     value_ = {}",
                 with_declared(7).h.promise().value_);
}
