#pragma once

#include "SettingsWindow.h"
// The Windows SDK macro collides with the WinRT animation method.
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <array>
#include <vector>

namespace ui
{
namespace xaml = winrt::Microsoft::UI::Xaml;
namespace controls = xaml::Controls;

class SettingsPage final : public SettingsView
{
public:
    explicit SettingsPage(const WindowSettings& settings);
    xaml::FrameworkElement Root() const { return root; }
    Theme CurrentTheme() const;

    bool ReadOptions(Options& value, bool showErrors) override;
    void SetPath(std::wstring_view path) override;
    void SetButtons(bool canStart, bool canApply, bool canUnload) override;
    void SetStatus(std::wstring_view details, std::wstring_view summary, bool error) override;

private:
    struct Binding
    {
        bool Options::*member;
        controls::ToggleSwitch toggle;
    };

    void SelectPage(uint32_t index);
    void SyncInputs();
    bool Invalid(const controls::NumberBox& field, const wchar_t* message, bool showErrors);

    xaml::FrameworkElement root;
    controls::NavigationView navigation;
    std::array<controls::StackPanel, 5> pages;
    controls::NumberBox fps, fov;
    controls::ComboBox hotkey, theme;
    controls::InfoBar validation;
    std::vector<Binding> switches;
    std::wstring lastStatus;
};
}
