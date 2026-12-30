// UI-only executable: no controller, INI file, shared memory, or game DLL.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../src/WinUI/SettingsPage.h"
#include <cstdio>
#include <stdexcept>
#include <winrt/Microsoft.UI.Xaml.Media.h>

namespace
{
namespace controls = ui::controls;
namespace xaml = ui::xaml;
ui::SettingsPage* page = nullptr;
HWND owner = nullptr;
bool passed = false;
bool closed = false;

void Check(bool value, const char* description)
{
    if (!value) throw std::runtime_error(description);
}

template<typename T>
T Get(const wchar_t* name)
{
    return page->Root().FindName(name).as<T>();
}

void ExercisePage()
{
    Options value;
    Check(page->ReadOptions(value, false), "read initial numeric values");
    Check(value.fps == 144 && value.fov == 75.5f && value.combineHotkey == VK_F12, "initial values");
    Check(value.hideGrass && !value.displayPaimon, "initial toggles");
    auto nav = Get<controls::NavigationView>(L"Navigation");
    auto theme = Get<controls::ComboBox>(L"Theme");
    for (int i : {1, 2, 0})
    {
        theme.SelectedIndex(i);
        Check(static_cast<int>(page->CurrentTheme()) == i, "theme selection");
        Check(static_cast<int>(page->Root().RequestedTheme()) == i, "theme applied");
    }

    uint32_t rows = 0;
    uint32_t index = 0;
    for (auto name : {L"General", L"Display", L"Interaction", L"Rewards", L"Runtime"})
    {
        nav.SelectedItem(nav.MenuItems().GetAt(index++));
        auto panel = Get<controls::StackPanel>(name);
        Check(panel.Visibility() == xaml::Visibility::Visible, "navigation");
        for (auto child : panel.Children())
        {
            if (auto grid = child.try_as<controls::Grid>())
            {
                auto toggle = grid.FindName(L"Toggle").try_as<controls::ToggleSwitch>();
                if (!toggle) continue;
                ++rows;
                toggle.IsOn(!toggle.IsOn());
            }
        }
    }
    Check(rows == 24, "additional toggle count");
    Get<controls::ComboBox>(L"Hotkey").SelectedIndex(1);
    Check(page->ReadOptions(value, false) && !value.hideGrass && value.displayPaimon &&
        !value.resinOriginalAllowed && value.debug && value.combineHotkey == VK_F1, "toggle round trip");

    auto fps = Get<controls::NumberBox>(L"Fps");
    auto fov = Get<controls::NumberBox>(L"Fov");
    fps.Value(60.5);
    Check(!page->ReadOptions(value, true) && Get<controls::InfoBar>(L"Validation").IsOpen(), "reject decimal FPS");
    Check(Get<controls::StackPanel>(L"General").Visibility() == xaml::Visibility::Visible, "navigate to error");
    fps.Text(L"");
    Check(!page->ReadOptions(value, false), "reject empty FPS");
    fps.Value(30);
    Check(page->ReadOptions(value, false) && value.fps == 30, "minimum FPS");
    fps.Value(1000);
    fov.Value(30);
    Check(!page->ReadOptions(value, false), "reject FOV 30");
    fov.Value(178);
    Check(page->ReadOptions(value, false) && value.fps == 1000 && value.fov == 178, "upper limits");
    Get<controls::ToggleSwitch>(L"EnableFov").IsOn(false);
    Get<controls::ToggleSwitch>(L"EnableFps").IsOn(false);
    Check(!fps.IsEnabled() && !fov.IsEnabled(), "disabled input");
    page->SetButtons(false, true, false);
    Check(!Get<controls::Button>(L"Start").IsEnabled() && Get<controls::Button>(L"Apply").IsEnabled()
        && !Get<controls::Button>(L"Unload").IsEnabled(), "button states");
    page->SetStatus(L"更新了状态", L"状态", false);
    Check(Get<controls::TextBlock>(L"Details").Text() == L"更新了状态", "status update");
}
}

int wmain()
{
    ui::WindowSettings test{};
    test.initial.fps = 144;
    test.initial.fov = 75.5f;
    test.initial.combineHotkey = VK_F12;
    test.initial.hideGrass = true;
    test.promptForPath = true;
    test.ready = [](ui::SettingsView& view, const Options& initial) {
        Check(initial.fps == 144 && initial.fov == 75.5f, "startup values before first layout");
        page = &static_cast<ui::SettingsPage&>(view);
        page->SetButtons(false, false, false);
        page->SetStatus(L"界面测试", L"未连接", false);
    };
    test.browse = [](HWND window) { owner = window; };
    test.start = test.unload = test.apply = [](HWND) {};
    test.refresh = [] {
        if (!owner) return;
        try { ExercisePage(); passed = true; }
        catch (const winrt::hresult_error& e) { fprintf(stderr, "Test HRESULT %08X %s\n", unsigned(e.code()), winrt::to_string(e.message()).c_str()); }
        catch (const std::exception& e) { fprintf(stderr, "FAILED: %s\n", e.what()); }
        PostMessageW(owner, WM_CLOSE, 0, 0);
    };
    test.closing = [](const Options* result, ui::Theme theme) {
        closed = result && !result->fpsEnabled && !result->fovEnabled && result->fps == 1000
            && result->fov == 178 && theme == ui::Theme::System;
    };
    std::wstring error;
    int result = ui::Run(test, error);
    if (!error.empty()) fprintf(stderr, "WinUI startup failed: %s\n", winrt::to_string(error).c_str());
    if (result || !passed || !closed)
    {
        fprintf(stderr, "WinUI result=%d, tested=%d, closed=%d\n", result, passed, closed);
        return 1;
    }
    puts("PASS: WinUI 3 layout, 5 pages, 3 themes, 26 toggles, hotkey, numeric input, buttons, status and close.");
    return 0;
}
