#include "optional.h"
#include <gtest/gtest.h>
#include <string>
#include <type_traits>
#include <utility>

namespace {
struct Count {
    static inline int live = 0;
};

struct Placeholder {
    Placeholder() { ++Count::live; }
    Placeholder(const Placeholder&) { ++Count::live; }
    ~Placeholder() { --Count::live; }
};

} // end namespace

TEST(optional_test, construction) {
    auto opt1 = dev::optional<int>(10);
    EXPECT_EQ(opt1.has_value(), true);
    EXPECT_EQ(opt1.value(), 10);

    auto opt2 = dev::optional<int>(dev::nullopt);
    EXPECT_FALSE(opt2.has_value());
    EXPECT_EQ(opt2.value_or(20), 20);
}

TEST(optional_test, compile_time_constraints) {
    struct NoCopy {
        NoCopy(const NoCopy&) = delete;
    };

    static_assert(std::is_constructible_v<dev::optional<const int>, long>);
    static_assert(
        std::is_constructible_v<dev::optional<const int>, dev::optional<long>>);
    static_assert(std::is_constructible_v<dev::optional<int>, const long>);
    static_assert(!std::is_constructible_v<dev::optional<NoCopy>, NoCopy>);

    EXPECT_TRUE(
        true); // we only get here when all compile time constraints above pass
}

TEST(optional_test, optional_cleansup_correctly) {
    {
        dev::optional<Placeholder> opt(Placeholder{});
        EXPECT_EQ(Count::live, 1);
    }
    EXPECT_EQ(Count::live, 0);
}

TEST(optional_test, optional_copy_assignment) {
    dev::optional<int> opt1{1};
    dev::optional<int> opt2{10};
    EXPECT_EQ(opt1.value(), 1);
    opt1 = opt2;
    EXPECT_EQ(opt1.value(), 10);
}

TEST(optional_test, optional_move_assignment) {
    dev::optional<std::string> opt1{"original"};
    dev::optional<std::string> opt2{"moved"};

    EXPECT_EQ(opt1.value(), "original");
    opt1 = std::move(opt2);
    EXPECT_EQ(opt1.value(), "moved");

    // opt2 in moved from state, but still has a value
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), "");
}

TEST(optional_test, assignment_with_non_optional) {
    dev::optional<int> opt{1};
    int other = 10;

    EXPECT_EQ(opt.value(), 1);
    opt = other;
    EXPECT_EQ(opt.value(), 10);
}

TEST(optional_test, swap_operation) {
    dev::optional<std::string> opt1{"first"};
    dev::optional<std::string> opt2{"second"};

    opt1.swap(opt2);
    EXPECT_TRUE(opt1.has_value());
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt1.value(), "second");
    EXPECT_EQ(opt2.value(), "first");
}

TEST(optional_test, emplace) {
    using Pair = std::pair<int, bool>;
    dev::optional<Pair> opt{dev::nullopt};
    EXPECT_FALSE(opt.has_value());
    auto constructed = opt.emplace(42, true);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(constructed.first, 42);
    EXPECT_EQ(constructed.second, true);
}

TEST(optional_test, arrow_operator) {
    dev::optional<std::string> opt{"optional"};
    EXPECT_EQ(opt->size(), 8);
}

TEST(optional_test, deref_operator) {
    dev::optional<int> opt{10};
    EXPECT_EQ(*opt, 10);
}

TEST(optional_test, equals_operator_overload) {
    dev::optional<int> opt{42};
    dev::optional<int> match{42};
    dev::optional<int> no_match{10};

    EXPECT_EQ(opt, match);
    EXPECT_NE(opt, no_match);
    EXPECT_NE(opt, dev::nullopt);
    EXPECT_EQ(opt, 42);
    EXPECT_NE(opt, 2);
}

TEST(optional_test, comparison_operator_overload) {
    dev::optional<int> opt{42};
    dev::optional<int> match{42};
    dev::optional<int> no_match{10};

    EXPECT_GT(opt, no_match);
    EXPECT_GE(opt, match);
    EXPECT_LT(no_match, opt);
    EXPECT_GT(opt, 10);
    EXPECT_GE(opt, 10);
}

TEST(optional_test, and_then) {
    dev::optional<int> opt{42};
    auto func = [](int val) { return dev::optional<int>{val * 2}; };
    auto res = opt.and_then(func);
    EXPECT_EQ(res, 84);
}

TEST(optional_test, transform) {
    dev::optional<int> opt{42};
    auto func = [](int val) { return val * 2; };
    auto res = opt.transform(func);
    EXPECT_EQ(res, 84);
}

TEST(optional_test, or_else) {
    dev::optional<int> maybe_int{42};
    auto fallback = [] { return 10; };
    EXPECT_EQ(maybe_int.or_else(fallback), 42);
    maybe_int.reset();
    EXPECT_EQ(maybe_int.or_else(fallback), 10);
}
