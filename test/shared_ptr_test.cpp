#include "shared_ptr.h"
#include <gtest/gtest.h>

namespace {

struct Count {
    static inline int base_dtors = 0;
    static inline int derived_dtors = 0;
};

struct Base {
    ~Base() { Count::base_dtors++; }
};

struct Derived : public Base {
    ~Derived() { Count::derived_dtors++; }
};

struct Tracked {
    Tracked() noexcept { ++live_; }

    ~Tracked() noexcept { --live_; }

    static inline int live_ = 0;
};

// deleter of type int*
template <typename T> struct CountingDeleter {
    int* count_{nullptr};
    void** last_ptr_;
    explicit CountingDeleter(int* count, void** last_ptr)
        : count_(count), last_ptr_(last_ptr) {}
    void operator()(T* p) {
        *count_ = *count_ + 1;
        *last_ptr_ = p;
        delete p;
    }
};

class ConversionTest : public testing::Test {
    void TearDown() {
        Count::base_dtors = 0;
        Count::derived_dtors = 0;
    }
};

class TrackedTest : public testing::Test {
public:
    void TearDown() override { Tracked::live_ = 0; }
};

} // namespace

TEST_F(TrackedTest, empty_shared_ptr) {
    dev::shared_ptr<int> p;
    EXPECT_EQ(p, nullptr);
    EXPECT_EQ(p.get(), nullptr);

    {
        dev::shared_ptr<Tracked> p1;
    }
    EXPECT_EQ(Tracked::live_, 0);
    EXPECT_EQ(p.use_count(), 0);
}

TEST_F(TrackedTest, owning_raw_ptr) {
    dev::shared_ptr<Tracked> p(new Tracked{});
    EXPECT_EQ(p.use_count(), 1);
}

TEST_F(TrackedTest, copying_shares_ownership) {
    {
        dev::shared_ptr<Tracked> p1(new Tracked{});
        dev::shared_ptr<Tracked> p2(p1);
        EXPECT_EQ(Tracked::live_, 1);
        // EXPECT_EQ(p1.use_count(), p2.use_count());
        EXPECT_EQ(p1.use_count(), 2);
    }

    EXPECT_EQ(Tracked::live_, 0);
}

TEST_F(TrackedTest, moving_ownership) {
    dev::shared_ptr<Tracked> p1(new Tracked{});
    auto old_ptr = p1.get();
    dev::shared_ptr<Tracked> p2(std::move(p1));
    EXPECT_EQ(p1.get(), nullptr);
    EXPECT_EQ(Tracked::live_, 1);
    EXPECT_EQ(p2.get(), old_ptr);
}

TEST_F(TrackedTest, make_shared) {
    {
        auto p = dev::make_shared<Tracked>();
        EXPECT_EQ(Tracked::live_, 1);
    }
    EXPECT_EQ(Tracked::live_, 0);
}

TEST_F(TrackedTest, copy_assignment) {
    auto p1 = dev::make_shared<Tracked>();
    auto p2 = p1;

    EXPECT_EQ(p1.get(), p2.get());
    EXPECT_EQ(p1.use_count(), 2);
    EXPECT_EQ(p2.use_count(), 2);
    EXPECT_EQ(Tracked::live_, 1);
}

TEST_F(ConversionTest, make_shared_derived_into_base_runs_derived_dtor) {
    {
        dev::shared_ptr<Base> p = dev::make_shared<Derived>();
    } // converting move
    EXPECT_EQ(Count::derived_dtors, 1);
    EXPECT_EQ(Count::base_dtors, 1);
}

TEST_F(ConversionTest, get_returns_base_ptr_instead_of_derived_ptr) {
    auto d = dev::make_shared<Derived>();
    dev::shared_ptr<Base> b(d);
    EXPECT_EQ(b.get(), static_cast<Base*>(d.get()));
}

TEST_F(TrackedTest, check_correct_deleter_is_run) {
    int count = 0;
    void* last_ptr = nullptr;
    {
        dev::shared_ptr<Tracked> p(new Tracked{},
                                   CountingDeleter<Tracked>{&count, &last_ptr});

        {
            auto copy = p;
        }
        EXPECT_EQ(Tracked::live_, 1);
        EXPECT_EQ(count, 0);
    }
    EXPECT_EQ(Tracked::live_, 0);
    EXPECT_EQ(count, 1);
}

TEST_F(TrackedTest, swapped_correctly) {
    {
        auto p1 = dev::make_shared<Tracked>();
        auto p2 = dev::make_shared<Tracked>();
        auto old_p1 = p1.get();
        auto old_p2 = p2.get();

        p1.swap(p2);
        EXPECT_EQ(p1.get(), old_p2);
        EXPECT_EQ(p2.get(), old_p1);
        EXPECT_EQ(Tracked::live_, 2);
    }
    EXPECT_EQ(Tracked::live_, 0);
}

