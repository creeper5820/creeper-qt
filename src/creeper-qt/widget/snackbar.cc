#include "snackbar.hh"

#include "creeper-qt/details/drawable/core.hh"
#include "creeper-qt/details/drawable/layout/box.hh"
#include "creeper-qt/details/drawable/layout/surface.hh"
#include "creeper-qt/details/drawable/logic/if.hh"
#include "creeper-qt/details/drawable/shape/custom.hh"
#include "creeper-qt/details/drawable/shape/rect.hh"
#include "creeper-qt/details/drawable/shape/text.hh"
#include "creeper-qt/details/token/sys/font.hh"
#include "creeper-qt/details/token/sys/shadow.hh"
#include "creeper-qt/utility/animation/animatable.hh"
#include "creeper-qt/utility/animation/state/tween.hh"
#include "creeper-qt/utility/animation/transition.hh"

#include <qevent.h>
#include <qfontmetrics.h>
#include <qpainter.h>
#include <qpointer.h>
#include <qtextlayout.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace creeper {

struct Snackbar::Impl {
    using Tween = TransitionValue<TweenState<double>>;

    enum class Button : int { ACTION = 0, DISMISS = 1, NONE = -1 };

    /// @brief 固定行高的多行正文，行内按 Compose 的 LineHeightStyle.Alignment.Center 居中
    struct Paragraph {
        QTextLayout layout;
        int width       = -1;
        int lines       = 1;
        int line_height = 0;
        int baseline    = 0;

        auto set(const QString& text, const Font& font) -> void {
            layout.setText(text);
            layout.setFont(font);

            auto option = QTextOption { };
            option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            layout.setTextOption(option);

            line_height = static_cast<int>(std::round(font.line_height));
            baseline    = font_baseline(font);
            width       = -1;
        }

        auto relayout(int max_width) -> void {
            if (width == max_width)
                return;

            const auto metrics   = QFontMetricsF { layout.font() };
            const auto glyph_top = (line_height - (metrics.ascent() + metrics.descent())) / 2;

            lines = 0;
            layout.beginLayout();
            for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
                line.setLineWidth(std::max(max_width, 0));
                line.setPosition(QPointF { 0, lines * line_height + glyph_top });
                ++lines;
            }
            layout.endLayout();

            lines = std::max(lines, 1);
            width = max_width;
        }

        auto height() const -> int {
            return lines * line_height;
        }

