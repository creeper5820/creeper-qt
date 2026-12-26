#pragma once
#include "animatable.hh"

namespace creeper {

// TODO: 使用 tag_invoke 来提供定制点
template <class T>
concept transition_state_trait = requires(T& t) {
    typename T::ValueT;
    { t.get_value() } -> std::same_as<typename T::ValueT>;
    { t.get_target() } -> std::same_as<typename T::ValueT>;

    { t.set_value(std::declval<typename T::ValueT>()) };
    { t.set_target(std::declval<typename T::ValueT>()) };

    { t.update() } -> std::same_as<bool>;
};

// Functor like lambda
template <transition_state_trait State>
struct TransitionTask : public ITransitionTask {
public:
    explicit TransitionTask(std::shared_ptr<State> state, std::shared_ptr<bool> token) noexcept
        : state { std::move(state) }
        , running { std::move(token) } { }

    ~TransitionTask() override = default;

    auto update() noexcept -> bool override {
        return *running && state->update(); //
    }

private:
    std::shared_ptr<State> state;
    std::shared_ptr<bool> running;
};

template <transition_state_trait State>
struct TransitionValue {
public:
    using T = State::ValueT;

    template <typename... Args>
    static auto make_state(Args&&... args) noexcept {
        return std::make_shared<State>(std::forward<Args>(args)...);
    }

    explicit TransitionValue(Animatable& animatable, std::shared_ptr<State> state) noexcept
        : animatable { animatable }
        , state { std::move(state) } { }

    template <typename... Args>
        requires std::constructible_from<State, Args...>
    explicit TransitionValue(Animatable& animatable, Args&&... args) noexcept
        : TransitionValue { animatable, make_state(std::forward<Args>(args)...) } { }

    auto get_state() const noexcept -> State& {
        return *state;
    }

    auto get_value() const noexcept {
        return state->get_value();
    }

    auto get_target() const noexcept {
        return state->get_target();
    }

    operator T() const noexcept {
        return state->get_value();
    }

    auto operator=(const T& to) noexcept -> TransitionValue& {
        transition_to(to);
        return *this;
    }

    auto transition_to(const T& to) noexcept -> void {
        // Update target of state
        state->set_target(to);

        // Clear last transition task
        if (running) {
            *running = false;
        }
        running = std::make_shared<bool>(true);

        // Push new transition task
        auto task = std::make_unique<TransitionTask<State>>(state, running);
        animatable.push_transition_task(std::move(task));
    }
    auto cancel() noexcept -> void {
        if (running) *running = false;
    }
    auto snap_to(T to) noexcept -> void {
        state->set_value(std::move(to));
        state->set_target(std::move(to));
        if (running) *running = false;
    }

private:
    std::shared_ptr<State> state;
    std::shared_ptr<bool> running;

    Animatable& animatable;
};

template <transition_state_trait State>
inline auto make_transition(Animatable& core, std::shared_ptr<State> state) {
    return std::make_unique<TransitionValue<State>>(core, state);
}

}