TEST_F(TrackedTest, resetting_sptr) {
    auto p = dev::make_shared<Tracked>();
    EXPECT_EQ(Tracked::live_, 1);
    p.reset();
    EXPECT_EQ(p.get(), nullptr);
    EXPECT_EQ(Tracked::live_, 0);
}

TEST_F(TrackedTest, resetting_with_another_ptr) {
    auto p1 = new Tracked();
    auto p2 = dev::make_shared<Tracked>();
    EXPECT_EQ(Tracked::live_, 2);
    p2.reset(p1);
    EXPECT_EQ(Tracked::live_, 1);
}

TEST(sptr, compile_time_constraints) {
    // this part is AI-generated :(, brain was too tired to think of all the
    // relevant compile-time constraints

    static_assert(std::is_constructible_v<dev::shared_ptr<Base>, Derived*>);
    static_assert(!std::is_convertible_v<Derived*, dev::shared_ptr<Base>>);
    // explicit
    static_assert(!std::is_constructible_v<dev::shared_ptr<Derived>, Base*>);

    // shared_ptr<Y> -> shared_ptr<T>
    static_assert(
        std::is_convertible_v<dev::shared_ptr<Derived>, dev::shared_ptr<Base>>);
    static_assert(std::is_convertible_v<dev::shared_ptr<Derived>&&,
                                        dev::shared_ptr<Base>>);
    static_assert(!std::is_convertible_v<dev::shared_ptr<Base>,
                                         dev::shared_ptr<Derived>>);
    static_assert(std::is_convertible_v<dev::shared_ptr<Derived>,
                                        dev::shared_ptr<const Base>>);
    static_assert(
        std::is_convertible_v<dev::shared_ptr<Derived>, dev::shared_ptr<void>>);
    static_assert(std::is_assignable_v<dev::shared_ptr<Base>&,
                                       const dev::shared_ptr<Derived>&>);
    static_assert(!std::is_assignable_v<dev::shared_ptr<Derived>&,
                                        const dev::shared_ptr<Base>&>);
}

TEST(wptr, default_wptr) {
    dev::weak_ptr<Tracked> empty{};
    EXPECT_EQ(empty.use_count(), 0);
    EXPECT_TRUE(empty.expired());

    dev::shared_ptr<Tracked> empty_shared{};
    dev::weak_ptr<Tracked> empty_weak_from_shared{empty_shared};

    EXPECT_EQ(empty_shared, nullptr);
    EXPECT_EQ(empty_weak_from_shared.use_count(), 0);
    EXPECT_TRUE(empty_weak_from_shared.expired());
    EXPECT_EQ(Tracked::live_, 0);
}

TEST(wptr, weak_ptr_will_not_own_ptr) {
    {
        dev::shared_ptr<Tracked> sptr{new Tracked()};
        dev::weak_ptr<Tracked> wptr{sptr};
        EXPECT_EQ(sptr.use_count(), 1);
        EXPECT_EQ(Tracked::live_, 1);
    }
}

TEST(wptr, object_dies_while_wptr_persists) {
    auto sptr = dev::make_shared<Tracked>();
    dev::weak_ptr<Tracked> wptr{sptr};

    EXPECT_EQ(Tracked::live_, 1);
    sptr.reset();
    EXPECT_EQ(Tracked::live_, 0);
    EXPECT_TRUE(wptr.expired());
    EXPECT_EQ(sptr.use_count(), wptr.use_count());

    auto empty_sptr = wptr.lock();
    EXPECT_EQ(Tracked::live_, 0);
    EXPECT_EQ(empty_sptr, nullptr);
}

TEST(wptr, weak_ptr_lock) {
    auto sptr = dev::make_shared<Tracked>();
    dev::weak_ptr<Tracked> wptr{sptr};
    auto sptr_copy = wptr.lock();

    EXPECT_EQ(Tracked::live_, 1);
    EXPECT_EQ(sptr.use_count(), 2);
    EXPECT_EQ(sptr.use_count(), wptr.use_count());
    EXPECT_EQ(sptr.use_count(), sptr_copy.use_count());
    sptr.reset();
    EXPECT_EQ(Tracked::live_, 1);
    EXPECT_EQ(sptr.use_count(), 0);
    EXPECT_EQ(sptr_copy.use_count(), wptr.use_count());
    EXPECT_EQ(sptr_copy.use_count(), 1);
}
