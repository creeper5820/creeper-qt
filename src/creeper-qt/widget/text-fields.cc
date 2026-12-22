#include "text-fields.hh"

#include "creeper-qt/details/drawable/core.hh"
#include "creeper-qt/details/drawable/layout/box.hh"
#include "creeper-qt/details/drawable/layout/surface.hh"
#include "creeper-qt/details/drawable/logic/if.hh"
#include "creeper-qt/details/drawable/shape/custom.hh"
#include "creeper-qt/details/drawable/shape/icon.hh"
#include "creeper-qt/details/drawable/shape/rect.hh"
#include "creeper-qt/utility/animation/animatable.hh"
#include "creeper-qt/utility/animation/state/pid.hh"
#include "creeper-qt/utility/animation/transition.hh"

#include <qpainter.h>
#include <qpainterpath.h>

using namespace creeper;

struct BasicTextField::Impl {
public:
    struct ScaledText {
        QString text;
        QFont font;
        QSizeF size;
        QColor color = Qt::black;
        QTextOption text_option;
        qreal scale = 1.;

        friend auto dsl_invoke(
            drawable::details::draw_t, const ScaledText& self, QPainter& painter) {
            painter.save();
            {
                painter.setRenderHint(QPainter::TextAntialiasing);
                painter.scale(self.scale, self.scale);
                painter.setBrush(Qt::NoBrush);
                painter.setPen(self.color);
                painter.setFont(self.font);

                const auto scaled_rect = QRectF {
                    0,
                    0,
                    self.size.width() / self.scale,
                    self.size.height() / self.scale,
                };
                painter.drawText(scaled_rect, self.text, self.text_option);
            }
            painter.restore();
        }

        friend auto dsl_invoke(drawable::details::size_t, const ScaledText& self) -> QSizeF {
            return self.size;
        }
    };
    explicit Impl(BasicTextField& self) noexcept
        : self { self }
        , animatable { self } {

        {
            auto state = std::make_shared<PidState<double>>();

            state->config.kp      = 20.0;
            state->config.ki      = 00.0;
            state->config.kd      = 00.0;
            state->config.epsilon = 1e-2;

            label_position = make_transition(animatable, std::move(state));
        }

        self.setAlignment(Qt::AlignVCenter);
        setMeasurements(Measurements { });
    }

    /// @note https://m3.material.io/components/text-fields/specs
    auto loadColorScheme(const ColorScheme& scheme) -> void {

        color_specs.enabled.container        = scheme.surface_container_highest;
        color_specs.enabled.label_text       = scheme.on_surface_variant;
        color_specs.enabled.leading_icon     = scheme.on_surface_variant;
        color_specs.enabled.trailing_icon    = scheme.on_surface_variant;
        color_specs.enabled.active_indicator = scheme.on_surface_variant;
        color_specs.enabled.supporting_text  = scheme.on_surface_variant;
        color_specs.enabled.input_text       = scheme.on_surface;
        color_specs.enabled.caret            = scheme.primary;
        color_specs.enabled.outline          = scheme.outline;

        color_specs.disabled.container = scheme.on_surface;
        color_specs.disabled.container.setAlphaF(0.04);
        color_specs.disabled.label_text = scheme.on_surface;
        color_specs.disabled.label_text.setAlphaF(0.38);
        color_specs.disabled.leading_icon = scheme.on_surface;
        color_specs.disabled.leading_icon.setAlphaF(0.38);
        color_specs.disabled.trailing_icon = scheme.on_surface;
        color_specs.disabled.trailing_icon.setAlphaF(0.38);
        color_specs.disabled.supporting_text = scheme.on_surface;
        color_specs.disabled.supporting_text.setAlphaF(0.38);
        color_specs.disabled.input_text = scheme.on_surface;
        color_specs.disabled.input_text.setAlphaF(0.38);
        color_specs.disabled.active_indicator = scheme.on_surface;
        color_specs.disabled.active_indicator.setAlphaF(0.38);
        color_specs.disabled.outline = scheme.outline;
        color_specs.disabled.outline.setAlphaF(0.38);

        color_specs.focused.container        = scheme.surface_container_highest;
        color_specs.focused.label_text       = scheme.primary;
        color_specs.focused.leading_icon     = scheme.on_surface_variant;
        color_specs.focused.trailing_icon    = scheme.on_surface_variant;
        color_specs.focused.input_text       = scheme.on_surface;
        color_specs.focused.supporting_text  = scheme.on_surface_variant;
        color_specs.focused.active_indicator = scheme.primary;
        color_specs.focused.outline          = scheme.primary;

        color_specs.error.container        = scheme.surface_container_highest;
        color_specs.error.active_indicator = scheme.error;
        color_specs.error.label_text       = scheme.error;
        color_specs.error.input_text       = scheme.on_surface;
        color_specs.error.supporting_text  = scheme.error;
        color_specs.error.leading_icon     = scheme.on_surface_variant;
        color_specs.error.trailing_icon    = scheme.error;
        color_specs.error.caret            = scheme.error;
        color_specs.error.outline          = scheme.error;

        color_specs.state_layer = scheme.on_surface;
        color_specs.state_layer.setAlphaF(0.08);
        color_specs.selection_container = scheme.primary;
        color_specs.selection_container.setAlphaF(0.38);

        const auto& color = get_color_tokens();
        sync_basic_text_style(              //
            color.input_text,               //
            Qt::transparent,                //
            color.input_text,               //
            color_specs.selection_container //
        );
    }

