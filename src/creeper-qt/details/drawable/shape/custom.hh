#pragma once

#include "creeper-qt/details/drawable/core.hh"

#include <concepts>
#include <type_traits>
#include <utility>

namespace creeper::drawable {

template <class Fn>
struct Custom {
    struct State {
        QSizeF size;
        QPointF origin;
    };
    State state;
    Fn draw;

    explicit Custom(const State& state, Fn draw) noexcept(std::is_nothrow_move_constructible_v<Fn>)
        requires std::invocable<const Fn&, const State&, QPainter&>
        : state { state }
        , draw { std::move(draw) } { }

    friend auto dsl_invoke(details::draw_t, const Custom& self, QPainter& handler) {
        handler.save();
        handler.translate(self.state.origin);
        self.draw(self.state, handler);
        handler.restore();
    }

    friend auto dsl_invoke(details::size_t, const Custom& self) -> QSizeF {
        return self.state.size;
    }
};

}
