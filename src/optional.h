#include <compare>
#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>

namespace dev {

// TODO: dont need to expose so much in the dev namespace
// should we create a detail namespace?

// forward declaration
template <typename T> class optional;

template <typename T, typename U>
concept can_equal = requires(T t, U u) {
    { t == u } -> std::convertible_to<bool>;
};

template <typename T, typename U>
concept can_order = requires(T t, U u) {
    { t < u } -> std::convertible_to<bool>;
    { t > u } -> std::convertible_to<bool>;
};

auto order_of = []<typename T, typename U>(const T& t, const U& u) {
    if constexpr (std::three_way_comparable_with<T, U>) {
        return t <=> u;
    } else if (t < u) {
        return std::weak_ordering::less;
    } else if (t > u) {
        return std::weak_ordering::greater;
    } else {
        return std::weak_ordering::equivalent;
    }
};

template <typename T, typename U>
using order_of_t = std::invoke_result_t<decltype(order_of), T, U>;

template <typename T> inline constexpr bool is_optional = false;

template <typename T> inline constexpr bool is_optional<optional<T>> = true;

template <typename From, typename To>
constexpr bool converts_from_any_cvref = std::disjunction_v<
    std::is_constructible<To, From>, std::is_convertible<From, To>,
    std::is_constructible<To, From&>, std::is_convertible<From&, To>,
    std::is_constructible<To, const From>, std::is_convertible<const From, To>,
    std::is_constructible<To, const From&>,
    std::is_convertible<const From&, To>>;

struct nullopt_t {};
constexpr inline nullopt_t nullopt{};

template <typename T> class optional {

    /*
     * REQUIREMENTS:
     *
     * CONSTRUCTORS:
     * always consider the following constructions:
     * optional<T> = optional<T>
     * optional<T> = optional<U>
     * optional<T> = (Args)
     *
     *
     * optional() noexcept;
     * optional( std::nullopt_t ) noexcept;
     *
     * COPY CTOR
     * optional( const optional& other );
     *
     * template < class U >
     * optional( const optional<U>& other );
     *
     *
     * MOVE CTOR
     * optional( optional&& other ) noexcept(some impl details about this? read
up.);
     *
     * template < class U >
     * optional( optional<U>&& other );
     *
     * not sure even if to do this? idk wagwarn
     * template< class... Args >
     * constexpr explicit optional( std::in_place_t, Args&&... args );
     *
     *
     * template< class U, class... Args >
     * constexpr explicit optional( std::in_place_t,
     *   std::initializer_list<U> ilist,
     *   Args&&... args )
     *
     *template < class U = std::remove_cv_t<T> >
     *constexpr optional( U&& value );

     DESTRUCTOR
     ~optional() {} // handle the union destruction correctly since union
                    // destructor just gets deleted if union holds a
non-trivially-destructable

     * OBSERVERS
     * operator->
     * operator*
     *
     * operator bool
     * has_value
     *
     * value
     * value_or
     *
     * */

    // TODO: check, can i use std::addressof(value_), or should i use
    // std::addressof - and why?
public:
    using value_type = T;

    optional() noexcept = default;
    explicit optional(nullopt_t) noexcept {}

    /* COPY CONSTRUCTORS */
    optional(const optional&)
        requires(!std::is_copy_constructible_v<T>)
    = delete;

    optional(const optional&)
        requires(std::is_trivially_copy_constructible_v<T>)
    = default;

    optional(const optional& other) : engaged_(other.engaged_) {
        if (engaged_) {
            construct(other.value_);
        }
    }
    template <typename U>
        requires converts_from_any_cvref<U, T>
    explicit(std::is_convertible_v<U&&, T>) optional(const optional<U>& other)
        : engaged_(other.engaged_) {
        if (engaged_) {
            construct(other.value_);
        }
    }
    /* MOVE CONSTRUCTORS */
    optional(optional&&)
        requires(!std::is_move_constructible_v<T>)
    = delete;

    optional(optional&&)
        requires(std::is_trivially_move_constructible_v<T>)
    = default;

    optional(optional&& other) : engaged_(other.engaged_) {
        if (engaged_) {
            construct(std::move(other.value_));
        }
    }

    template <typename U = std::remove_cv_t<T>>
        requires converts_from_any_cvref<U, T>
    explicit(std::is_convertible_v<T, U&&>) optional(U&& val) : engaged_(true) {
        construct(std::forward<U>(val));
    }

    ~optional() noexcept {
        if (engaged_)
            std::destroy_at(std::addressof(value_));
    }

    /* ASSIGNMENT AND SWAP */
    /*
    // copy assign
    // compile time constraint: is copyable T,

    nullopt assignment. resets the ting?
    copy assignment: compiletime constraint-> copy assignable, conditional
    noexcept move assigment: similar to copy assingment above

    forward assignment: accepts a type U? let's allow it to be decayed T
    conditional explicit and noexcept?

    copy assignment/move assignment when accepting type U
    compile time constraint: T constructible from U, T convertible from U
    conditional explicit?
    */
    optional& operator=(dev::nullopt_t) noexcept {
        reset();
        return *this;
    }

    optional& operator=(const optional& other)
        requires(std::is_copy_assignable_v<T>)
    {
        // assign others to this
        // if this no exist, we need to construct?
        // compile traits:
        // needs to be copyable,
        // other should be able to construct this too tho no?
        reset();
        if (other.has_value()) {
            construct(other.value_);
        }
        return *this;
    }

    optional& operator=(optional&& other) noexcept
        requires(std::is_move_assignable_v<T>)
    {
        reset();
        if (other.has_value()) {
            construct(std::move(other.value_));
        }
        return *this;
    }

    template <typename U = std::remove_cvref<T>>
    optional& operator=(U&& value)
        requires(!is_optional<U> && std::is_constructible_v<U, T> &&
                 std::is_assignable_v<U, T>)
    {
        reset();
        construct(std::forward<U>(value));
        return *this;
    }

    template <typename U>
    optional& operator=(const optional<U>& other)
        requires(converts_from_any_cvref<U, T>)
    {
        reset();
        if (other.has_value()) {
            construct(other.value_);
        }
        return *this;
    }

    template <typename U>
    optional& operator=(optional<U>&& other)
        requires(converts_from_any_cvref<U, T>)
    {
        reset();
        if (other.has_value()) {
            construct(std::move(other.value_));
        }
        return *this;
    }
    /* MODIFIERS */
    // return *this;
    // swap, reset, emplace

    void reset() noexcept {
        if (engaged_) {
            std::destroy_at(std::addressof(value_));
            engaged_ = false;
        }
    }

    void
    swap(optional& other) noexcept(std::is_nothrow_swappable_v<T> &&
                                   std::is_nothrow_move_constructible_v<T>) {
        if (engaged_ && other.engaged_) {
            using std::swap;
            swap(value_, other.value_);
        } else if (engaged_) {
            other.construct(std::move(value_));
            reset();
        } else if (other.engaged_) {
            construct(std::move(other.value_));
            other.reset();
        }
    }

    template <typename... Args> T& emplace(Args&&... args) {
        reset();
        construct(std::forward<Args>(args)...);
        return value_;
    }

    /* OBSERVERS */
    bool has_value() const noexcept { return engaged_; }

    template <typename Self> auto&& value(this Self&& self) noexcept {
        return std::forward<Self>(self).value_;
    }

    template <typename U = std::remove_cv_t<T>>
        requires std::is_constructible_v<T, U&&>
    T& value_or(U&& default_value) noexcept {
        return engaged_ ? value_ : default_value;
    }

    template <typename Self> auto&& operator*(this Self&& self) noexcept {
        return std::forward<Self>(self).value_;
    }

    T* operator->() noexcept { return std::addressof(value_); }
    const T* operator->() const noexcept { return std::addressof(value_); }

    /* COMPARISONS */
    // compare between the following pairs:
    // optional + nullopt
    // optional + optional
    // optional + scalar val?

    // concepts for the following: can we equal<T,U>, can we order<T,U>
    // let's consider initial optional+optional comparison?
    //
    template <typename U>
    friend order_of_t<T, U> operator<=>(const optional<T>& a,
                                        const optional<U>& b)
        requires can_order<T, U>
    {
        if (a.has_value() && b.has_value()) {
            return order_of(*a, *b);
        }

        // order false values before truthy ones
        // intuitive - yes, think about 0 before 1...
        return a.has_value() <=> b.has_value();
    }

    template <typename U>
    friend bool operator==(const optional<T>& a, const optional<U>& b)
        requires can_equal<T, U>
    {
        if (a.has_value() && b.has_value())
            return a.value() == b.value();

        return false;
    }

    friend std::strong_ordering operator<=>(const optional& a, nullopt_t) {
        return a.has_value() <=> false;
    }

    friend bool operator==(const optional& a, nullopt_t) {
        return !a.has_value();
    }

    template <typename U>
    friend order_of_t<T, U> operator<=>(const optional<T>& a, const U& b)
        requires(!is_optional<U> && can_order<T, U>)
    {
        if (a.has_value()) {
            return order_of(*a, b);
        }

        return std::strong_ordering::less;
    }

    template <typename U>
        requires(!is_optional<U> && can_equal<T, U>)
    friend bool operator==(const optional<T>& a, const U& b) {
        if (a.has_value())
            return a.value() == b;

        return false;
    }

    /* MONADICS */
    // and_then, transform, or_else
    //

    /*
     * use deducing this to handle all cases
     * add constraints for the function
     * is function invocable with the specified type?
     * capture the return type of the function
     *
     * compile time constratins:
     * f has to be invocable w/ deref'd self?
     *
     * */
    template <typename Self, typename F>
    auto and_then(this Self&& self, F&& f) {
        using Result = std::remove_cvref_t<
            std::invoke_result_t<F, decltype(*std::forward<Self>(self))>>;
        static_assert(is_optional<Result>,
                      "and_then monadic needs to return an optional");
        return self.engaged_
                   ? std::invoke(std::forward<F>(f), *std::forward<Self>(self))
                   : Result{};
    };

    template <typename Self, typename F>
    auto transform(this Self&& self, F&& f) {
        // return type should: not be optional, also should be invokable w/self
        using Result = std::remove_cvref_t<
            std::invoke_result_t<F, decltype(*std::forward<Self>(self))>>;
        if (!self.engaged_)
            return optional<Result>();
        return optional<T>(
            std::invoke(std::forward<F>(f), *std::forward<Self>(self)));
    }

    template <typename Self, std::invocable F>
    auto or_else(this Self&& self, F&& f) {
        using Result = std::remove_cvref_t<std::invoke_result_t<F>>;
        static_assert(!is_optional<Result>,
                      "or_else monadic's function must not return an optional");
        return self.engaged_ ? *std::forward<Self>(self)
                             : std::invoke(std::forward<F>(f));
    }

private:
    template <typename... Args> void construct(Args&&... args) {
        std::construct_at(std::addressof(value_), std::forward<Args>(args)...);
        engaged_ = true;
    }

    bool engaged_{false};
    union {
        char dummy_;
        T value_;
    };
};
} // namespace dev
