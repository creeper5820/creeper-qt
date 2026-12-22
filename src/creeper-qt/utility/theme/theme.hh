#pragma once

#include "creeper-qt/details/wrapper/indirect.hh"
#include "creeper-qt/utility/theme/color-scheme.hh"

#include <qwidget.h>

namespace creeper {

struct ThemePack {
    ColorScheme light, dark;
    auto colorScheme(this auto&& self, ColorMode mode) noexcept {
        return (mode == ColorMode::LIGHT) ? self.light : self.dark;
    }
};

class ThemeManager {
public:
    ThemeManager();
    explicit ThemeManager(const ThemePack& pack, ColorMode mode = ColorMode::LIGHT);
    ~ThemeManager();

    ThemeManager(const ThemeManager&)            = delete;
    ThemeManager(ThemeManager&&)                 = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;
    ThemeManager& operator=(ThemeManager&&)      = delete;

    void applyTheme() const;

    using Handler = std::function<void(const ThemeManager&)>;

    /// Registers a theme change callback for the specified widget.
    ///
    /// When ThemeManager::applyTheme() is called, the registered handler will be executed.
    ///
    /// Args:
    ///   key: Pointer to the widget. Serves as the key in the handler map.
    ///   handler: The callback function to register.
    ///
    /// Note:
    ///   When the widget is destroyed, ThemeManager::removeHandler() will be called automatically
    ///   to remove the associated handler.
    void appendHandler(const QObject* key, const Handler& handler);

    auto appendHandler(color_scheme_setter_trait auto& widget) {
        appendHandler(&widget, widget);
    }
    auto appendHandler(const QObject* key, color_scheme_setter_trait auto& widget) {
        const auto handler = [&widget](const ThemeManager& manager) {
            const auto color_mode = manager.colorMode();
            const auto theme_pack = manager.themePack();
            widget.loadColorScheme(theme_pack.colorScheme(color_mode));
        };
        appendHandler(key, std::move(handler));
    }

    auto appendBeginCallback(const Handler&) noexcept -> void;
    auto appendFinalCallback(const Handler&) noexcept -> void;

    void removeHandler(const QObject* key);

    void setThemePack(const ThemePack& pack);
    void setColorMode(const ColorMode& mode);
    void toggleColorMode();

    ThemePack themePack() const;
    ColorMode colorMode() const;

    ColorScheme colorScheme() const;

private:
    struct Impl;
    Indirect<Impl> pimpl;
};

}
