#include "vector.h"
#include <gtest/gtest.h>

struct Counts {
    static inline int live_ = 0;
    static inline int copied_ = 0;
    static inline int moved_ = 0;
    static void reset() { live_ = copied_ = moved_ = 0; }
};

template <bool NoExceptMove> struct BasicTracked {
    int id_{-1};
    BasicTracked(int id) : id_(id) { ++Counts::live_; }
    BasicTracked(const BasicTracked& other) {
        id_ = other.id_;
        ++Counts::live_;
        ++Counts::copied_;
    }
    BasicTracked(BasicTracked&& other) noexcept(NoExceptMove) : id_(other.id_) {
        other.id_ = -1;
        ++Counts::live_;
        ++Counts::moved_;
    }

    ~BasicTracked() { --Counts::live_; }

    BasicTracked& operator=(const BasicTracked& other) {
        id_ = other.id_;
        ++Counts::copied_;
        return *this;
    }

    BasicTracked& operator=(BasicTracked&& other) {
        id_ = other.id_;
        other.id_ = -1;
        ++Counts::moved_;
        return *this;
    }
};

using Tracked = BasicTracked<true>;
using TrackedNoExceptMove = BasicTracked<true>;
using ThrowingTracked = BasicTracked<false>;

class TrackedFixture : protected ::testing::Test {
protected:
    void TearDown() override { Counts::reset(); }
};

TEST(vector, empty_vector) {
    dev::vector<Tracked> v;
    EXPECT_EQ(v.data(), nullptr);
    EXPECT_EQ(Counts::live_, 0);
    EXPECT_TRUE(v.empty());
}

TEST(vector, vector_from_init_list) {
    dev::vector<int> v{{1, 2, 3, 4, 5}};
    EXPECT_EQ(v.size(), 5);
    EXPECT_EQ(v.capacity(), 5);
    for (auto i = 0; i < v.size(); i++) {
        EXPECT_EQ(v[i], i + 1);
    }
}

TEST(vector, push_back) {
    dev::vector<int> v{{1, 2, 3, 4, 5}};
    v.push_back(6);
    EXPECT_EQ(v.size(), 6);
    for (auto i = 0; i < 6; i++) {
        EXPECT_EQ(v[i], i + 1);
    }
}
