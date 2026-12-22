#pragma once

#include "creeper-qt/details/wrapper/indirect.hh"

#include <qwidget.h>

#include <memory>

namespace creeper {

/// @note
/// Ends after the calculation is completed or the controller call ends
struct ITransitionTask {
    virtual ~ITransitionTask() noexcept    = default;
    virtual auto update() noexcept -> bool = 0;
};

class Animatable {
public:
    explicit Animatable(QWidget& widget) noexcept;
    ~Animatable();

    Animatable(const Animatable&)            = delete;
    Animatable(Animatable&&)                 = delete;
    Animatable& operator=(const Animatable&) = delete;
    Animatable& operator=(Animatable&&)      = delete;

    auto set_frame_rate(int hz) noexcept -> void;
    auto get_frame_rate() const noexcept -> int;

    auto push_transition_task(std::unique_ptr<ITransitionTask> task) noexcept -> void;

private:
    struct Impl;
    Indirect<Impl> pimpl;
};

}
