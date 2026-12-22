#include <creeper-qt/details/wrapper/indirect.hh>

#undef NDEBUG
#include <cassert>
#include <print>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <vector>

using creeper::Indirect;

// 1. 不完整类型 PIMPL 场景
class PimplHost {
public:
    explicit PimplHost(int v);
    ~PimplHost();

    PimplHost(const PimplHost&);
    PimplHost(PimplHost&&) noexcept;
    auto operator=(const PimplHost&) -> PimplHost&;
    auto operator=(PimplHost&&) noexcept -> PimplHost&;

    auto value() const -> int;
    auto set_value(int v) -> void;

private:
    struct Impl;
    Indirect<Impl> pimpl;
};

struct PimplHost::Impl {
    int v = 0;

    auto get() const -> int {
        return v;
    }
    auto set(int x) -> void {
        v = x;
    }
};

PimplHost::PimplHost(int v)
    : pimpl { std::in_place, v } { }
PimplHost::~PimplHost()                                       = default;
PimplHost::PimplHost(const PimplHost&)                        = default;
PimplHost::PimplHost(PimplHost&&) noexcept                    = default;
auto PimplHost::operator=(const PimplHost&) -> PimplHost&     = default;
auto PimplHost::operator=(PimplHost&&) noexcept -> PimplHost& = default;

auto PimplHost::value() const -> int {
    return pimpl->get();
}
auto PimplHost::set_value(int v) -> void {
    pimpl->set(v);
}

// 2. const 与值类别传播编译期断言
static_assert(sizeof(Indirect<int>) == sizeof(int*));
static_assert(std::is_same_v<decltype(*std::declval<Indirect<int>&>()), int&>);
static_assert(std::is_same_v<decltype(*std::declval<const Indirect<int>&>()), const int&>);
static_assert(std::is_same_v<decltype(*std::declval<Indirect<int>&&>()), int&&>);
static_assert(std::is_same_v<decltype(*std::declval<const Indirect<int>&&>()), const int&&>);
static_assert(std::is_same_v<decltype(std::declval<Indirect<int>&>().operator->()), int*>);
static_assert(
    std::is_same_v<decltype(std::declval<const Indirect<int>&>().operator->()), const int*>);

// 3. constexpr 求值验证
constexpr auto constexpr_smoke() -> int {
    auto a = Indirect<int> { 10 };
    auto b = a;
    *b     = 20;
    auto c = std::move(a);
    if (!a.valueless_after_move()) return -1;
    a = 5;
    if (a.valueless_after_move()) return -2;
    swap(a, b);
    return *a + *b + *c; // 20 + 5 + 10 = 35
}
static_assert(constexpr_smoke() == 35);

// 4. 存活计数与异常安全测试类型
struct ThrowOnCopy {
    static inline int alive      = 0;
    static inline bool will_fail = false;

    int value;

    explicit ThrowOnCopy(int v = 0)
        : value { v } {
        ++alive;
    }
    ThrowOnCopy(const ThrowOnCopy& other)
        : value { other.value } {
        if (will_fail) throw std::runtime_error { "copy failed" };
        ++alive;
    }
    auto operator=(const ThrowOnCopy& other) -> ThrowOnCopy& {
        if (will_fail) throw std::runtime_error { "assign failed" };
        value = other.value;
        return *this;
    }
    ~ThrowOnCopy() {
        --alive;
    }
};

auto main() -> int {
    // PIMPL 拷贝 / 移动 / const 传播
    {
        auto a = PimplHost { 42 };
        assert(a.value() == 42);

        auto b = a;
        b.set_value(99);
        assert(a.value() == 42);
        assert(b.value() == 99);

        auto c = std::move(b);
        assert(c.value() == 99);

        a = c;
        assert(a.value() == 99);
    }

    // 默认构造 / in_place / initializer_list / CTAD
    {
        auto def = Indirect<std::string> { };
        assert(!def.valueless_after_move());
        assert(def->empty());

        auto str = Indirect<std::string> { std::in_place, 4, 'x' };
        assert(*str == "xxxx");

        auto vec = Indirect<std::vector<int>> { std::in_place, { 1, 2, 3 } };
        assert(vec->size() == 3 && (*vec)[2] == 3);

        auto deduced = Indirect { 123 };
        static_assert(std::is_same_v<decltype(deduced), Indirect<int>>);
        assert(*deduced == 123);
    }

    // 移动后 valueless_after_move、再赋值恢复、自赋值
    {
        auto a = Indirect<int> { 7 };
        auto b = std::move(a);
        assert(a.valueless_after_move());
        assert(!b.valueless_after_move() && *b == 7);

        // 拷贝 valueless
        auto c = a;
        assert(c.valueless_after_move());

        // 赋值 valueless 给有值对象
        b = c;
        assert(b.valueless_after_move());

        // 从值恢复
        a = 15;
        assert(!a.valueless_after_move() && *a == 15);

        // 从有值对象拷贝恢复
        b = a;
        assert(!b.valueless_after_move() && *b == 15);

        // 自赋值
        auto& ref = a;
        a         = ref;
        assert(!a.valueless_after_move() && *a == 15);
    }

    // 比较运算（含 valueless 与异构比较）
    {
        auto a = Indirect<int> { 1 };
        auto b = Indirect<int> { 2 };
        auto c = Indirect<int> { 1 };
        auto v = Indirect<int> { 0 };
        auto m = std::move(v);
        (void)m;

        assert(a == c);
        assert(a != b);
        assert(a < b);
        assert(a == 1);
        assert(1 == a);
        assert(a < 2);
        assert(0 < a);

        assert(v.valueless_after_move());
        assert(v == v);
        assert(v != a);
        assert(v != 0);
        assert(v < a);
        assert(v < 0);
        assert(a > v);
    }

    // std::hash
    {
        auto set = std::unordered_set<Indirect<int>> { };
        set.insert(Indirect<int> { 10 });
        set.insert(Indirect<int> { 20 });
        set.insert(Indirect<int> { 10 });
        assert(set.size() == 2);
        assert(set.contains(Indirect<int> { 20 }));

        auto moved = Indirect<int> { 1 };
        auto sink  = std::move(moved);
        (void)sink;
        assert(std::hash<Indirect<int>> { }(moved) == 0);
    }

    // 存活计数与异常安全
    {
        ThrowOnCopy::will_fail = false;
        {
            auto a = Indirect<ThrowOnCopy> { std::in_place, 1 };
            auto b = Indirect<ThrowOnCopy> { std::in_place, 2 };
            assert(ThrowOnCopy::alive == 2);

            ThrowOnCopy::will_fail = true;
            auto caught            = false;
            try {
                auto c = a;
                (void)c;
            } catch (const std::runtime_error&) {
                caught = true;
            }
            assert(caught);
            assert(ThrowOnCopy::alive == 2);
            assert(a->value == 1);

            ThrowOnCopy::will_fail = false;
        }
        assert(ThrowOnCopy::alive == 0);
    }

    std::println("indirect: all ok");
    return 0;
}
