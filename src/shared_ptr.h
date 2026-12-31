/*
 *
 * conceptualising the weak-ptr... what do we know about it
 *
 * it holds a non-owning reference to a pointer which is owned by shared_ptr
 * can create a shared_ptr from the weak_ptr itself via weak_ptr::lock
 * key api methods:
 * accessors:  use_count, lock, expired
 * modifiers: reset, swap
 * construction / destruction logic:
 *
 * construction: need a weak count, this is incremented each time we have a new
 * weak_ptr therefore strong count also needed for shared_ptr only though weak -
 * when it is 0 we will destroy ctrl block stron - when it is 0 we will destroy
 * actual heap pbject
 *
 * on destruction - decr weak count, destroy ctrl block if weak is 0
 *
 * */

#pragma once

#include <algorithm>
#include <atomic>
#include <concepts>
#include <memory>
#include <type_traits>

namespace dev {

template <typename T> class shared_ptr;
template <typename T> class weak_ptr;

namespace detail {

struct tag {};

// control block
// base and then derive the following
// one holds a ptr to obj that needs deleting - use case is ctoring sptr with
// existing ptr to obj on heap one holds the raw object ready to be deleted -
// use case is single alloc (make unique)
class ctrl_block_base {
public:
    ctrl_block_base() = default;
    void add_strong() { strong_.fetch_add(1, std::memory_order_relaxed); }
    void release_strong() {
        // might need redoing - if no more strong also decrement the weak?
        if (strong_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            destroy_data();
            release_weak();
        }
    }
    void add_weak() noexcept {
        // decr weak, if weak is 0 then also delete ctrl block?
        weak_.fetch_add(1, std::memory_order_relaxed);
    }
    void release_weak() noexcept {
        if (weak_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            destroy_this();
        }
    }

    bool try_add_strong() noexcept {
        auto n = strong_.load(std::memory_order_relaxed);
        while (n != 0) {
            if (strong_.compare_exchange_weak(n, n + 1,
                                              std::memory_order_acq_rel,
                                              std::memory_order_relaxed)) {
                return true;
            }
        }

        return false;
    }
    int use_count() const noexcept {
        return strong_.load(std::memory_order_relaxed);
    }

protected:
    ~ctrl_block_base() = default;

private:
    virtual void destroy_data() = 0;
    virtual void destroy_this() = 0;

    std::atomic<int> strong_{1};
    std::atomic<int> weak_{1};
};

template <typename T, typename Deleter>
class ctrl_block final : public ctrl_block_base {
public:
    // only called when virtual dtor of base called
    // this means we call the ting when ref count zeros out
    ctrl_block(T* ptr, Deleter deleter) : ptr_(ptr), deleter_(deleter) {
        // assert(deleter is not null?);
    }

private:
    void destroy_data() noexcept override { deleter_(ptr_); }