    auto bindThemeManager(ThemeManager& manager) -> void {
        manager.appendHandler(&self, [this](const ThemeManager& manager) { //
            loadColorScheme(manager.colorScheme());
        });
    }

    auto setLabelText(const QString& text) -> void {
        label_text = text;
    }

    auto setLeadingIcon(const QString& code, const QString& font) -> void {
        leading_icon_code = code;
        leading_font_name = font;

        is_update_component_status = false;
        use_leading_icon           = true;
    }

    auto setMeasurements(const Measurements& measurements) noexcept -> void {
        this->measurements = measurements;
        self.setFixedHeight(measurements.container_height + measurements.standard_font_height);

        is_update_component_status = false;
    }

    auto paint_filled(QPaintEvent*) -> void {
        using namespace drawable;

        const auto& measurements = this->measurements;
        const auto& color_tokens = get_color_tokens();

        constexpr auto kContainerRadius = 5.0;

        update_component_status(FieldType::FILLED);

        const auto container_width  = static_cast<qreal>(self.width());
        const auto container_height = static_cast<qreal>(measurements.container_height);
        const auto container_size   = QSizeF { container_width, container_height };

        const auto active_indicator_size   = QSizeF { container_width, filled_line_width() };
        const auto active_indicator_origin = QPointF {
            0,
            container_height - active_indicator_size.height(),
        };

        /// Leading Icon
        const auto leading_box_size = QSizeF {
            static_cast<qreal>(measurements.icon_rect_size),
            container_height,
        };
        auto leading_font = QFont { leading_font_name };
        leading_font.setPointSizeF(std::min(leading_box_size.width(), leading_box_size.height()));

        /// Label Text
        const auto position   = self.text().isEmpty() ? *label_position : 1.;
        const auto text_scale = animate::interpolate(1., 0.75, position);

        auto text_option = QTextOption { };
        text_option.setWrapMode(QTextOption::NoWrap);
        text_option.setAlignment(Qt::AlignLeading | Qt::AlignVCenter);

        const auto margins     = self.textMargins();
        const auto label_width = container_width - margins.left() - margins.right();

        const auto center_label_y = (container_height - measurements.label_rect_size) / 2.0;
        const auto top_label_y    = static_cast<qreal>(measurements.col_padding);

        const auto label_begin_origin =
            QPointF { static_cast<qreal>(margins.left()), center_label_y };
        const auto label_final_origin = QPointF { static_cast<qreal>(margins.left()), top_label_y };
        const auto label_begin_size =
            QSizeF { label_width, static_cast<qreal>(measurements.label_rect_size) };
        const auto label_final_size =
            QSizeF { text_scale * label_width, static_cast<qreal>(measurements.label_rect_size) };

        const auto label_origin =
            animate::interpolate(label_begin_origin, label_final_origin, position);
        const auto label_size = animate::interpolate(label_begin_size, label_final_size, position);

        auto painter = QPainter { &self };
        DrawHere {
            painter,
            Box {
              {
                .size  = self.size(),
                .align = Qt::AlignCenter,
              },
              Surface {
                { .size = container_size },
                Rect {
                  .size  = container_size,
                  .color = color_tokens.container,

                  .radius_tl = kContainerRadius,
                  .radius_tr = kContainerRadius,
                },
                Surface {
                  {
                    .size   = active_indicator_size,
                    .origin = active_indicator_origin,
                  },
                  Rect {
                    .size  = active_indicator_size,
                    .color = color_tokens.active_indicator,
                  },
                },
                If {
                  use_leading_icon,
                  Surface {
                    {
                      .size   = leading_box_size,
                      .origin = { 1. * measurements.row_padding_with_icons, 0 },
                    },
                    Icon {
                      .text  = leading_icon_code,
                      .font  = leading_font,
                      .size  = leading_box_size,
                      .color = color_tokens.leading_icon,
                    },
                  },
                },
                Surface {
                  {
                    .size   = label_size,
                    .origin = label_origin,
                  },
                  ScaledText {
                    .text        = label_text,
                    .font        = standard_text_font,
                    .size        = label_size,
                    .color       = color_tokens.label_text,
                    .text_option = text_option,
                    .scale       = text_scale,
                  },
                },
                If {
                  is_hovered,
                  Rect {
                    .size  = container_size,
                    .color = color_specs.state_layer,

                    .radius_tl = kContainerRadius,
                    .radius_tr = kContainerRadius,
                  },
                },
              },
            },
        };
    }

