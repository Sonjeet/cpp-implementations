#pragma once

#include <algorithm>
#include <atomic>
#include <concepts>
#include <memory>
#include <type_traits>

namespace dev {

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
    virtual ~ctrl_block_base() {}
    void add_ref() { ref_count_.fetch_add(1, std::memory_order_relaxed); }
    void release() {
        if (ref_count_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            delete this;
        }
    }
    int use_count() const noexcept { return ref_count_; }

private:
    std::atomic<int> ref_count_{1};
};

template <typename T, typename Deleter>
class ctrl_block final : public ctrl_block_base {
public:
    // only called when virtual dtor of base called
    // this means we call the ting when ref count zeros out
    ctrl_block(T* ptr, Deleter deleter) : ptr_(ptr), deleter_(deleter) {
        // assert(deleter is not null?);
    }
    ~ctrl_block() override {
        if (ptr_)
            deleter_(ptr_);
    }

private:
    T* ptr_{nullptr};
    [[no_unique_address]] Deleter deleter_;
};

template <typename T> class ctrl_block_inplace final : public ctrl_block_base {
    // likely holds raw object since we constructing in place
public:
    template <typename... Args>
    ctrl_block_inplace(Args&&... args) : obj_(std::forward<Args>(args)...) {}

    T* get() { return &obj_; }

private:
    T obj_;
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
            ctrl_block_->release();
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
            ctrl_block_->add_ref();
    }

    template <typename Y>
        requires detail::compatible_ptr<Y, T>
    shared_ptr(shared_ptr<Y>& other) noexcept
        : ptr_(other.ptr_), ctrl_block_(other.ctrl_block_) {
        if (ctrl_block_)
            ctrl_block_->add_ref();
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

// add any static asserts here to validate constraints? or add them in unit test
// file?
} // namespace dev