        auto last_baseline() const -> int {
            return (lines - 1) * line_height + baseline;
        }
    };

    struct Geometry {
        QRect surface;
        QPoint text;
        QRect action;
        QRect dismiss;
        int height = 0;
    };

    static auto font_baseline(const Font& font) -> int {
        const auto metrics = QFontMetricsF { font };
        return static_cast<int>(std::round(
            (font.line_height - (metrics.ascent() + metrics.descent())) / 2 + metrics.ascent()));
    }

    static auto with_alpha(QColor color, double alpha) -> QColor {
        color.setAlphaF(std::clamp(alpha, 0.0, 1.0) * color.alphaF());
        return color;
    }

    static auto centered(const QRect& box, const QSize& size) -> QRectF {
        return QRectF {
            box.x() + (box.width() - size.width()) / 2.0,
            box.y() + (box.height() - size.height()) / 2.0,
            static_cast<qreal>(size.width()),
            static_cast<qreal>(size.height()),
        };
    }

    static auto is_activate_key(int key) -> bool {
        return key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter;
    }

    struct Indication {
        Tween hover;
        Tween focus;
        Tween press;

        explicit Indication(Animatable& animatable) noexcept
            : hover { animatable }
            , focus { animatable }
            , press { animatable } {
            for (auto* tween : { &hover, &focus, &press })
                tween->get_state().config.easing = Defaults::kEasingLinearCubicBezier;
        }
    };

    Snackbar& self;
    Animatable animatable { self };

    QString text;
    QString action_label;
    bool with_dismiss_action = false;
    bool action_on_new_line  = false;

    Measurements measurements;
    Colors colors;

    Font supporting_font;
    Font action_font;
    mutable Paragraph paragraph;

    QPointer<Elevation> elevation = new Elevation { Defaults::kContainerElevation };

    std::array<Indication, 2> indications { Indication { animatable }, Indication { animatable } };
    Button hovered = Button::NONE;
    Button pressed = Button::NONE;
    Button focused = Button::NONE;

    bool focus_visible = false;

    explicit Impl(Snackbar& self) noexcept
        : self { self } {
        self.setGraphicsEffect(elevation);

        auto policy = QSizePolicy { QSizePolicy::Preferred, QSizePolicy::Preferred };
        policy.setHeightForWidth(true);
        self.setSizePolicy(policy);
        self.setMouseTracking(true);

        update_fonts();
        update_focus_policy();
    }

    // 尺寸与布局

    auto visual_size(Button button) const -> QSize {
        if (button == Button::DISMISS) {
            const auto size = measurements.dismiss_container_size.px();
            return QSize { size, size };
        }
        const auto label = QFontMetrics { action_font }.horizontalAdvance(action_label);
        const auto line  = static_cast<int>(std::round(action_font.line_height));
        return QSize {
            std::max(measurements.action_min_width.px(),
                label + 2 * measurements.action_horizontal_padding.px()),
            std::max(measurements.action_min_height.px(),
                line + 2 * measurements.action_vertical_padding.px()),
        };
    }

    auto touch_size(Button button) const -> QSize {
        const auto visible =
            button == Button::ACTION ? !action_label.isEmpty() : with_dismiss_action;
        if (!visible)
            return QSize { 0, 0 };
        const auto target = measurements.touch_target_size.px();
        return visual_size(button).expandedTo(QSize { target, target });
    }

    auto compute(int widget_width) const -> Geometry {
        const auto margin    = measurements.snackbar_padding.px();
        const auto available = std::max(widget_width - 2 * margin, 0);
        const auto max_width = measurements.container_max_width.px();
        const auto start     = measurements.horizontal_spacing.px();
        const auto end = with_dismiss_action ? 0 : measurements.horizontal_spacing_button_side.px();
        const auto action  = touch_size(Button::ACTION);
        const auto dismiss = touch_size(Button::DISMISS);

        auto geometry = Geometry { };

        if (action_on_new_line && !action_label.isEmpty()) {
            const auto surface_width = std::min(available, max_width);
            paragraph.relayout(
                surface_width - start - measurements.horizontal_spacing_button_side.px());

            const auto top =
                std::max(0, measurements.height_to_first_line.px() - paragraph.baseline);
            const auto bottom          = std::max(0,
                measurements.long_button_vertical_offset.px()
                    - (paragraph.height() - paragraph.last_baseline()));
            const auto text_box_height = top + paragraph.height() + bottom;

            const auto buttons_end = surface_width - end;
            const auto row_height  = std::max(action.height(), dismiss.height());

            geometry.dismiss =
                QRect { QPoint { buttons_end - dismiss.width(), text_box_height }, dismiss };
            geometry.action =
                QRect { QPoint { geometry.dismiss.x() - action.width(), text_box_height }, action };
            geometry.text    = QPoint { start, top };
            geometry.surface = QRect { 0, 0, surface_width,
                text_box_height + row_height + measurements.separate_button_extra_y.px() };
        } else {
            const auto content_width = std::clamp(available - start - end, 0, max_width);
            const auto extra_spacing =
                with_dismiss_action ? 0 : measurements.text_end_extra_spacing.px();
            paragraph.relayout(
                std::max(content_width - action.width() - dismiss.width() - extra_spacing, 0));

            const auto vertical_padding = measurements.vertical_padding.px();
            const auto text_height      = paragraph.height() + 2 * vertical_padding;
            const auto first_baseline   = vertical_padding + paragraph.baseline;

            auto container_height = 0;
            auto text_y           = 0;
            auto action_y         = 0;
            if (paragraph.lines == 1) {
                const auto visual          = visual_size(Button::ACTION);
                const auto action_line     = static_cast<int>(std::round(action_font.line_height));
                const auto action_baseline = (action.height() - visual.height()) / 2
                    + (visual.height() - action_line) / 2 + font_baseline(action_font);

                container_height = std::max({ measurements.single_line_container_height.px(),
                  action.height(), dismiss.height() });
                text_y           = (container_height - text_height) / 2;
                action_y         = text_y + first_baseline - action_baseline;
            } else {
                text_y = measurements.height_to_first_line.px() - first_baseline;
                container_height =
                    std::max(measurements.two_lines_container_height.px(), text_y + text_height);
                action_y = (container_height - action.height()) / 2;
            }

            const auto dismiss_x = start + content_width - dismiss.width();
            const auto dismiss_y = (container_height - dismiss.height()) / 2;
            geometry.dismiss     = QRect { QPoint { dismiss_x, dismiss_y }, dismiss };
            geometry.action  = QRect { QPoint { dismiss_x - action.width(), action_y }, action };
            geometry.text    = QPoint { start, text_y + vertical_padding };
            geometry.surface = QRect { 0, 0, start + content_width + end, container_height };
        }

        const auto offset = QPoint { margin + (available - geometry.surface.width()) / 2, margin };
        geometry.surface.translate(offset);
        geometry.action.translate(offset);
        geometry.dismiss.translate(offset);
        geometry.text += offset;
        geometry.height = geometry.surface.height() + 2 * margin;
        return geometry;
    }

    auto preferred_width() const -> int {
        const auto margin    = measurements.snackbar_padding.px();
        const auto max_width = measurements.container_max_width.px();
        if (action_on_new_line && !action_label.isEmpty())
            return 2 * margin + max_width;

        const auto end = with_dismiss_action ? 0 : measurements.horizontal_spacing_button_side.px();
        return 2 * margin + measurements.horizontal_spacing.px() + max_width + end;
    }

    auto minimum_width() const -> int {
        const auto margin = measurements.snackbar_padding.px();
        const auto end = with_dismiss_action ? 0 : measurements.horizontal_spacing_button_side.px();
        const auto extra = with_dismiss_action ? 0 : measurements.text_end_extra_spacing.px();
        return 2 * margin + measurements.horizontal_spacing.px()
            + touch_size(Button::ACTION).width() + touch_size(Button::DISMISS).width() + extra
            + end;
    }

    // 状态与动画

    auto relayout() -> void {
        self.updateGeometry();
        self.update();
    }

    auto update_fonts() -> void {
        supporting_font = Font { Defaults::kSupportingTextFont, self.font() };
        action_font     = Font { Defaults::kActionLabelTextFont, self.font() };
        paragraph.set(text, supporting_font);
        relayout();
    }

    auto edge_button(bool last) const -> Button {
        const auto first  = !action_label.isEmpty() ? Button::ACTION : Button::NONE;
        const auto second = with_dismiss_action ? Button::DISMISS : Button::NONE;
        return last ? (second != Button::NONE ? second : first)
                    : (first != Button::NONE ? first : second);
    }

    auto update_focus_policy() -> void {
        const auto has_button = !action_label.isEmpty() || with_dismiss_action;
        self.setFocusPolicy(has_button ? Qt::StrongFocus : Qt::NoFocus);
        if (!has_button)
            set_focused(Button::NONE);
        else if ((focused == Button::ACTION && action_label.isEmpty())
            || (focused == Button::DISMISS && !with_dismiss_action))
            set_focused(edge_button(false));
    }

    auto hit_test(const QPoint& position) const -> Button {
        const auto geometry = compute(self.width());
        if (!action_label.isEmpty() && geometry.action.contains(position))
            return Button::ACTION;
        if (with_dismiss_action && geometry.dismiss.contains(position))
            return Button::DISMISS;
        return Button::NONE;
    }

    auto transition(Button& slot, Tween Indication::* channel, auto in_duration, auto out_duration,
        double target, Button next) -> void {
        const auto animate = [&](Button button, auto duration, double to) {
            if (button == Button::NONE)
                return;
            auto& tween                       = indications[static_cast<int>(button)].*channel;
            tween.get_state().config.duration = duration;
            tween.transition_to(to);
        };
        animate(slot, out_duration, 0.0);
        slot = next;
        if (target > 0.0)
            animate(slot, in_duration, target);
        self.update();
    }

    auto set_hovered(Button button) -> void {
        if (hovered == button)
            return;
        transition(hovered, &Indication::hover, Defaults::kStateLayerDefaultDuration,
            Defaults::kStateLayerDefaultDuration, 1.0, button);
    }

    auto set_focused(Button button) -> void {
        if (focused == button)
            return;
        transition(focused, &Indication::focus, Defaults::kStateLayerFocusInDuration,
            Defaults::kStateLayerDefaultDuration, focus_visible ? 1.0 : 0.0, button);
    }

    auto press(Button button) -> void {
        transition(pressed, &Indication::press, Defaults::kFadeInDuration,
            Defaults::kFadeOutDuration, Defaults::kPressedStateLayerOpacity, button);
    }

    auto release(bool fire) -> void {
        const auto button = pressed;
        transition(pressed, &Indication::press, Defaults::kFadeInDuration,
            Defaults::kFadeOutDuration, 0.0, Button::NONE);
        if (fire && button == Button::ACTION)
            Q_EMIT self.actionPerformed();
        if (fire && button == Button::DISMISS)
            Q_EMIT self.dismissed();
    }

    // 事件

    auto handle_event(QEvent* event) -> bool {
        const auto mouse_pos = [&] {
            return dynamic_cast<QMouseEvent*>(event)->position().toPoint();
        };

        switch (event->type()) {
        case QEvent::FontChange:
            update_fonts();
            break;
        case QEvent::Leave:
            set_hovered(Button::NONE);
            break;
        case QEvent::MouseMove:
            set_hovered(hit_test(mouse_pos()));
            break;
        case QEvent::MouseButtonPress: {
            if (dynamic_cast<QMouseEvent*>(event)->button() != Qt::LeftButton)
                break;
            if (const auto button = hit_test(mouse_pos()); button != Button::NONE) {
                set_hovered(button);
                press(button);
            }
            break;
        }
        case QEvent::MouseButtonRelease: {
            if (dynamic_cast<QMouseEvent*>(event)->button() != Qt::LeftButton)
                break;
            if (pressed != Button::NONE)
                release(hit_test(mouse_pos()) == pressed);
            break;
        }
        case QEvent::FocusIn: {
            const auto reason = dynamic_cast<QFocusEvent*>(event)->reason();
            focus_visible     = reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason;
            focused           = Button::NONE;
            set_focused(edge_button(reason == Qt::BacktabFocusReason));
            break;
        }
        case QEvent::FocusOut:
            set_focused(Button::NONE);
            focus_visible = false;
            break;
        case QEvent::KeyPress: {
            const auto* key_event = dynamic_cast<QKeyEvent*>(event);
            if (!is_activate_key(key_event->key()) || focused == Button::NONE)
                return false;
            if (!key_event->isAutoRepeat())
                press(focused);
            return true;
        }
        case QEvent::KeyRelease: {
            const auto* key_event = dynamic_cast<QKeyEvent*>(event);
            if (!is_activate_key(key_event->key()) || pressed == Button::NONE)
                return false;
            if (!key_event->isAutoRepeat())
                release(true);
            return true;
        }
        default:
            break;
        }
        return false;
    }

    // 绘制

    auto ButtonSurface(const QRectF& rect, const QColor& content, Button button,
        const drawable::details::DrawUnit auto& child) const {
        using namespace drawable;

        const auto& indication  = indications[static_cast<int>(button)];
        const auto& state_alpha = std::max( //
            Defaults::kHoverStateLayerOpacity * indication.hover,
            Defaults::kFocusStateLayerOpacity * indication.focus);
        const auto& radius      = rect.height() / 2;

        return Surface {
            {
              .size   = rect.size(),
              .origin = rect.topLeft(),
            },
            SimpleRect {
              .size   = rect.size(),
              .color  = with_alpha(content, state_alpha),
              .radius = radius,
            },
            SimpleRect {
              .size   = rect.size(),
              .color  = with_alpha(content, indication.press),
              .radius = radius,
            },
            child,
        };
    }

    auto paint_event() const -> void {
        using namespace drawable;

        const auto geometry       = compute(self.width());
        const auto action_visual  = centered(geometry.action, visual_size(Button::ACTION));
        const auto dismiss_visual = centered(geometry.dismiss, visual_size(Button::DISMISS));
        const auto icon_size      = measurements.icon_size.value;
        const auto text_size      = QSizeF {
            static_cast<qreal>(paragraph.width),
            static_cast<qreal>(paragraph.height()),
        };

        auto painter = QPainter { &self };
        DrawHere {
            painter,
            Surface {
              {
                .size   = geometry.surface.size(),
                .origin = geometry.surface.topLeft(),
              },
              SimpleRect {
                .size   = geometry.surface.size(),
                .color  = colors.color,
                .radius = measurements.container_shape.value,
              },
            },
            Surface {
              {
                .size   = text_size,
                .origin = geometry.text,
              },
              Custom {
                { .size = text_size },
                [&](const auto&, QPainter& p) {
                    p.setRenderHint(QPainter::TextAntialiasing);
                    p.setPen(colors.content_color);
                    paragraph.layout.draw(&p, QPointF { });
                },
              },
            },
            If {
              !action_label.isEmpty(),
              ButtonSurface(action_visual, colors.action_color, Button::ACTION,
                  Text {
                    .text  = action_label,
                    .font  = action_font,
                    .size  = action_visual.size(),
                    .color = colors.action_color,
                  }),
            },
            If {
              with_dismiss_action,
              ButtonSurface(dismiss_visual, colors.dismiss_action_content_color, Button::DISMISS,
                  Box {
                    {
                      .size  = dismiss_visual.size(),
                      .align = Qt::AlignCenter,
                    },
                    Custom {
                      { .size = { icon_size, icon_size } },
                      [&](const auto& state, QPainter& p) {
                          p.setRenderHint(QPainter::Antialiasing);
                          p.scale(state.size.width() / 24.0, state.size.height() / 24.0);
                          p.setPen(QPen {
                            colors.dismiss_action_content_color, 2.0, Qt::SolidLine, Qt::FlatCap });
                          p.drawLine(QPointF { 5.705, 5.705 }, QPointF { 18.295, 18.295 });
                          p.drawLine(QPointF { 18.295, 5.705 }, QPointF { 5.705, 18.295 });
                      },
                    },
                  }),
            },
        };
    }
};