    void destroy_this() noexcept override { delete this; }
    T* ptr_{nullptr};
    [[no_unique_address]] Deleter deleter_;
};

template <typename T> class ctrl_block_inplace final : public ctrl_block_base {
    // likely holds raw object since we constructing in place
public:
    template <typename... Args>
    explicit ctrl_block_inplace(Args&&... args)
        : obj_(std::forward<Args>(args)...) {}

    // cuz we use a union that holds a T which can be a non-trivial type e.g.
    // std::string since these have non-trivial destructors the compiler won't
    // generate a destructor for these compiler will just delete the default
    // destructor so we need to explicitly define one even if this destructor is
    // empty body - it needs to be empty body to avoid a double delete on obj_
    ~ctrl_block_inplace() {}

    T* get() { return &obj_; }

private:
    void destroy_data() noexcept override { std::destroy_at(&obj_); }

    void destroy_this() noexcept override { delete this; }
    union {
        T obj_;
    };
};

template <typename Y, typename T>
concept compatible_ptr =
    (!std::is_array_v<T> && std::is_convertible_v<Y*, T*>) ||
    (std::is_unbounded_array_v<T> && std::is_convertible_v<Y (*)[], T*>);
// TODOs;
// add concepts for the constraints mentioned for below methods e.g.
// single obj, array obj, pointer conversion, othe

/*
 * what depends on the type?
 * default deleter
 * compatible ptr
 */

// default deleter
} // namespace detail

// shared ptr constructor most likely constructs with raw ptr, maybe a deleter
// too, if deleter not passed then just use a default deleter for that type then
// either in body or init list we can create a new ctrl block ctrl block
// receives the ptr and deleter

template <typename T> class shared_ptr {
public:
    using element_type = std::remove_extent_t<T>;
    using pointer = element_type*;

    // destructor
    ~shared_ptr() noexcept {
        if (ctrl_block_)
            ctrl_block_->release_strong();
    }

    // constructors
    shared_ptr() noexcept = default;
    shared_ptr(std::nullptr_t) noexcept {}

    template <typename Y, typename D>
        requires detail::compatible_ptr<Y, T> && std::invocable<D, Y*>
    shared_ptr(Y* ptr, D deleter) noexcept
        : ptr_(ptr), ctrl_block_(new detail::ctrl_block{ptr, deleter}) {}

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    explicit shared_ptr(Y* ptr) noexcept
        : shared_ptr(ptr, default_delete<Y>{}) {}

    shared_ptr(shared_ptr& other) noexcept
        : ptr_(other.ptr_), ctrl_block_(other.ctrl_block_) {
        if (ctrl_block_)
            ctrl_block_->add_strong();
    }

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    shared_ptr(shared_ptr<Y>& other) noexcept
        : ptr_(other.ptr_), ctrl_block_(other.ctrl_block_) {
        if (ctrl_block_)
            ctrl_block_->add_strong();
    }

    shared_ptr(shared_ptr&& other) noexcept
        : ptr_(std::exchange(other.ptr_, nullptr)),
          ctrl_block_(std::exchange(other.ctrl_block_, nullptr)) {}

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    shared_ptr(shared_ptr<Y>&& other) noexcept
        : ptr_(std::exchange(other.ptr_, nullptr)),
          ctrl_block_(std::exchange(other.ctrl_block_, nullptr)) {}

    // copy assignment
    shared_ptr& operator=(const shared_ptr& other) noexcept {
        shared_ptr(other).swap(*this);
        return *this;
    }

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    shared_ptr<Y>& operator=(const shared_ptr<Y>& other) noexcept {
        shared_ptr(other).swap(*this);
        return *this;
    }

    void swap(shared_ptr& other) noexcept {
        ptr_ = std::exchange(other.ptr_, ptr_);
        ctrl_block_ = std::exchange(other.ctrl_block_, ctrl_block_);
    }

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    shared_ptr<Y>& operator=(shared_ptr<Y>&& other) noexcept {
        shared_ptr(std::move(other)).swap(*this);
        return *this;
    }

    shared_ptr& operator=(shared_ptr&& other) noexcept {
        shared_ptr(std::move(other)).swap(*this);
        return *this;
    }
    pointer get() const { return ptr_; }

    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    bool operator==(const shared_ptr& other) const noexcept {
        return ptr_ == other.ptr_;
    }

    int use_count() const noexcept {
        if (ctrl_block_)
            return ctrl_block_->use_count();
        return 0;
    }

    std::add_lvalue_reference<element_type> operator*() const noexcept
        requires(!std::is_array_v<T>)
    {
        return *ptr_;
    }
    pointer operator->() const noexcept
        requires(!std::is_array_v<T>)
    {
        return ptr_;
    }

    // TOOD: implement the array obj
    void reset() noexcept { shared_ptr<T>{}.swap(*this); }

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    void reset(Y* ptr) {
        shared_ptr<T>{ptr}.swap(*this);
    }

    template <typename Y, typename D>
        requires detail::compatible_ptr<Y, T> && std::invocable<D, Y*>
    void reset(Y* ptr, D deleter) {
        dev::shared_ptr<T>{ptr, deleter}.swap(*this);
    }

private:
    template <typename> friend class shared_ptr;
    template <typename> friend class weak_ptr;

    // OMG CAN THIS NOT JUST BE:
    // https://en.cppreference.com/cpp/utility/in_place ?? idk maybe.
    shared_ptr(detail::tag, pointer ptr, detail::ctrl_block_base* ctrl_block)
        : ptr_(ptr), ctrl_block_(ctrl_block) {}

    template <typename U, typename... Args>
        requires(!std::is_array_v<U>)
    friend shared_ptr<U> make_shared(Args&&... args);

    template <typename Y>
    using default_delete =
        std::conditional_t<std::is_array_v<T>, std::default_delete<Y[]>,
                           std::default_delete<Y>>;

    pointer ptr_{nullptr};
    detail::ctrl_block_base* ctrl_block_{nullptr};
};

template <typename U, typename... Args>
    requires(!std::is_array_v<U>)
shared_ptr<U> make_shared(Args&&... args) {
    auto* ctrl_block =
        new detail::ctrl_block_inplace<U>(std::forward<Args>(args)...);
    return shared_ptr<U>{detail::tag{}, ctrl_block->get(), ctrl_block};
}

template <typename T> class weak_ptr {
public:
    // constructors
    weak_ptr() noexcept {}
    weak_ptr(const weak_ptr& r) noexcept
        : ptr_(r.ptr_), ctrl_block_(r.ctrl_block_) {
        if (ctrl_block_)
            ctrl_block_->add_weak();
    }
    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    weak_ptr(const weak_ptr<Y>& r) noexcept
        : ptr_(r.ptr_), ctrl_block_(r.ctrl_block_) {
        if (ctrl_block_)
            ctrl_block_->add_weak();
    }
    weak_ptr(weak_ptr&& r) noexcept
        : ptr_(std::exchange(r.ptr_, nullptr)),
          ctrl_block_(std::exchange(r.ctrl_block_, nullptr)) {}
    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    weak_ptr(weak_ptr<Y>&& r) noexcept
        : ptr_(std::exchange(r.ptr_, nullptr)),
          ctrl_block_(std::exchange(r.ctrl_block_, nullptr)) {}
    template <typename Y>
    weak_ptr(const shared_ptr<Y>& r) noexcept
        : ptr_(r.ptr_), ctrl_block_(r.ctrl_block_) {
        if (ctrl_block_)
            ctrl_block_->add_weak();
    }

    // destructor
    ~weak_ptr() {
        if (ctrl_block_)
            ctrl_block_->release_weak();
    }

    // assignment operators
    weak_ptr& operator=(const weak_ptr& r) noexcept {
        weak_ptr(r).swap(*this);
        return *this;
    }
    template <typename Y> weak_ptr& operator=(const weak_ptr& r) noexcept {
        weak_ptr(r).swap(*this);
        return *this;
    }
    weak_ptr& operator=(weak_ptr&& r) noexcept {
        weak_ptr(std::move(r)).swap(*this);
        return *this;
    }
    template <typename Y> weak_ptr& operator=(weak_ptr<Y>&& r) noexcept {
        weak_ptr(std::move(r)).swap(*this);
        return *this;
    }
    template <typename Y> weak_ptr& operator=(const shared_ptr<Y>& r) noexcept {
        weak_ptr(r).swap(*this);
        return *this;
    }

    // modifiers
    void reset() noexcept { weak_ptr().swap(*this); }

    void swap(weak_ptr& r) noexcept {
        std::swap(r.ptr_, ptr_);
        std::swap(r.ctrl_block_, ctrl_block_);
    }

    // accessors
    int use_count() const noexcept {
        return ctrl_block_ ? ctrl_block_->use_count() : 0;
    }
    bool expired() const noexcept { return use_count() == 0; }
    shared_ptr<T> lock() const noexcept {
        // if try add strong then return sp otherwise null
        if (ctrl_block_ && ctrl_block_->try_add_strong()) {
            return shared_ptr<T>{detail::tag{}, ptr_, ctrl_block_};
        }
        return {};
    }

private:
    template <typename> friend class weak_ptr;
    template <typename> friend class shared_ptr;
    T* ptr_{nullptr};
    detail::ctrl_block_base* ctrl_block_{nullptr};
};
} // namespace dev
