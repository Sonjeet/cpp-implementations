#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace dev {

template <typename T, bool Const> class vector_iterator {
    using element_type = std::conditional_t<Const, const T, T>;

public:
    using value_type = std::remove_cvref_t<T>;
    using pointer = element_type*;
    using reference = element_type&;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::contiguous_iterator_tag;

    vector_iterator() = default;
    explicit vector_iterator(pointer ptr) : ptr_(ptr) {}

    template <bool OtherConst>
        requires(Const && !OtherConst)
    vector_iterator(const vector_iterator<T, OtherConst>& other)
        : vector_iterator(other.get()) {}

    pointer get() const noexcept { return ptr_; }

    reference operator*() const noexcept { return *ptr_; }
    pointer operator->() const noexcept { return ptr_; }
    reference operator[](difference_type n) const noexcept { return ptr_[n]; }

    vector_iterator& operator++() noexcept {
        ++ptr_;
        return *this;
    }
    vector_iterator operator++(int) noexcept {
        auto temp = *this;
        ++ptr_;
        return temp;
    }
    vector_iterator& operator--() noexcept {
        --ptr_;
        return *this;
    }
    vector_iterator operator--(int) noexcept {
        auto temp = *this;
        --ptr_;
        return temp;
    }

    vector_iterator& operator+=(difference_type n) noexcept {
        ptr_ += n;
        return *this;
    }
    vector_iterator& operator-=(difference_type n) noexcept {
        ptr_ -= n;
        return *this;
    }

    friend vector_iterator operator+(difference_type n,
                                     vector_iterator it) noexcept {
        return it += n;
    }
    friend vector_iterator operator+(vector_iterator it,
                                     difference_type n) noexcept {
        return it += n;
    }
    friend vector_iterator operator-(vector_iterator it,
                                     difference_type n) noexcept {
        return it -= n;
    }

    template <bool OtherConst>
    bool
    operator==(const vector_iterator<T, OtherConst>& other) const noexcept {
        return ptr_ == other.get();
    }

    template <bool OtherConst>
    std::strong_ordering
    operator<=>(const vector_iterator<T, OtherConst>& other) const noexcept {
        return ptr_ <=> other.get();
    }

    template <bool OtherConst>
    difference_type
    operator-(const vector_iterator<T, OtherConst>& other) const noexcept {
        return ptr_ - other.get();
    }

private:
    pointer ptr_{nullptr};
};

