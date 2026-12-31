#include "vector.h"
#include <algorithm>
#include <gtest/gtest.h>
#include <optional>

struct Counts {
    std::optional<int> t;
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

class TrackedFixture : public ::testing::Test {
protected:
    void TearDown() override { Counts::reset(); }
};

TEST_F(TrackedFixture, vector_frees_memory) {
    {
        dev::vector<Tracked> v{
            {Tracked(1), Tracked(2), Tracked(3), Tracked(4)}};
        EXPECT_EQ(v.size(), 4);
        EXPECT_EQ(Counts::live_, 4);
    }
    EXPECT_EQ(Counts::live_, 0);
}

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

TEST_F(TrackedFixture, push_back) {
    dev::vector<Tracked> v;
    v.push_back(Tracked(1));
    v.push_back(Tracked(2));
    v.push_back(Tracked(3));
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(Counts::live_, 3);
    for (auto i = 0; i < v.size(); i++) {
        EXPECT_EQ(v[i].id_, i + 1);
    }
}

TEST_F(TrackedFixture, emplace_back) {
    dev::vector<Tracked> v;
    v.emplace_back(1);
    v.emplace_back(2);
    v.emplace_back(3);
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(Counts::live_, 3);
    for (auto i = 0; i < v.size(); i++) {
        EXPECT_EQ(v[i].id_, i + 1);
    }
}

TEST_F(TrackedFixture, pop_back) {
    dev::vector<Tracked> v;
    v.push_back(1);
    v.push_back(2);
    v.push_back(3);
    auto cap = v.capacity();
    EXPECT_EQ(v.size(), 3);
    v.pop_back();
    EXPECT_EQ(v.size(), 2);
    EXPECT_EQ(Counts::live_, 2);
    for (auto i = 0; i < v.size(); i++) {
        EXPECT_EQ(v[i].id_, i + 1);
    }
    v.pop_back();
    v.pop_back();
    EXPECT_EQ(v.size(), 0);
    EXPECT_EQ(Counts::live_, 0);
    EXPECT_EQ(v.capacity(), cap);
}

TEST_F(TrackedFixture, reserve) {
    dev::vector<Tracked> v;
    const std::size_t cap = 5;
    v.reserve(cap);
    EXPECT_EQ(v.size(), 0);
    EXPECT_TRUE(v.empty());
    EXPECT_EQ(v.capacity(), cap);
    for (auto i = 0; i < cap; i++) {
        v.emplace_back(i);
    }
    EXPECT_EQ(v.size(), cap);
    for (auto i = 0; i < v.size(); i++) {
        EXPECT_EQ(v[i].id_, i);
    }
    // vector's cap shouldn't grow until existing cap is ready to be exceeded
    EXPECT_EQ(v.capacity(), cap);
}

TEST_F(TrackedFixture, insert) {
    dev::vector<Tracked> v;
    v.reserve(5);
    v.push_back(Tracked(1));
    v.push_back(Tracked(2));
    v.push_back(Tracked(3));
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(Counts::live_, 3);

    auto insert_it = v.begin() + 1;
    auto obj = Tracked(4);
    v.insert(v.end() - 2, obj);

    EXPECT_EQ(v.size(), 4);
    EXPECT_EQ(Counts::live_, 5);
    v.insert(v.end() - 2, obj);
    v.insert(v.end() - 2, obj);
    v.insert(v.end() - 2, obj);
    v.insert(v.end() - 2, obj);
    v.insert(v.end() - 2, obj);
}

TEST_F(TrackedFixture, insert_count_values) {
    dev::vector<Tracked> v;
    v.reserve(5);
    v.push_back(Tracked(1));
    v.push_back(Tracked(2));
    v.push_back(Tracked(3));
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(Counts::live_, 3);

    auto insert_it = v.begin() + 1;
    auto obj = Tracked(4);
    v.insert(insert_it, 2, obj);
    EXPECT_EQ(v.size(), 5);
    EXPECT_EQ(v.capacity(), 10);

    // the 5 in the vector plus the variable obj
    EXPECT_EQ(Counts::live_, 6);

    EXPECT_EQ(v[0].id_, 1);
    EXPECT_EQ(v[1].id_, 4);
    EXPECT_EQ(v[2].id_, 4);
    EXPECT_EQ(v[3].id_, 2);
    EXPECT_EQ(v[4].id_, 3);
}

TEST_F(TrackedFixture, resize_to_smaller_container) {
    dev::vector<int> v{{1, 2, 3, 4}};

    EXPECT_EQ(v.size(), 4);
    v.resize(2);
    EXPECT_EQ(v.size(), 2);
}

TEST_F(TrackedFixture, resize_to_bigger_container_with_default_vals) {
    dev::vector<int> v{{1, 2, 3, 4}};

    EXPECT_EQ(v.size(), 4);
    v.resize(7);
    EXPECT_EQ(v.size(), 7);
    for (auto i = 0; i < 4; i++) {
        EXPECT_EQ(v[i], i + 1);
    }
    for (auto i = 4; i < v.size(); i++) {
        EXPECT_EQ(v[i], 0);
    }
}
TEST_F(TrackedFixture, resize_to_bigger_container_with_args) {
    dev::vector<int> v{{1, 2, 3, 4}};

    EXPECT_EQ(v.size(), 4);
    v.resize(7, 10);
    EXPECT_EQ(v.size(), 7);
    for (auto i = 0; i < 4; i++) {
        EXPECT_EQ(v[i], i + 1);
    }
    for (auto i = 4; i < v.size(); i++) {
        EXPECT_EQ(v[i], 10);
    }
}

TEST_F(TrackedFixture, shrink_to_fit) {
    dev::vector<Tracked> v;
    v.reserve(10);
    v.emplace_back(1);
    v.emplace_back(2);
    v.emplace_back(3);
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(v.capacity(), 10);
    EXPECT_EQ(Counts::live_, 3);
    v.shrink_to_fit();
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(v.capacity(), 3);
    EXPECT_EQ(Counts::live_, 3);

    for (auto i = 0; i < v.size(); i++) {
        EXPECT_EQ(v[i].id_, i + 1);
    }
}

TEST_F(TrackedFixture, erase_single) {
    dev::vector<Tracked> v;
    v.reserve(5);
    v.emplace_back(1);
    v.emplace_back(2);
    v.emplace_back(3);
    EXPECT_EQ(Counts::live_, 3);
    EXPECT_EQ(v.size(), 3);

    auto it = v.erase(v.begin() + 1);
    EXPECT_EQ(Counts::live_, 2);
    EXPECT_EQ(v.size(), 2);
    EXPECT_EQ(it->id_, 3);
    EXPECT_EQ(v.begin()->id_, 1);
}

TEST_F(TrackedFixture, erase_multiple) {
    dev::vector<Tracked> v;
    v.reserve(5);
    v.emplace_back(1);
    v.emplace_back(2);
    v.emplace_back(3);
    v.emplace_back(4);
    v.emplace_back(5);
    EXPECT_EQ(Counts::live_, 5);
    EXPECT_EQ(v.size(), 5);

    auto first = v.begin() + 1;
    auto last = v.begin() + 3;
    auto it = v.erase(first, last);
    EXPECT_EQ(Counts::live_, 3);
    EXPECT_EQ(v.size(), 3);
    EXPECT_EQ(v[0].id_, 1);
    EXPECT_EQ(v[1].id_, 4);
    EXPECT_EQ(v[2].id_, 5);
}

TEST_F(TrackedFixture, sort_with_iterators) {
    auto vec = dev::vector<int>({4, 2, 3, 1, 5});
    std::sort(vec.begin(), vec.end());
    EXPECT_EQ(vec.size(), 5);
    for (auto i = 0; i < 5; i++) {
        EXPECT_EQ(vec[i], i + 1);
    }
}