Snackbar::Snackbar()
    : pimpl { std::in_place, *this } { }

Snackbar::~Snackbar() = default;

auto Snackbar::loadColorScheme(const ColorScheme& scheme) -> void {
    Defaults::mapColors(scheme, pimpl->colors);
    if (pimpl->elevation)
        pimpl->elevation->setShadowColor(scheme.shadow);
    update();
}

auto Snackbar::bindThemeManager(ThemeManager& manager) -> void {
    manager.appendHandler(
        this, [this](const ThemeManager& manager) { loadColorScheme(manager.colorScheme()); });
}

auto Snackbar::setMeasurements(const Measurements& measurements) -> void {
    pimpl->measurements = measurements;
    pimpl->relayout();
}

auto Snackbar::setColors(const Colors& colors) -> void {
    pimpl->colors = colors;
    update();
}

auto Snackbar::setText(const QString& text) -> void {
    if (std::exchange(pimpl->text, text) == text)
        return;
    pimpl->paragraph.set(pimpl->text, pimpl->supporting_font);
    pimpl->relayout();
}

auto Snackbar::text() const -> QString {
    return pimpl->text;
}

auto Snackbar::setActionLabel(const QString& label) -> void {
    if (std::exchange(pimpl->action_label, label) == label)
        return;
    pimpl->update_focus_policy();
    pimpl->relayout();
}

