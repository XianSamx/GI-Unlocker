#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "SettingsPage.h"
#include "Resources.h"

#include <MddBootstrap.h>
#include <microsoft.ui.xaml.window.h>
#include <winrt/Windows.Globalization.NumberFormatting.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Composition.SystemBackdrops.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <algorithm>
#include <cmath>
#include <memory>

namespace ui
{
namespace windowing = winrt::Microsoft::UI::Windowing;
namespace markup = xaml::Markup;
using namespace std::chrono_literals;

namespace
{
winrt::hstring MarkupResource(int id)
{
    auto module = GetModuleHandleW(nullptr);
    auto resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
    winrt::check_pointer(resource);
    auto data = LoadResource(module, resource);
    winrt::check_pointer(data);
    auto bytes = static_cast<const char*>(LockResource(data));
    winrt::check_pointer(bytes);
    return winrt::to_hstring(std::string_view(bytes, SizeofResource(module, resource)));
}

template<typename T>
T Find(const xaml::FrameworkElement& parent, const wchar_t* name)
{
    auto element = parent.FindName(name).try_as<T>();
    if (!element)
        throw winrt::hresult_error(E_FAIL, winrt::hstring(L"找不到界面控件 ") + name);
    return element;
}

// Read the current edit text, including uncommitted edits and the user's decimal separator.
// With validation disabled, NumberBox.Value alone can still hold the previous valid value.
double ReadNumber(const controls::NumberBox& box)
{
    using winrt::Windows::Globalization::NumberFormatting::INumberParser;
    auto value = box.NumberFormatter().as<INumberParser>().ParseDouble(box.Text());
    return value ? value.Value() : NAN;
}
}

SettingsPage::SettingsPage(const WindowSettings& settings)
    : root(markup::XamlReader::Load(MarkupResource(IDR_SETTINGS_XAML)).as<xaml::FrameworkElement>()),
      navigation(Find<controls::NavigationView>(root, L"Navigation")),
      pages{ Find<controls::StackPanel>(root, L"General"), Find<controls::StackPanel>(root, L"Display"),
             Find<controls::StackPanel>(root, L"Interaction"), Find<controls::StackPanel>(root, L"Rewards"),
             Find<controls::StackPanel>(root, L"Runtime") },
      fps(Find<controls::NumberBox>(root, L"Fps")), fov(Find<controls::NumberBox>(root, L"Fov")),
      hotkey(Find<controls::ComboBox>(root, L"Hotkey")), theme(Find<controls::ComboBox>(root, L"Theme")),
      validation(Find<controls::InfoBar>(root, L"Validation"))
{
    auto& initial = settings.initial;
    SetPath(settings.path);
    fps.Value(initial.fps);
    fov.Value(initial.fov);
    hotkey.Items().Append(winrt::box_value(L"无"));
    for (int i = 1; i <= 12; ++i)
        hotkey.Items().Append(winrt::box_value(L"F" + winrt::to_hstring(i)));
    hotkey.SelectedIndex(initial.combineHotkey >= VK_F1 && initial.combineHotkey <= VK_F12
        ? initial.combineHotkey - VK_F1 + 1 : 0);

    auto setTheme = [this] {
        switch (CurrentTheme())
        {
        case Theme::Light: root.RequestedTheme(xaml::ElementTheme::Light); break;
        case Theme::Dark: root.RequestedTheme(xaml::ElementTheme::Dark); break;
        default: root.RequestedTheme(xaml::ElementTheme::Default);
        }
    };
    theme.SelectedIndex(static_cast<int>(settings.theme));
    setTheme();
    theme.SelectionChanged([setTheme](auto&&, auto&&) { setTheme(); });

    // Each toggle has a single binding used both to initialize it and to read it back.
    auto bind = [&](const controls::ToggleSwitch& toggle, bool Options::*member) {
        toggle.IsOn(initial.*member);
        switches.push_back({member, toggle});
    };
    auto enableFps = Find<controls::ToggleSwitch>(root, L"EnableFps");
    auto enableFov = Find<controls::ToggleSwitch>(root, L"EnableFov");
    bind(enableFps, &Options::fpsEnabled);
    bind(enableFov, &Options::fovEnabled);
    for (const auto& toggle : {enableFps, enableFov})
        toggle.Toggled([this](auto&&, auto&&) { SyncInputs(); });
    SyncInputs();

    auto heading = [&](const controls::StackPanel& page, const wchar_t* label) {
        controls::TextBlock title;
        title.Text(label);
        title.Style(root.Resources().Lookup(winrt::box_value(L"Section")).as<xaml::Style>());
        page.Children().Append(title);
    };
    auto rowTemplate = MarkupResource(IDR_SETTING_ROW_XAML);
    auto row = [&](const controls::StackPanel& page, bool Options::*member,
                   const wchar_t* label, const wchar_t* description = nullptr) {
        auto card = markup::XamlReader::Load(rowTemplate).as<controls::Grid>();
        Find<controls::TextBlock>(card, L"Label").Text(label);
        if (description)
        {
            auto hint = Find<controls::TextBlock>(card, L"Description");
            hint.Text(description);
            hint.Visibility(xaml::Visibility::Visible);
        }
        auto toggle = Find<controls::ToggleSwitch>(card, L"Toggle");
        xaml::Automation::AutomationProperties::SetName(toggle, label);
        bind(toggle, member);
        page.Children().Append(card);
    };

    auto& display = pages[1];
    heading(display, L"镜头与场景");
    row(display, &Options::fixLowFovScene, L"反角色虚化", L"修正特殊界面的显示效果");
    row(display, &Options::disableEventCameraMove, L"移除元素爆发镜头特写");
    row(display, &Options::disablePlayerDiveMosaic, L"移除水下马赛克");
    row(display, &Options::disableFog, L"移除迷雾");
    row(display, &Options::hideGrass, L"隐藏草地");
    heading(display, L"界面信息");
    row(display, &Options::hidePlayerInfo, L"隐藏玩家信息", L"隐藏资料页的 UID、昵称和生日");
    row(display, &Options::disableDamageText, L"移除战斗伤害跳字");
    row(display, &Options::hideQuestBanner, L"关闭地图横幅");
    row(display, &Options::displayPaimon, L"显示派蒙");
    row(display, &Options::legacyPaimonMenu, L"旧版派蒙菜单");

    auto& interaction = pages[2];
    row(interaction, &Options::redirectCombine, L"重定向合成");
    row(interaction, &Options::redirectCatherine, L"凯瑟琳重定向");
    row(interaction, &Options::weakMapCheck, L"允许在秘境中打开地图");
    heading(interaction, L"交互");
    row(interaction, &Options::removeTeamProgress, L"移除队伍配置进度条");
    row(interaction, &Options::inLevelClockPageSpeedUp, L"移除调整时间动画");
    row(interaction, &Options::fastSkipTalk, L"快速跳过对话", L"跳过对话冷却时间");
    heading(interaction, L"输入设备");
    row(interaction, &Options::gamepadHotSwitch, L"手柄热切换");
    row(interaction, &Options::usingTouchScreen, L"使用触摸输入", L"启动游戏时生效");

    auto& rewards = pages[3];
    row(rewards, &Options::resinOriginalAllowed, L"原粹树脂");
    row(rewards, &Options::resinPrimogemAllowed, L"原石");
    row(rewards, &Options::resinFragileAllowed, L"脆弱树脂");
    row(rewards, &Options::resinTransientAllowed, L"须臾树脂");
    row(rewards, &Options::resinCondensedAllowed, L"浓缩树脂");
    heading(pages[4], L"诊断");
    row(pages[4], &Options::debug, L"调试模式", L"注入时在游戏进程中打开控制台，用于排查兼容性问题");

    navigation.SelectionChanged([this](auto&&, const controls::NavigationViewSelectionChangedEventArgs& e) {
        uint32_t index = 0;
        if (navigation.MenuItems().IndexOf(e.SelectedItem(), index))
            SelectPage(index);
    });
    navigation.SelectedItem(navigation.MenuItems().GetAt(0));
    Find<controls::Button>(root, L"StatusLink").Click([this](auto&&, auto&&) {
        navigation.SelectedItem(navigation.MenuItems().GetAt(4));
    });
}

void SettingsPage::SelectPage(uint32_t index)
{
    auto item = navigation.MenuItems().GetAt(index).as<controls::NavigationViewItem>();
    Find<controls::TextBlock>(root, L"PageTitle").Text(winrt::unbox_value<winrt::hstring>(item.Content()));
    for (uint32_t i = 0; i < pages.size(); ++i)
        pages[i].Visibility(i == index ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
    Find<controls::ScrollViewer>(root, L"Scroller").ChangeView(nullptr, 0.0, nullptr, true);
}

Theme SettingsPage::CurrentTheme() const
{
    return static_cast<Theme>(theme.SelectedIndex());
}

void SettingsPage::SyncInputs()
{
    fps.IsEnabled(Find<controls::ToggleSwitch>(root, L"EnableFps").IsOn());
    fov.IsEnabled(Find<controls::ToggleSwitch>(root, L"EnableFov").IsOn());
    validation.IsOpen(false);
}

bool SettingsPage::Invalid(const controls::NumberBox& field, const wchar_t* message, bool showErrors)
{
    if (showErrors)
    {
        navigation.SelectedItem(navigation.MenuItems().GetAt(0));
        validation.Message(message);
        validation.IsOpen(true);
        field.Focus(xaml::FocusState::Programmatic);
        field.StartBringIntoView();
    }
    return false;
}

bool SettingsPage::ReadOptions(Options& value, bool showErrors)
{
    for (auto& entry : switches)
        value.*entry.member = entry.toggle.IsOn();
    int key = hotkey.SelectedIndex();
    value.combineHotkey = key >= 1 && key <= 12 ? VK_F1 + key - 1 : 0;

    double rate = ReadNumber(fps);
    bool validFps = rate >= 30 && rate <= 1000 && std::trunc(rate) == rate;
    if (value.fpsEnabled && !validFps)
        return Invalid(fps, L"目标帧率应为 30 至 1000 之间的整数。", showErrors);
    value.fps = validFps ? static_cast<int>(rate) : 240;

    double angle = ReadNumber(fov);
    bool validFov = angle > 30 && angle <= 178;
    if (value.fovEnabled && !validFov)
        return Invalid(fov, L"目标视野应大于 30 且不超过 178。", showErrors);
    value.fov = validFov ? static_cast<float>(angle) : 65.0f;
    validation.IsOpen(false);
    return true;
}

void SettingsPage::SetPath(std::wstring_view path)
{
    auto label = Find<controls::TextBlock>(root, L"GamePath");
    label.Text(path.empty() ? L"请选择 YuanShen.exe 或 GenshinImpact.exe" : winrt::hstring(path));
    controls::ToolTipService::SetToolTip(label, winrt::box_value(label.Text()));
}

void SettingsPage::SetButtons(bool canStart, bool canApply, bool canUnload)
{
    Find<controls::Button>(root, L"Start").IsEnabled(canStart);
    Find<controls::Button>(root, L"Apply").IsEnabled(canApply);
    Find<controls::Button>(root, L"Unload").IsEnabled(canUnload);
}

void SettingsPage::SetStatus(std::wstring_view details, std::wstring_view summary, bool error)
{
    if (details == lastStatus)
        return;
    lastStatus = details;
    Find<controls::TextBlock>(root, L"Details").Text(details);
    Find<controls::TextBlock>(root, L"Summary").Text(summary);
    Find<controls::FontIcon>(root, L"StatusIcon").Glyph(error ? L"\xEA39" : L"\xE946");
}

namespace
{
struct App : xaml::ApplicationT<App, markup::IXamlMetadataProvider>
{
    const WindowSettings& settings;
    std::wstring& failure;
    xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider metadata;
    xaml::Window window{nullptr};
    std::unique_ptr<SettingsPage> page;
    xaml::DispatcherTimer timer{nullptr};
    HWND owner = nullptr;

    App(const WindowSettings& s, std::wstring& error) : settings(s), failure(error) {}

    // Supply the WinUI types that an App.xaml compiler would normally register.
    markup::IXamlType GetXamlType(const winrt::Windows::UI::Xaml::Interop::TypeName& type)
    {
        return metadata.GetXamlType(type);
    }
    markup::IXamlType GetXamlType(const winrt::hstring& name) { return metadata.GetXamlType(name); }
    winrt::com_array<markup::XmlnsDefinition> GetXmlnsDefinitions() { return metadata.GetXmlnsDefinitions(); }

    void SyncTitleBar()
    {
        if (windowing::AppWindowTitleBar::IsCustomizationSupported())
            window.AppWindow().TitleBar().PreferredTheme(page->Root().ActualTheme() == xaml::ElementTheme::Dark
                ? windowing::TitleBarTheme::Dark : windowing::TitleBarTheme::Light);
    }

    void SetupWindow()
    {
        window = xaml::Window();
        // Load theme resources after launch, when the WinUI type provider is ready.
        Resources().MergedDictionaries().Append(controls::XamlControlsResources{});
        window.Title(L"GI-Unlocker");
        winrt::check_hresult(window.as<IWindowNative>()->get_WindowHandle(&owner));
        if (auto hInst = GetModuleHandleW(nullptr))
        {
            if (HICON hBig = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                    GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR)))
                SendMessageW(owner, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hBig));
            if (HICON hSmall = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR)))
                SendMessageW(owner, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hSmall));
        }
        page = std::make_unique<SettingsPage>(settings);
        auto root = page->Root();
        window.Content(root);
        if (winrt::Microsoft::UI::Composition::SystemBackdrops::MicaController::IsSupported())
        {
            window.SystemBackdrop(xaml::Media::MicaBackdrop{});
            Find<controls::Border>(root, L"SolidSurface").Visibility(xaml::Visibility::Collapsed);
        }

        auto dragRegion = Find<controls::Grid>(root, L"DragRegion");
        if (windowing::AppWindowTitleBar::IsCustomizationSupported())
        {
            window.ExtendsContentIntoTitleBar(true);
            window.SetTitleBar(dragRegion);
            root.ActualThemeChanged([this](auto&&, auto&&) { if (owner) SyncTitleBar(); });
            SyncTitleBar();
        }
        else
            dragRegion.Visibility(xaml::Visibility::Collapsed);

        auto scale = [dpi = GetDpiForWindow(owner)](int dips) { return MulDiv(dips, dpi, 96); };
        MONITORINFO monitor{sizeof(MONITORINFO)};
        winrt::check_bool(GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor));
        const RECT work = monitor.rcWork;
        const int width = work.right - work.left, height = work.bottom - work.top;
        const int w = std::min(scale(980), width), h = std::min(scale(724), height);
        auto appWindow = window.AppWindow();
        appWindow.MoveAndResize({work.left + (width - w) / 2, work.top + (height - h) / 2, w, h});
        auto presenter = appWindow.Presenter().as<windowing::OverlappedPresenter>();
        presenter.PreferredMinimumWidth(std::min(width, scale(620)));
        presenter.PreferredMinimumHeight(std::min(height, scale(420)));

        auto button = [&](const wchar_t* name, void (*handler)(HWND)) {
            Find<controls::Button>(root, name).Click([this, handler](auto&&, auto&&) { handler(owner); });
        };
        button(L"Browse", settings.browse);
        button(L"Start", settings.start);
        button(L"Apply", settings.apply);
        button(L"Unload", settings.unload);
        Find<controls::Button>(root, L"Quit").Click([this](auto&&, auto&&) { window.Close(); });

        timer = xaml::DispatcherTimer();
        timer.Interval(500ms);
        timer.Tick([this](auto&&, auto&&) { settings.refresh(); });
        window.Closed([this](auto&&, auto&&) {
            timer.Stop();
            Options current;
            settings.closing(page->ReadOptions(current, false) ? &current : nullptr, page->CurrentTheme());
            owner = nullptr;
        });
        window.Activate();
        settings.ready(*page, settings.initial);
        timer.Start();
        if (settings.promptForPath)
            window.DispatcherQueue().TryEnqueue([this] { if (owner) settings.browse(owner); });
    }

    void OnLaunched(const xaml::LaunchActivatedEventArgs&)
    {
        try { SetupWindow(); }
        catch (...)
        {
            failure = winrt::to_message();
            Exit();
        }
    }
};
}

int Run(const WindowSettings& settings, std::wstring& error)
{
    error.clear();
    HRESULT result = MddBootstrapInitialize(0x00010008, nullptr, {});
    if (FAILED(result))
    {
        wchar_t code[16]{};
        swprintf_s(code, L"0x%08X", static_cast<unsigned>(result));
        error = std::wstring(L"无法初始化 Windows App Runtime 1.8 (x64)，请安装该运行时，或使用带运行库的完整版。\n") + code;
        return 1;
    }
    bool initialized = false;
    try
    {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        initialized = true;
        winrt::com_ptr<App> app;
        xaml::Application::Start([&](auto&&) { app = winrt::make_self<App>(settings, error); });
        if (app)
        {
            app->timer = nullptr;
            app->page.reset();
            app->window = nullptr;
        }
    }
    catch (...) { error = winrt::to_message(); }
    if (initialized)
    {
        // Release cached WinRT factories while their runtime is still loaded.
        winrt::clear_factory_cache();
        winrt::uninit_apartment();
    }
    MddBootstrapShutdown();
    return error.empty() ? 0 : 1;
}
}
