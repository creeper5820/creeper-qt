#pragma once

#include <compare>
#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <type_traits>
#include <utility>

namespace creeper {

template <typename T>
class Indirect;

namespace details {

    template <typename T>
    inline constexpr bool is_indirect_v = false;

    template <typename T>
    inline constexpr bool is_indirect_v<Indirect<T>> = true;

}

/// @brief C++26 std::indirect<T> 的值语义间接拥有封装（不含 Allocator 参数）
///
/// 支持不完整类型成员声明（如 PIMPL 模式的 `struct Impl; Indirect<Impl> pimpl;`），
/// 具备 const 传播、深拷贝、移动语义（移动后进入 valueless_after_move 状态）与原地构造。
template <typename T>
class Indirect {
    static_assert(!std::is_array_v<T>, "Indirect<T> cannot hold array types");
    static_assert(!std::is_same_v<std::remove_cv_t<T>, std::in_place_t>,
        "Indirect<T> cannot hold std::in_place_t");
    static_assert(std::is_object_v<T>, "Indirect<T> requires an object type");

public:
    using value_type = T;

    constexpr Indirect()
        : ptr_ { new T() } { }

    template <typename U = T>
        requires(!std::same_as<std::remove_cvref_t<U>, Indirect>)
        && (!std::same_as<std::remove_cvref_t<U>, std::in_place_t>) && std::constructible_from<T, U>
    constexpr explicit Indirect(U&& u)
        : ptr_ { new T(std::forward<U>(u)) } { }

    template <typename... Args>
        requires std::constructible_from<T, Args...>
    constexpr explicit Indirect(std::in_place_t, Args&&... args)
        : ptr_ { new T(std::forward<Args>(args)...) } { }

    template <typename U, typename... Args>
        requires std::constructible_from<T, std::initializer_list<U>&, Args...>
    constexpr explicit Indirect(std::in_place_t, std::initializer_list<U> il, Args&&... args)
        : ptr_ { new T(il, std::forward<Args>(args)...) } { }

    constexpr Indirect(const Indirect& other)
        : ptr_ { other.valueless_after_move() ? nullptr : new T(*other.ptr_) } { }

    constexpr Indirect(Indirect&& other) noexcept
        : ptr_ { std::exchange(other.ptr_, nullptr) } { }

    constexpr ~Indirect() {
        delete ptr_;
    }

    constexpr auto operator=(const Indirect& other) -> Indirect& {
        if (this == &other) return *this;
        if (other.valueless_after_move()) {
            delete ptr_;
            ptr_ = nullptr;
            return *this;
        }
        if constexpr (std::is_copy_assignable_v<T>) {
            if (!valueless_after_move()) {
                *ptr_ = *other.ptr_;
                return *this;
            }
        }
        auto* fresh = new T(*other.ptr_);
        delete ptr_;
        ptr_ = fresh;
        return *this;
    }

    constexpr auto operator=(Indirect&& other) noexcept -> Indirect& {
        if (this != &other) {
            delete ptr_;
            ptr_ = std::exchange(other.ptr_, nullptr);
        }
        return *this;
    }

    template <typename U = T>
        requires(!std::same_as<std::remove_cvref_t<U>, Indirect>)
        && std::constructible_from<T, U> && std::assignable_from<T&, U>
    constexpr auto operator=(U&& u) -> Indirect& {
        if (!valueless_after_move()) {
            *ptr_ = std::forward<U>(u);
        } else {
            ptr_ = new T(std::forward<U>(u));
        }
        return *this;
    }

    constexpr auto operator*() & noexcept -> T& {
        return *ptr_;
    }
    constexpr auto operator*() const& noexcept -> const T& {
        return *ptr_;
    }
    constexpr auto operator*() && noexcept -> T&& {
        return std::move(*ptr_);
    }
    constexpr auto operator*() const&& noexcept -> const T&& {
        return std::move(*ptr_);
    }

    constexpr auto operator->() noexcept -> T* {
        return ptr_;
    }
    constexpr auto operator->() const noexcept -> const T* {
        return ptr_;
    }

    [[nodiscard]] constexpr auto valueless_after_move() const noexcept -> bool {
        return ptr_ == nullptr;
    }

    constexpr auto swap(Indirect& other) noexcept -> void {
        std::swap(ptr_, other.ptr_);
    }

    friend constexpr auto swap(Indirect& lhs, Indirect& rhs) noexcept -> void {
        lhs.swap(rhs);
    }

private:
    T* ptr_ = nullptr;
};

template <typename T>
Indirect(T) -> Indirect<T>;

template <typename T, typename U>
    requires requires(const T& lhs, const U& rhs) {
        { lhs == rhs } -> std::convertible_to<bool>;
    }
constexpr auto operator==(const Indirect<T>& lhs, const Indirect<U>& rhs) -> bool {
    if (lhs.valueless_after_move() || rhs.valueless_after_move()) {
        return lhs.valueless_after_move() == rhs.valueless_after_move();
    }
    return *lhs == *rhs;
}

template <typename T, typename U>
    requires(!details::is_indirect_v<U>) && requires(const T& lhs, const U& rhs) {
        { lhs == rhs } -> std::convertible_to<bool>;
    }
constexpr auto operator==(const Indirect<T>& lhs, const U& rhs) -> bool {
    if (lhs.valueless_after_move()) return false;
    return *lhs == rhs;
}

template <typename T, typename U>
    requires requires(const T& lhs, const U& rhs) { lhs <=> rhs; }
constexpr auto operator<=>(const Indirect<T>& lhs, const Indirect<U>& rhs)
    -> decltype(*lhs <=> *rhs) {
    if (lhs.valueless_after_move() || rhs.valueless_after_move()) {
        return !lhs.valueless_after_move() <=> !rhs.valueless_after_move();
    }
    return *lhs <=> *rhs;
}

template <typename T, typename U>
    requires(!details::is_indirect_v<U>) && requires(const T& lhs, const U& rhs) { lhs <=> rhs; }
constexpr auto operator<=>(const Indirect<T>& lhs, const U& rhs) -> decltype(*lhs <=> rhs) {
    if (lhs.valueless_after_move()) return std::strong_ordering::less;
    return *lhs <=> rhs;
}

}

template <typename T>
struct std::hash<creeper::Indirect<T>> {
    constexpr auto operator()(const creeper::Indirect<T>& value) const
        noexcept(noexcept(std::hash<std::remove_const_t<T>> { }(*value))) -> std::size_t
        requires requires(const std::remove_const_t<T>& v) {
            { std::hash<std::remove_const_t<T>> { }(v) } -> std::convertible_to<std::size_t>;
        }
    {
        if (value.valueless_after_move()) return 0;
        return std::hash<std::remove_const_t<T>> { }(*value);
    }
};
