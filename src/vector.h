#pragma once

// #include <exception>
#include <cassert>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <utility>

namespace dev {

template <typename T, typename Allocator = std::allocator<T>> class vector {
public:
    // todo
    // iterator
    // const iterator
    // reverse_iterator
    // const_reverse_iterator
    // reference
    // const reference
    // pointer
    // const_pointer
    // value_type
    using value_type = T;
    using reference = value_type&;
    using pointer = T*;
    using const_pointer = const pointer;
    using const_reference = const value_type&;
    using iterator = pointer;
    using const_iterator = const iterator;
    using allocator_traits = std::allocator_traits<Allocator>;

    vector(std::size_t count, const Allocator& allocator = Allocator())
        : alloc_(allocator), capacity_(count), size_(count),
          data_(allocate(capacity_)) {
        // allocate
        for (std::ptrdiff_t i = 0; i < size_; i++) {
            construct(data_ + i, {});
        }
    }

    vector(const Allocator& allocator = Allocator()) : alloc_(allocator) {}

    vector(std::size_t count, const T& value = T(),
           const Allocator& allocator = Allocator())
        : alloc_(allocator), capacity_(count), size_(count),
          data_(allocate(capacity_)) {
        for (std::ptrdiff_t i = 0; i < size_; i++) {
            construct(data_ + i, value);
        }
    }

    /**
     * TODO:
     * template< class InputIt >
vector( InputIt first, InputIt last,
        const Allocator& alloc = Allocator() );
     */
    vector(const vector& other, const Allocator& alloc)
        : alloc_(alloc), capacity_(other.capacity_), size_(other.size_),
          data_(allocate(alloc_, capacity_)) {
        for (std::ptrdiff_t i = 0; i < size_; i++) {
            construct(data_ + i, other[i]);
        }
    }

    vector(vector&& other, const Allocator& alloc)
        : alloc_(alloc), capacity_(std::exchange(other.capacity_, 0)),
          size_(std::exchange(other.size_, 0)),
          data_(std::exchange(other.data_, nullptr)) {}

    vector(std::initializer_list<T> init, const Allocator& alloc = Allocator())
        : alloc_(alloc), capacity_(init.size()), size_(init.size()),
          data_(allocate(capacity_)) {
        for (std::ptrdiff_t i = 0; i < size_; i++) {
            construct(data_ + i, *(std::next(init.begin(), i)));
        }
    }

    Allocator get_allocator() const { return alloc_; }

    // element access
    reference at(std::size_t pos) {
        if (pos >= capacity_)
            throw std::out_of_range(std::format(
                "pos {} is out of range, capacity = {}", pos, capacity_));

        return *(data_ + pos);
    }

    const_reference at(std::size_t pos) const {
        if (pos >= capacity_)
            throw std::out_of_range(std::format(
                "pos {} is out of range, capacity = {}", pos, capacity_));
        return *(data_ + pos);
    }

    reference operator[](std::size_t pos) { return *(data_ + pos); }

    const_reference operator[](std::size_t pos) const { return *(data_ + pos); }

    reference front() { return *data_; }

    const_reference front() const { return *data_; }

    reference back() { return *(data_ + size_); }

    const_reference back() const { return *(data_ + size_); }

    pointer data() { return data_; }

    const pointer data() const { return data_; }

    iterator begin() { return data_; }
    const_iterator begin() const { return data_; }

    iterator end() { return data_ + size_; }
    const_iterator end() const { return data_ + size_; }

    // capacity
    bool empty() const { return size_ == 0; }

    std::size_t capacity() const { return capacity_; }

    std::size_t size() const { return size_; }

    // modifier methods
    // ->push_back
    // ->emplace_back
    // ->emplace_at
    // ->insert
    // ->erase
    // ->shrink_to_fit
    // ->reserve
    // ->pop_back
    // ->swap
    /*
     * thinking about push back:
     * we just have to check if there's enough capacity - if yes, then construct
     * at next slot, otherwise need to reallocate
     *
     * reallocate - should guarantee preservation of existing state in case of
     * failure reallocate at high-level is: 1) reserve new memory, 2) move (not
     * copy.. but copy if not noexcept?) old contents into new 3) replace
     * existing state with the new state which has more capacity and the data
     * from before with the new data appended
     *
     * insert - different logic
     * if inserting at next empty slot then we can just emplace back
     * if not then preserve left hand side elements
     * what happens to rhs?
     * we basically have the following choice. if we have capacity just move
     * everything one over to the right (shift / relocate) if not enough
     * capacity then we must reallocate, move lhs, new elem, and then rhs
     *
     * similar logic for insert would probs happen for emplace_at?
     *
     * common logics:
     * reallocate - reserve new memory, grow capacity, relocate data into the
     * new slots shrink_to_fit - reallocate push_back - construct or reallocate
     * followed by construct emplace_back - like push_back insert - like push
     * back, otherwise,
     * ..reallocate, grow capacity, relocate lhs, insert new elem, relocate rhs
     *
     * */
    void push_back(const T& value) { emplace_back(value); }

    void push_back(T&& value) { emplace_back(std::move(value)); }

    template <typename... Args> void emplace_back(Args&&... args) {
        if (size_ == capacity_) {
            const auto new_cap = grow_capacity();
            auto new_buffer = reallocate(data_, new_cap);
            replace_buffer(new_buffer, new_cap);
        }

        assert(size_ < capacity_);

        construct(data_ + size_++, std::forward<Args>(args)...);
    }

private:
    // allocator helpers
    pointer allocate(std::size_t n) {
        return allocator_traits::allocate(alloc_, n);
    }
    void deallocate(pointer slot, std::size_t n) {
        allocator_traits::deallocate(alloc_, slot, n);
    }
    template <typename... Args> void construct(pointer slot, Args&&... args) {
        allocator_traits::construct(alloc_, slot, std::forward<Args>(args)...);
    }
    void destroy(pointer slot) { allocator_traits::destroy(alloc_, slot); }
    void destroy_range(pointer first, pointer last) noexcept {
        assert(first < last);
        auto curr = first;
        while (curr != last) {
            destroy(curr++);
        }
    }

    std::size_t grow_capacity() { return capacity_ == 0 ? 1 : capacity_ << 1; }

    pointer reallocate(pointer old_buffer, std::size_t new_cap) {
        auto new_buffer = allocate(new_cap);

        try {
            relocate(data_, data_ + size_, new_buffer);
        } catch (...) {
            // deallocate
            deallocate(new_buffer, new_cap);
            throw;
        }

        return new_buffer;
    }
    void relocate(pointer first, pointer last, pointer new_buffer) {
        int number_of_relocations = 0;

        try {
            const auto size = last - first;
            for (std::ptrdiff_t i = 0; i < size; i++) {
                construct(new_buffer + i, std::move_if_noexcept(*(first + i)));
                number_of_relocations++;
            }

        } catch (...) {
            // destroy the data that got constructed
            destroy_range(new_buffer, new_buffer + number_of_relocations);
            throw;
        }
    }
    void replace_buffer(pointer new_buffer, std::size_t new_cap) {
        // defstroy old content
        // deallocate old buffer
        // replace
        destroy_range(data_, data_ + size_);
        deallocate(data_, capacity_);
        data_ = new_buffer;
        capacity_ = new_cap;
    }

    [[no_unique_address]]
    Allocator alloc_;

    std::size_t capacity_{0};
    std::size_t size_{0};
    pointer data_{nullptr};
};

} // namespace dev