    auto paint_outlined(QPaintEvent*) -> void {
        using namespace drawable;

        const auto& measurements = this->measurements;
        const auto& color_tokens = get_color_tokens();

        constexpr auto kContainerRadius = 5.0;

        update_component_status(FieldType::OUTLINED);

        const auto container_height = static_cast<qreal>(measurements.container_height);

        const auto input_leading_padding =
            static_cast<qreal>(use_leading_icon ? measurements.row_padding_with_icons
                        + measurements.icon_rect_size + measurements.padding_icons_text
                                                : measurements.row_padding_without_icons);
        const auto input_vertical_padding =
            0.5 * (measurements.container_height - measurements.icon_rect_size);

        /// Container
        const auto container_size = QSizeF { static_cast<qreal>(self.width()), container_height };
        const auto container_thickness = is_focused ? 2. : is_hovered ? 1.5 : 1.;

        /// Leading Icon
        const auto leading_box_size = QSizeF {
            static_cast<qreal>(measurements.icon_rect_size),
            container_height,
        };
        auto leading_font = QFont { leading_font_name };
        leading_font.setPointSizeF(std::min(leading_box_size.width(), leading_box_size.height()));

        /// Label Text
        const auto position   = self.text().isEmpty() ? *label_position : 1.;
        const auto text_scale = animate::interpolate(1., 0.75, position);

        auto text_option = QTextOption { };
        text_option.setWrapMode(QTextOption::NoWrap);
        text_option.setAlignment(Qt::AlignCenter);

        const auto text_width = measure_text(standard_text_font, label_text, text_option);

        auto label_origin = QPointF { };
        auto label_size   = QSizeF { };
        {
            const auto begin_y = input_vertical_padding;
            const auto final_y = -0.5 * measurements.standard_font_height;

            const auto top_padding =
                static_cast<qreal>(use_leading_icon ? measurements.row_padding_with_icons
                                                    : measurements.row_padding_without_icons);
            const auto begin_origin = QPointF { input_leading_padding, begin_y };
            const auto final_origin = QPointF { top_padding, final_y };

            const auto begin_size =
                QSizeF { text_width, static_cast<qreal>(measurements.icon_rect_size) };
            const auto final_size = QSizeF {
                text_scale * text_width,
                static_cast<qreal>(measurements.standard_font_height),
            };

            label_origin = animate::interpolate(begin_origin, final_origin, position);
            label_size   = animate::interpolate(begin_size, final_size, position);
        }
        const auto label_background_size = QSizeF {
            label_size.width() + 2 * measurements.row_padding_populated_label_text,
            label_size.height(),
        };

        auto painter = QPainter { &self };
        DrawHere {
            painter,
            Box {
              {
                .size  = self.size(),
                .align = Qt::AlignCenter,
              },
              Surface {
                { .size = container_size },
                Custom {
                  { .size = container_size },
                  [&](const auto& state, QPainter& p) {
                      if (!label_text.isEmpty()) {
                          auto clip = QPainterPath { };
                          clip.addRect(QRectF { QPointF { }, state.size }.adjusted(-2, -2, 2, 2));
                          auto hole = QPainterPath { };
                          hole.addRect(QRectF { label_origin, label_background_size });
                          p.setClipPath(clip.subtracted(hole), Qt::IntersectClip);
                      }
                      DrawHere {
                          p,
                          SimpleRect {
                            .size = state.size,

                            .outline_color = color_tokens.outline,
                            .outline_width = container_thickness,

                            .radius = kContainerRadius,
                          },
                      };
                  },
                },
                Surface {
                  {
                    .size   = label_background_size,
                    .origin = label_origin,
                  },
                  ScaledText {
                    .text        = label_text,
                    .font        = standard_text_font,
                    .size        = label_background_size,
                    .color       = color_tokens.label_text,
                    .text_option = text_option,
                    .scale       = text_scale,
                  },
                },
                If {
                  use_leading_icon,
                  Surface {
                    {
                      .size   = leading_box_size,
                      .origin = { 1. * measurements.row_padding_with_icons, 0 },
                    },
                    Icon {
                      .text  = leading_icon_code,
                      .font  = leading_font,
                      .size  = leading_box_size,
                      .color = color_tokens.leading_icon,
                    },
                  },
                },
              },
            },
        };
    }

