#pragma once

#include "../Options.h"
#include <Windows.h>
#include <string>
#include <string_view>

namespace ui
{
enum class Theme { System, Light, Dark };

// The controller only exchanges values with the view on the UI thread.
// No WinRT types, control handles or XAML names cross this boundary.
struct SettingsView
{
    virtual bool ReadOptions(Options& value, bool showErrors) = 0;
    virtual void SetPath(std::wstring_view path) = 0;
    virtual void SetButtons(bool canStart, bool canApply, bool canUnload) = 0;
    virtual void SetStatus(std::wstring_view details, std::wstring_view summary, bool error) = 0;

protected:
    ~SettingsView() = default;
};

struct WindowSettings
{
    Options initial;
    std::wstring path;
    Theme theme = Theme::System;
    bool promptForPath = false;
    void (*ready)(SettingsView&, const Options&);
    void (*browse)(HWND);
    void (*start)(HWND);
    void (*apply)(HWND);
    void (*unload)(HWND);
    void (*refresh)();
    void (*closing)(const Options*, Theme);
};

int Run(const WindowSettings& settings, std::wstring& error);
}