auto Snackbar::actionLabel() const -> QString {
    return pimpl->action_label;
}

auto Snackbar::setWithDismissAction(bool on) -> void {
    if (std::exchange(pimpl->with_dismiss_action, on) == on)
        return;
    pimpl->update_focus_policy();
    pimpl->relayout();
}

auto Snackbar::withDismissAction() const -> bool {
    return pimpl->with_dismiss_action;
}

auto Snackbar::setActionOnNewLine(bool on) -> void {
    if (std::exchange(pimpl->action_on_new_line, on) == on)
        return;
    pimpl->relayout();
}

auto Snackbar::actionOnNewLine() const -> bool {
    return pimpl->action_on_new_line;
}

auto Snackbar::sizeHint() const -> QSize {
    const auto width = pimpl->preferred_width();
    return QSize { width, pimpl->compute(width).height };
}

auto Snackbar::minimumSizeHint() const -> QSize {
    return QSize { pimpl->minimum_width(), pimpl->compute(pimpl->preferred_width()).height };
}

auto Snackbar::hasHeightForWidth() const -> bool {
    return true;
}

auto Snackbar::heightForWidth(int width) const -> int {
    return pimpl->compute(width).height;
}

auto Snackbar::event(QEvent* event) -> bool {
    return pimpl->handle_event(event) || QWidget::event(event);
}

auto Snackbar::focusNextPrevChild(bool next) -> bool {
    const auto from     = next ? Impl::Button::ACTION : Impl::Button::DISMISS;
    const auto to       = next ? Impl::Button::DISMISS : Impl::Button::ACTION;
    const auto can_move = next ? pimpl->with_dismiss_action : !pimpl->action_label.isEmpty();
    if (pimpl->focused == from && can_move) {
        pimpl->focus_visible = true;
        pimpl->set_focused(to);
        return true;
    }
    return QWidget::focusNextPrevChild(next);
}

auto Snackbar::paintEvent(QPaintEvent*) -> void {
    pimpl->paint_event();
}

}