    auto enter_event(qt::EnterEvent*) -> void {
        is_hovered = true;
        self.update();
    }

    auto leave_event(QEvent*) -> void {
        is_hovered = false;
        self.update();
    }

    auto focus_in(QFocusEvent*) -> void {
        is_focused = true;
        update_label_position();
    }

    auto focus_out(QFocusEvent*) -> void {
        is_focused = false;
        update_label_position();
    }

private:
    enum class FieldType { FILLED, OUTLINED };

    auto update_component_status(FieldType type) -> void {
        if (is_update_component_status) return;

        const auto padding_with_icon = measurements.row_padding_with_icons
            + measurements.icon_rect_size + measurements.padding_icons_text;
        const auto padding_without_icon = measurements.row_padding_without_icons;

        const auto left_padding = use_leading_icon ? padding_with_icon : padding_without_icon;
        const auto tail_padding = use_trailing_icon ? padding_with_icon : padding_without_icon;

        switch (type) {
        case FieldType::FILLED: {
            const auto top_padding = measurements.col_padding + measurements.label_rect_size;
            const auto bot_padding = measurements.col_padding;
            self.setTextMargins(left_padding, top_padding, tail_padding, bot_padding);
            break;
        }
        case FieldType::OUTLINED: {
            const auto input_padding =
                0.5 * (measurements.container_height - measurements.input_rect_size);
            self.setTextMargins(left_padding, input_padding, tail_padding, input_padding);
            break;
        }
        }

        auto font = self.font();
        font.setPixelSize(measurements.standard_font_height);
        self.setFont(font);

        standard_text_font = self.font();
        standard_text_font.setPixelSize(measurements.standard_font_height);

        leading_icon_font = QFont { leading_font_name };
        leading_icon_font.setPointSizeF(
            0.5 * (measurements.standard_font_height + measurements.icon_rect_size));

        is_update_component_status = true;
    }

    auto update_label_position() -> void {
        label_position->transition_to(is_focused ? 1.0 : 0.0);
    }

    auto sync_basic_text_style(const QColor& text, const QColor& background,
        const QColor& selection_text, const QColor& selection_background) -> void {

        constexpr auto to_rgba = [](const QColor& color) {
            return QStringLiteral("rgba(%1, %2, %3, %4)")
                .arg(color.red())
                .arg(color.green())
                .arg(color.blue())
                .arg(color.alpha());
        };

        constexpr auto kQLineEditStyle = R"(
            QLineEdit {
                border: none;
                color: %1;
                background-color: %2;
                selection-color: %3;
                selection-background-color: %4;
            }
        )";