template <typename T, typename Allocator = std::allocator<T>> class vector {
public:
    using value_type = T;
    using reference = value_type&;
    using pointer = T*;
    using const_pointer = const T*;
    using const_reference = const value_type&;
    using iterator = vector_iterator<value_type, false>;
    using const_iterator = vector_iterator<value_type, true>;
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

    ~vector() noexcept { release(); }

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

    iterator begin() { return iterator(data_); }
    const_iterator begin() const { return const_iterator(data_); }

    iterator end() { return iterator(data_ + size_); }
    const_iterator end() const { return const_iterator(data_ + size_); }

    // capacity
    bool empty() const { return size_ == 0; }

    std::size_t capacity() const { return capacity_; }

    std::size_t size() const { return size_; }
    iterator insert(const_iterator pos, const T& value) {

        const auto pos_idx = static_cast<std::size_t>(pos - begin());
        if (size_ < capacity_) {
            shift_insert_one(pos_idx, value);
        } else {
            shift_realloc_one(pos_idx, value);
        }

        size_++;
        return begin() + pos_idx;
    }

    iterator insert(const_iterator pos, T&& value) {
        const auto pos_idx = static_cast<std::size_t>(pos - begin());
        if (size_ < capacity_) {
            shift_insert_one(pos_idx, std::move(value));
        } else {
            shift_realloc_one(pos_idx, std::move(value));
        }

        size_++;
        return begin() + pos_idx;
    }

    iterator insert(const_iterator pos, std::size_t count,
                    const_reference value) {
        const auto pos_idx = static_cast<std::size_t>(pos - begin());
        if (size_ + count < capacity_) {
            shift_insert(pos_idx, count, value);
        } else {
            shift_realloc(pos_idx, count, value);
        }

        size_ += count;
        return begin() + pos_idx;
    }

    iterator insert(const_iterator pos, std::initializer_list<T> ilist);
    template <typename InputIt>
    iterator insert(const iterator pos, InputIt first, InputIt last);

    template <typename... Args>
    iterator emplace(const_iterator pos, Args&&... args) {
        return insert(pos, std::forward<Args>(args)...);
    }

    void reserve(std::size_t new_cap) {
        if (new_cap <= capacity())
            return;

        auto new_buffer = reallocate(data_, new_cap);
        replace_buffer(new_buffer, new_cap);
    }

    void resize(std::size_t count) {
        if (count == size_)
            return;
        if (count < size_) {
            destroy_range(data_ + count, data_ + size_);
            size_ -= count;
        } else {
            insert(begin() + size_, count - size_, T{});
        }
    }

    void shrink_to_fit() {
        if (empty() || capacity_ == size_)
            return;

        auto* new_buffer = reallocate(data_, size_);
        replace_buffer(new_buffer, size_);
    }

    void resize(std::size_t count, const_reference value) {
        if (count == size_)
            return;
        if (count < size_) {
            destroy_range(data_ + count, data_ + size_);
            size_ -= count;
        } else {
            insert(begin() + size_, count - size_, value);
        }
    }

    // erase - what would the logic be
    // we take in a iterator and remove the element at that idx
    // then things need to the right of that idx need to be shifted left
    // can just do buff[i] = buff[i+1]
    // or i+count for how many were removed
    iterator erase(iterator pos) {
        if (empty())
            return pos;

        auto pos_idx = static_cast<std::size_t>(pos - begin());
        // iterate until we are at last-1?
        // can destroy element at last-1
        // update size
        for (auto i = pos_idx; i < size_ - 1; i++) {
            data_[i] = data_[i + 1];
        }
        destroy(data_ + --size_);
        return pos;
    }

    iterator erase(iterator first, iterator last) {
        if (empty())
            return first;

        /*
         * we have a range to destroy (first, last]
         * essentially, move stuff right to left right?
         * e.g. element at idx, replaced by element at:
         * what is last - first? e.g.  [1,2,3(first), 4, 5(last), 6]
         * [1,2,5,6]
         * to index 2 holding -> 5 - we have shifted 2 across
         * delta between last and first would be 4-2 = 2
         * we want to shift by delta = last - first
         * idx + ()
         * iterate until term case:
         * where termination should happen when we reach size_ - delta'th idx
         * from delta'th idx onwards, we destroy the elemnts
         * */

        const auto starting_pos = static_cast<std::size_t>(first - begin());
        const auto count = last - first;
        // iterate until we are at last-1?
        //
        // can destroy element at last-1
        // update size
        for (auto i = starting_pos; i < size_ - count; i++) {
            data_[i] = data_[i + count];
        }

        destroy_range(pointer_from_iterator(first),
                      pointer_from_iterator(last));
        size_ -= count;
        return first;
    }

    void pop_back() {
        // think we can just destroy
        // reduce size
        assert(!empty());
        destroy(data_ + --size_);
    }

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
    pointer pointer_from_iterator(iterator it) const noexcept {
        auto diff = it - begin();
        return data_ + diff;
    }
    pointer pointer_from_iterator(const_iterator it) const noexcept {
        auto diff = it - begin();
        return data_ + diff;
    }

    void release() noexcept {
        destroy_range(data_, data_ + size_);
        deallocate(data_, capacity_);
    }

    // allocator helpers
    pointer allocate(std::size_t n) {
        return allocator_traits::allocate(alloc_, n);
    }
    void deallocate(pointer slot, std::size_t n) {
        allocator_traits::deallocate(alloc_, slot, n);
    }

    template <typename... Args>
    void construct_n(pointer slot, std::size_t count, const_reference value) {
        std::size_t constructed = 0;
        try {
            for (std::ptrdiff_t i = 0; i < count; i++, constructed++) {
                construct(slot + i, value);
            }
        } catch (...) {
            destroy_range(slot, slot + constructed);
            throw;
        }
    }

    template <typename... Args> void construct(pointer slot, Args&&... args) {
        allocator_traits::construct(alloc_, slot, std::forward<Args>(args)...);
    }
    void destroy(pointer slot) { allocator_traits::destroy(alloc_, slot); }
    void destroy_range(pointer first, pointer last) noexcept {
        assert(first <= last);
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
    void relocate(pointer first, pointer last, pointer slot) {
        int number_of_relocations = 0;
        const std::ptrdiff_t size = last - first;
        try {
            for (std::ptrdiff_t i = 0; i < size; i++) {
                construct(slot + i, std::move_if_noexcept(*(first + i)));
                number_of_relocations++;
            }

        } catch (...) {
            // destroy the data that got constructed
            destroy_range(slot, slot + number_of_relocations);
            throw;
        }
    }
    void replace_buffer(pointer new_buffer, std::size_t new_cap) noexcept {
        // defstroy old content
        // deallocate old buffer
        // replace
        if (data_) {
            destroy_range(data_, data_ + size_);
            deallocate(data_, capacity_);
        }
        data_ = new_buffer;
        capacity_ = new_cap;
    }

    template <typename... Args>
    void shift_realloc_one(std::size_t pos, Args&&... args) {
        // logic:
        // the new_cap should be able to handle count elems + curr cap
        auto new_cap = grow_capacity();
        auto new_buffer = allocate(new_cap);

        bool inserted_new_val = false;
        bool inserted_lhs = false;

        try {
            // potential candidate for multiple insertion
            construct(new_buffer + pos, std::forward<Args>(args)...);
            inserted_new_val = true;

            relocate(data_, data_ + pos, new_buffer);
            inserted_lhs = true;

            relocate(data_ + pos, data_ + size_, new_buffer + pos + 1);
        } catch (...) {
            if (inserted_new_val) {
                destroy(new_buffer + pos);
            }
            if (inserted_lhs) {
                destroy_range(new_buffer, new_buffer + pos);
            }
            deallocate(new_buffer, new_cap);
            throw;
        }

        replace_buffer(new_buffer, new_cap);
    }

    template <typename... Args>
    void shift_realloc(std::size_t pos, std::size_t count,
                       const_reference value) {
        // logic:
        // the new_cap should be able to handle count elems + curr cap
        std::size_t new_cap;
        do {
            new_cap = grow_capacity();
        } while (new_cap < capacity_ + count);
        assert(new_cap >= size_ + count);
        auto new_buffer = allocate(new_cap);

        bool inserted_new_val = false;
        bool inserted_lhs = false;

        try {
            construct_n(new_buffer + pos, count, value);
            inserted_new_val = true;

            relocate(data_, data_ + pos, new_buffer);
            inserted_lhs = true;

            relocate(data_ + pos, data_ + size_, new_buffer + pos + count);
        } catch (...) {
            if (inserted_new_val) {
                destroy_range(new_buffer + pos, new_buffer + pos + count);
            }
            if (inserted_lhs) {
                destroy_range(new_buffer, new_buffer + pos);
            }
            deallocate(new_buffer, new_cap);
            throw;
        }

        replace_buffer(new_buffer, new_cap);
    }
    template <typename... Args>
    void shift_insert_one(std::size_t pos, Args&&... args) {
        assert(size_ < capacity_);

        if (pos == size_) {
            construct(data_, std::forward<Args>(args)...);
            return;
        }

        auto temp = T(std::forward<Args>(args)...);
        construct(data_ + size_, std::move(data_[size_ - 1]));
        for (auto i = size_ - 1; i > pos; i--) {
            data_[i] = std::move(data_[i - 1]);
        }
        data_[pos] = std::move(temp);
    }

    template <typename... Args>
    void shift_insert(std::size_t pos, std::size_t count, Args&&... args) {
        assert(size_ + count <= capacity_ &&
               "size should be less than total capacity");

        // if pos is at size, then just construct the new val from this point
        if (pos == size_) {
            for (auto i = 0; i < count; i++) {
                construct(data_ + pos + i, std::forward<Args>(args)...);
            }
            return;
        }

        // construct insertion data within the range of [size_, size + count -
        // 1)
        auto temp = value_type(std::forward<Args>(args)...);
        for (auto i = size_ + count - 1; i >= size_; i--) {
            construct(data_ + i, std::move_if_noexcept(data_[i - count]));
        }

        // does above work? idk
        // [x,x,x,x,x,,x,-,-,-,-]
        for (auto i = size_ - 1; i >= pos + count; i--) {
            data_[i] = std::move_if_noexcept(data_[i - count]);
        }

        for (auto i = pos; i < pos + count; i++) {
            data_[i] = temp;
        }
    }

    [[no_unique_address]]
    Allocator alloc_;

    std::size_t capacity_{0};
    std::size_t size_{0};
    pointer data_{nullptr};
};

} // namespace dev
