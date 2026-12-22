#pragma once

#include "creeper-qt/details/api/helper/signal-injection.hh" // IWYU pragma: keep
#include "creeper-qt/details/api/helper/string.hh"           // IWYU pragma: keep
#include "creeper-qt/details/api/pro/disabled.hh"            // IWYU pragma: keep
#include "creeper-qt/details/api/pro/text.hh"                // IWYU pragma: keep
#include "creeper-qt/details/api/pro/water-color.hh"         // IWYU pragma: keep
#include "creeper-qt/details/api/scope/common.hh"            // IWYU pragma: keep
#include "creeper-qt/details/api/scope/theme.hh"             // IWYU pragma: keep
#include "creeper-qt/details/api/scope/widget.hh"            // IWYU pragma: keep
#include "creeper-qt/details/dsl/core.hh"
#include "creeper-qt/details/wrapper/indirect.hh"
#include "creeper-qt/utility/qt_wrapper/enter-event.hh"
#include "creeper-qt/utility/theme/theme.hh"

#include <utility>

namespace creeper {

class DropdownMenuItem : public QWidget, public DSL {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DropdownMenuItem)

public:
    DropdownMenuItem();
    ~DropdownMenuItem() override;

    struct ColorSpace {
        struct Tokens {
            QColor label_text;
            QColor leading_icon;
            QColor trailing_icon;
        };

        Tokens enabled;
        Tokens disabled;

        QColor hover_state_layer;
        QColor pressed_state_layer;
    };

    struct Measurements {
        int height             = 48;
        int horizontal_padding = 12;
        int icon_size          = 24;
        int icon_text_spacing  = 12;
        int label_font_size    = 14;

        friend auto dsl_invoke(DropdownMenuItem& self, const Measurements& measurements) -> void {
            self.setMeasurements(measurements);
        }
    };

    explicit DropdownMenuItem(auto&&... props)
        : DropdownMenuItem { } {
        construct_with(std::forward<decltype(props)>(props)...);
    }

    auto loadColorScheme(const ColorScheme&) -> void;

    auto bindThemeManager(ThemeManager&) -> void;

    auto setMeasurements(const Measurements&) noexcept -> void;

    auto setText(const QString&) -> void;

    auto setLeadingIcon(const QString& code, const QString& font) -> void;

    auto setTrailingIcon(const QString& code, const QString& font) -> void;

    auto setTrailingText(const QString&) -> void;

    auto setDisabled(bool) -> void;

    auto setWaterColor(const QColor&) -> void;

    auto setWaterRippleStatus(bool) -> void;

Q_SIGNALS:
    auto clicked() -> void;

public:
    auto sizeHint() const -> QSize override;

protected:
    auto enterEvent(qt::EnterEvent*) -> void override;
    auto leaveEvent(QEvent*) -> void override;

    auto mousePressEvent(QMouseEvent*) -> void override;
    auto mouseReleaseEvent(QMouseEvent*) -> void override;

    auto paintEvent(QPaintEvent*) -> void override;
    auto resizeEvent(QResizeEvent*) -> void override;

private:
    struct Impl;
    Indirect<Impl> pimpl;
};

namespace dropdown_menu_item::pro {
    using TrailingText =
        api::helper::String<[](auto& self, const auto& string) { self.setTrailingText(string); }>;
    template <typename F>
    using OnClicked = api::helper::SignalInjection<F, &DropdownMenuItem::clicked>;

    struct LeadingIcon {
        QString code;
        QString font;
        explicit LeadingIcon(QString code, QString font)
            : code { std::move(code) }
            , font { std::move(font) } { }
        friend auto dsl_invoke(DropdownMenuItem& self, const LeadingIcon& prop) -> void {
            self.setLeadingIcon(prop.code, prop.font);
        }
    };
    struct TrailingIcon {
        QString code;
        QString font;
        explicit TrailingIcon(QString code, QString font)
            : code { std::move(code) }
            , font { std::move(font) } { }
        friend auto dsl_invoke(DropdownMenuItem& self, const TrailingIcon& prop) -> void {
            self.setTrailingIcon(prop.code, prop.font);
        }
    };

    using api::pro::Disabled;
    using api::pro::Text;
    using api::pro::WaterColor;

    using namespace api::scope::common;
    using namespace api::scope::theme;
    using namespace api::scope::widget;
}

}