        const auto qss = QString { kQLineEditStyle };
        self.setStyleSheet(qss.arg(to_rgba(text))
                .arg(to_rgba(background))
                .arg(to_rgba(selection_text))
                .arg(to_rgba(selection_background)));
    }

    auto get_color_tokens() const -> ColorSpecs::Tokens const& {
        return is_disable ? color_specs.disabled
            : is_error    ? color_specs.error
            : is_focused  ? color_specs.focused
                          : color_specs.enabled;
    }

    auto filled_line_width() const -> double {
        constexpr auto normal_width = 1;
        constexpr auto active_width = 3;
        return (is_focused && !is_disable) ? active_width : normal_width;
    }

    constexpr auto measure_text(const QFont& font, const QString& text, const QTextOption& options)
        -> double {
        const auto fm   = QFontMetricsF(font);
        const auto size = fm.size(Qt::TextSingleLine, text);
        return size.width();
    }

private:
    Measurements measurements;
    ColorSpecs color_specs;

    bool is_disable                 = false;
    bool is_hovered                 = false;
    bool is_focused                 = false;
    bool is_error                   = false;
    bool is_update_component_status = false;

    QString label_text;
    QString hint_text;
    QString supporting_text;

    bool use_leading_icon  = false;
    bool use_trailing_icon = false;

    QIcon leading_icon;
    QString leading_icon_code;
    QString leading_font_name;

    QIcon trailing_icon;
    QString trailing_code;
    QString trailing_font;

    // State Cache
    QFont leading_icon_font  = { };
    QFont standard_text_font = { };

    Animatable animatable;
    std::unique_ptr<TransitionValue<PidState<double>>> label_position;

    BasicTextField& self;
};

BasicTextField::BasicTextField()
    : pimpl { std::in_place, *this } { }

BasicTextField::~BasicTextField() = default;

auto BasicTextField::loadColorScheme(const ColorScheme& scheme) -> void {
    pimpl->loadColorScheme(scheme);
}

auto BasicTextField::bindThemeManager(ThemeManager& manager) -> void {
    pimpl->bindThemeManager(manager);
}

auto BasicTextField::setLabelText(const QString& text) -> void {
    pimpl->setLabelText(text);
}

auto BasicTextField::setHintText(const QString& text) -> void { }

auto BasicTextField::setSupportingText(const QString& text) -> void { }

auto BasicTextField::setLeadingIcon(const QIcon& text) -> void { }

auto BasicTextField::setLeadingIcon(const QString& code, const QString& font) -> void {
    pimpl->setLeadingIcon(code, font);
}

auto BasicTextField::setTrailingIcon(const QIcon& text) -> void { }

auto BasicTextField::setTrailingIcon(const QString& code, const QString& font) -> void { }

auto BasicTextField::setMeasurements(const Measurements& measurements) noexcept -> void {
    pimpl->setMeasurements(measurements);
}

auto BasicTextField::resizeEvent(QResizeEvent* event) -> void {
    //
    QLineEdit::resizeEvent(event);
}

auto BasicTextField::enterEvent(qt::EnterEvent* event) -> void {
    pimpl->enter_event(event);
    QLineEdit::enterEvent(event);
}

auto BasicTextField::leaveEvent(QEvent* event) -> void {
    pimpl->leave_event(event);
    QLineEdit::leaveEvent(event);
}

auto BasicTextField::focusInEvent(QFocusEvent* event) -> void {
    pimpl->focus_in(event);
    QLineEdit::focusInEvent(event);
}

auto BasicTextField::focusOutEvent(QFocusEvent* event) -> void {
    pimpl->focus_out(event);
    QLineEdit::focusOutEvent(event);
}

auto BasicTextField::mousePressEvent(QMouseEvent* event) -> void {
    QLineEdit::mousePressEvent(event);
    Q_EMIT pressed();
}

auto FilledTextField::paintEvent(QPaintEvent* event) -> void {
    pimpl->paint_filled(event);
    QLineEdit::paintEvent(event);
}

auto OutlinedTextField::paintEvent(QPaintEvent* event) -> void {
    pimpl->paint_outlined(event);
    QLineEdit::paintEvent(event);
}
