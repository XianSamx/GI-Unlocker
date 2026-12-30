# UnlockerIsland 7.3.0 · WinUI 3 桌面版

本项目包含 **Windows x64 桌面应用** 和 **原生 C++ 模块重建工程**。桌面应用使用 Windows App SDK 1.8 和 C++/WinRT，提供独立的设置窗口，无需另装 Snap Hutao。版本号 7.3.0 对应重建参考的原始模块。

> **权限与风险**　正式程序请求管理员权限，会修改游戏进程内存。在线游戏可能阻止这类操作或对账号采取限制。项目仅用于研究与互操作性学习。真实游戏环境下的兼容性尚未验证。只检查界面时可使用普通权限的模拟测试。

[版本选择](#packages) · [界面预览](#preview) · [配置与默认值](#settings) · [构建与测试](#build) · [常见问题](#faq) · [技术资料](#technical)

<a id="packages"></a>
## 版本选择

两个版本均为**单文件 EXE**，点击即可运行，无需解压或携带额外 DLL。

| 版本 | 当前大小 | 适用情况 |
| --- | ---: | --- |
| [精简版](dist/UnlockerIsland-WinUI3-x64.exe) | 1.05 MiB | 已安装 Windows App Runtime 1.8 x64 和 Visual C++ v14 x64 |
| [完整版](dist/UnlockerIsland-WinUI3-x64-WithRuntime.exe) | 120.97 MiB | 新电脑、离线环境或不确定是否已安装依赖；首次运行自动安装缺失运行库 |

两个 EXE 都内嵌了桌面应用本体、WinUI 界面资源、`Microsoft.WindowsAppRuntime.Bootstrap.dll`（启动时释放到 `%TEMP%\UnlockerIslandInjector\` 并动态加载）和原生注入模块 `UnlockerIsland.dll`。发布文件不含个人配置、游戏文件、源码或测试程序。

完整版额外内嵌了两个微软签名的运行库安装程序（`vc_redist.x64.exe` 与 `WindowsAppRuntimeInstall-x64.exe`，1.8.12）。启动时先检测 Windows App Runtime 1.8 x64；缺失时会弹出提示并**自动静默安装**（约 1–3 分钟），完成后直接进入主界面，无需手动解压或双击安装程序。

微软参考资料：[Windows App Runtime 1.8 版本归档](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/downloads-archive#windows-app-sdk-18) · [Visual C++ 运行库](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist)

<details>
<summary>校验当前 EXE 的 SHA-256</summary>

在项目根目录的 PowerShell 中执行 `Get-FileHash -Algorithm SHA256 -Path .\dist\*.exe`。以下值仅对应当前两份 EXE，重新编译后需要更新。

| 文件 | SHA-256 |
| --- | --- |
| `UnlockerIsland-WinUI3-x64.exe` | `FE68FA735CF5B7D50897D5180CCD98128418EA2BE3F8EEC25085588BE158B380` |
| `UnlockerIsland-WinUI3-x64-WithRuntime.exe` | `5966A36A4074EAA44FBF415206848D9E842A572CDAB70233D25FC576B82468A4` |

</details>

<a id="preview"></a>
## 界面预览

| 浅色 | 深色 |
| --- | --- |
| ![浅色常规页](docs/images/light.png) | ![深色常规页](docs/images/dark.png) |

[画面与显示](docs/images/display.png) · [窄窗口布局](docs/images/compact.png)

预览由独立测试窗口使用模拟数据渲染，采用纯色背景，不含系统窗口按钮。正式窗口在系统支持时启用 Mica 云母背景。窗口变窄时，左侧导航收起为图标，底部操作区保持可见。

| 页面 | 内容 |
| --- | --- |
| 常规 | 游戏路径、帧率、视野和应用主题 |
| 画面与显示 | 镜头与场景、界面信息 |
| 交互与输入 | 合成台快捷键、交互选项和输入设备 |
| 奖励领取 | 5 种奖励资源的独立开关 |
| 运行状态 | 当前会话、状态详情和调试模式。也可点击右上角状态进入 |

<a id="settings"></a>
## 配置与默认值

在 **常规 → 外观 → 应用主题** 选择跟随系统、浅色或深色，即时预览，正常关闭窗口时保存。默认跟随系统。

配置文件为 `%APPDATA%\UnlockerIslandInjector\config.ini`。可在资源管理器地址栏输入 `%APPDATA%\UnlockerIslandInjector` 打开配置目录。

| 配置项 | 默认值与约束 | 保存时机 |
| --- | --- | --- |
| `[Settings] GamePath` | 初始为空，路径缺失或失效时提示选择 | 确认路径后立即保存 |
| `[Settings] Theme` | `System`、`Light`、`Dark` | 正常关闭窗口 |
| `[Options] TargetFps` | 240，允许 30–1000 的整数 | 提交有效选项或正常关闭窗口 |
| `[Options] TargetFov` | 65，须大于 30 且不超过 178，可有小数 | 同上 |
| `[Options] CombineHotkeyVK` | 0 表示无，可选 F1–F12，保存虚拟键码 | 同上 |

界面包含 26 个开关、2 个数值框和 1 个快捷键下拉框。首次使用时默认打开帧率、视野、移除队伍配置进度条、移除元素爆发镜头特写、反角色虚化、重定向合成、凯瑟琳重定向、移除水下马赛克以及 5 种奖励资源。其余开关默认关闭。完整定义见 [Options.h](src/Options.h)。

- **载入顺序**：先读取默认值，再读取 INI。若存在结构有效的共享会话，其实时选项优先。路径与主题仍取自本地配置。
- **输入校验**：关闭帧率或视野开关会禁用对应的输入框。开启时若数值无效，提交会返回常规页提示修改。此时直接关闭窗口不会覆盖上次有效的选项，主题仍会保存。
- **恢复默认配置**：正常退出后将 `config.ini` 重命名为 `config.ini.bak` 备份。下次打开且没有有效共享会话时使用默认值。恢复备份前请先退出应用。

<a id="faq"></a>
## 常见问题

| 现象 | 说明与处理 |
| --- | --- |
| 两个版本都会弹出 UAC 吗？ | 正式应用的清单声明了 `requireAdministrator`，程序还会检查权限。是否弹出确认框取决于当前权限和系统设置。独立界面测试无需管理员权限。 |
| 提示无法加载 Bootstrap DLL | Bootstrap DLL 已内嵌在 EXE 中；若同目录放有自定义的 `Microsoft.WindowsAppRuntime.Bootstrap.dll` 会优先使用它，删除后重试。 |
| 提示 Windows App Runtime 初始化失败 | 精简版需要系统已安装 Windows App Runtime 1.8 **x64** 与 Visual C++ x64 运行库；未安装时请改用完整版（自动安装）。 |
| 主题变了，但背景没有透明效果 | 云母材质依赖系统支持。纯色回退不影响深浅色切换。 |
| 关闭窗口后选项没有恢复默认 | 关闭窗口会保存有效配置，不会自动重置选项或卸载已加载模块。 |
| 找不到发布 EXE | `dist/` 存放本次发布的两份单文件 EXE。编译脚本生成 `build/UnlockerIslandInjector.exe`（精简版）和 `build/UnlockerIslandInjector-Full.exe`（完整版）。 |

## 验证范围

独立界面测试曾连续三次通过，覆盖五个页面、主题切换、开关、快捷键、数值边界、状态显示和关闭回调。两份 EXE 已核对内嵌资源（`UnlockerIsland.dll`、Bootstrap DLL、两份安装程序）哈希与管理员清单，并在空目录下实测单文件启动。未在全新系统上验证运行库自动安装，也未在真实游戏进程中验证业务功能。

<a id="technical"></a>
## 技术资料

下文记录原生模块的重建依据与已知限制。只需要构建桌面界面时，可直接阅读[构建与测试](#build)。

原始参考文件（哈希仅对应原始 DLL，不对应本项目生成的 EXE）：

```text
Snap.Hutao.Remastered.UnlockerIsland_7.3.0.dll
SHA-256: 6e8952112b623ba4ba3ec5608828e097dc0526eccea45432c1e2dacc05c058c8
```

工程依据静态反汇编、RTTI、虚函数表、PE 数据和调试字符串手工重建。原生模块使用 MSVC 14.52 编译通过，输出为 `build\UnlockerIsland.dll`。

## 1. 目录结构

```
UnlockerIsland/
├─ build.bat                 # 调用 vcvars64 + cl /LD 编译
├─ build_injector.bat        # 桌面应用构建入口
├─ build_winui.bat           # 还原依赖、生成 C++/WinRT 头文件并编译界面
├─ test_winui.bat            # 独立界面测试入口
├─ tests/WinUiSmoke.cpp      # 使用模拟数据的测试窗口
├─ docs/images/              # 界面预览
├─ build/                    # 本地构建产物
├─ runtime/                  # 完整版内嵌的两份微软运行库安装程序
├─ dist/                     # 发布单文件 EXE（精简版 / 完整版）
├─ README.md
└─ src/
   ├─ WinUI/                 # XAML、窗口实现、资源清单与依赖声明
   ├─ Options.h              # 选项模型与默认值
   ├─ Injector.cpp           # 桌面应用入口、配置和业务回调
   ├─ Injector.rc            # 精简版资源：UnlockerIsland.dll + Bootstrap DLL
   ├─ InjectorFull.rc        # 完整版资源：另加 vc_redist 与 WindowsAppRuntimeInstall
   ├─ IslandEnvironment.h    # 0x140 字节共享内存协议结构（字段名取自宿主 IslandEnvironment）
   ├─ Patterns.inc           # 51 个字节签名（从原 DLL .rdata 逐字导出，自动生成）
   ├─ Common.h               # 全局声明、IFunction、21 个功能类、Hook/Patch API
   ├─ Resolver.cpp           # 签名扫描器 + 45 项偏移解析（0x180010C50 / 0x180011E20 等）
   ├─ HookLib.cpp            # Hook 引擎（等价重建）+ 内联补丁记录 + 近内存分配
   ├─ CoreHooks.cpp          # 4 个核心 Hook、resist/UID 白名单、窗口子类、延迟任务、XInput
   ├─ Features.cpp           # 21 个功能类的 Init/Apply/Detour
   └─ Main.cpp               # DllMain、InitHook 线程、RegisterFeaturesAndHooks、Debug 输出
```

仅构建原生模块：

```bat
build.bat
```

（脚本默认使用 `C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat`。
如路径不同，改 `build.bat` 里的 `VS_ENV` 即可；其它 VS 版本 / 生成器同理，此处仅指原生模块，其源文件只依赖 Win32 SDK 与 C++20 标准库。）

---

## 2. 还原了什么 / 简化了什么

### 2.1 逐项对应还原（高保真）

- **共享内存结构**：`IslandEnvironment` / `IslandEnvironmentView` / `HookFunctionOffsets`，
  字段名与布局来自宿主反编译的 `IslandEnvironment` 结构；`static_assert(sizeof == 0x140)` 与全部字段偏移校验通过。
- **全部 51 个字节签名**：由原 DLL `.rdata` 的 59 个 `std::string` 全局初始化函数导出（`Patterns.inc`），
  包括 `?`/`??` 通配符。
- **偏移解析逻辑**：
  - `ResolveOffsetsBySignature`（0x180010C50）：45 项字段的解析顺序、GetFps/SetFps 的“取 call 目标”、
    ClosePage 的 `*(u32*)(match+0x23)`、FastSkipTalk 的调用点查找、PlayerDiveMosaic 的 `mov ecx,0x2A` 调用点查找、
    ResinList 的字段偏移提取、失败时的两条调试日志；
  - `ResolveOffsetsFallback`（0x180011E20）：CatherineEntry / CatherineOpenDialog / CatherineDialogCtor / ExplorationEntry
    的主/备签名；
  - `ExtractUIEntryConfigOffsets`（0x180012180 + 0x180012340）：指令序列匹配并提取 UIEntryConfig 三级偏移；
  - `FindFastSkipTalkCallsite`（0x180010B80）、`FindResinListFieldOffset`（0x180010AD0）、
    `FindPlayerDiveMosaicCallsite`（0x1800109C0）、`ResolveClientPattern`（0x180014590，国服/国际服选不同签名）。
- **4 个核心 Hook**：
  - `SetFovDetour`（0x180012420）：遍历功能对象（`IsEnabled → Apply`）、`fov > 30.0f` 且未 resist 时覆盖为配置 FOV；
  - `SetUidDetour`（0x1800126E0）：把 UID 写入共享内存 `+0x0C`；
  - `GameUpdateDetour`（0x1800124E0）：查找 Unity 主窗口并 `SetWindowSubclass`、处理延迟任务、调原函数；
  - `SetWaterMaskUIDDetour`（0x180012700/0x18001270F）：`GUID` 水印检测、5 个白名单 UID、
    `#FFFFFF99 → #00FF00FF` 颜色替换、全局 `resist` 状态与 “Resist detected/lifted” 日志、HidePlayerInfo 水印隐藏。
- **21 个 `IFunction` 功能类**：`Init / Apply / GetDetour / IsEnabled / GetId` 与 vtable 槽顺序、
  类 ID（0–20）、构造顺序、配置字段与上述全部检测/修补/日志行为。
- **XInput GamepadHotSwitch 状态机**：`LoadLibraryA(XInputUap/XInput1_4/XInput1_3.dll)`、`XInputGetKeystroke`、
  50ms 轮询线程、500ms 键盘/手柄切换阈值、`PostMessageW(0x8064/0x8065)`、窗口子类处理与设备切换调用。
- **内联补丁机制**：`PatchRecord { address, length, patchBytes, originalBytes, applied }` 与
  `VirtualProtect + memcpy + FlushInstructionCache` 切换语义；DisablePlayerDiveMosaic 的 `B8 00 00 00 00`、
  GamepadHotSwitch 的 `B0 01`、FastSkipTalk 的 `mov rax, CheckHook; jmp rax` 近跳板、
  TouchMode 的 `mov edx,1; xor r8d,r8d; jmp target` 近跳板。
- **延迟任务队列**（0x1800157A0）：InLevelClockPageSpeedUp 的 100ms 延迟 lambda + GameUpdate 每帧清理。
- **调试日志字符串**：与原 DLL 的 `std::cout` / `std::format` 日志文本一致（DebugMode 时输出）。

### 2.2 等价重建 / 简化（非逐指令复刻）

1. **Hook 引擎（HookLib.cpp）**：原 0x180019610/0x180019FB0 的序言分析器较大（含完整指令重定位）。
   重建版实现了同类的核心机制：
   - 5 字节 `E9 rel32` 写到目标函数，跳到 ±2GB 内的 relay（`FF 25 00 00 00 00 <detour64>`）；
   - 独立 trampoline 复制被偷指令并跳回 `target + stolen`，支持 `E8/E9/0F 8x rel32` 的重定位；
   - 启用时挂起其他线程、把落在被改区间的 RIP 改到 trampoline、再恢复线程；
   - 支持 RIP 相对内存操作数的重定位（按跳板新地址重算 disp32；跳板位于目标 ±2GB 内）；无法重定位时安全返回失败。
2. **模式字符串对象**：原 DLL 用 59 个 `.CRT$XCU` 初始化函数 + `std::string` 全局 + `atexit` 析构；
   重建版使用 `Patterns.inc` 中的 `constexpr` 字符串常量（字节内容一致）。
3. **STL / CRT 代码**：未逐函数重建 `std::format`、`std::locale`、CRT 启动等；重建版直接使用标准库与 Win32 API。
   原 `std::format("{:p}")` 风格日志改为 `printf` 等价格式。
4. **窗口子类过程 `SubclassProc`**：保留了 `WM_KEYDOWN` 捕获 CombineHotkey、`WM_DESTROY` 停止 XInput 线程、
   `0x8064/0x8065` 触发设备切换、鼠标消息更新活跃状态等关键行为；原版逐消息跳转表的细节做了合并简化。
5. **未知的游戏函数签名**：DLL 中只保留了调用约定层面的寄存器使用（如 `rcx=this, edx=uid, xmm1=fov`）。
   重建版为每个 hook 目标给出尽量贴近的占位签名（如 `SetFov(void*, float)`、`ObjectActive(void*, int)`），
   纯透传型 detour（DisablePlayerDamageText / CameraMove 等）以等价的委托调用表达。它们表达控制流，
   不保证与原游戏函数完整参数列表逐项一致。
6. **全局函数指针缓存**：原 DLL 多个功能类各自保留一份全局缓存（如 FindString 存在多个副本），
   重建版合并为 `GameFunctions g_game` 单例结构，语义等价。
7. **CatherineRedirect**：`TryRedirectViaExplorationEntry`（FindString("0") → ExplorationEntry(nullptr, obj)）、
   `TryRedirectViaDialogSystem`（捕获的 dialogSystem → CatherineOpenDialog(dialogSystem, 0)）、
   计数奇偶交替与日志均按 0x180018AF0/0x180018BB0/0x180018C20/0x180018C70/0x180018CF0 还原。

### 2.3 未验证项

- 未在真实游戏进程中注入/运行（界面测试与真实游戏兼容性分开验证）。
- 指令长度解码器仅覆盖常见 x86-64 指令（足以处理典型 MSVC 函数序言）；遇到罕见序言会安全失败。
- 原 DLL 中少数“仅保存未使用”的全局/静态数据（例如未引用的重复签名 0x18003E3F0/0x18003E470/0x18003E4C0/0x18003E540）
  未在重建代码中使用（仍在 `Patterns.inc` 之外省略）。

---

## 3. 原 DLL RVA ↔ 重建代码符号对照

### 3.1 生命周期与注册

| 原 RVA | 重建符号 | 位置 |
|---|---|---|
| 0x18001BFE0 | CRT 入口（由链接器 `DllMainCRTStartup` 代替） | — |
| 0x1800025C0 | `DllMain`（用户入口；Attach 创建 InitHook 线程 / Detach 关闭 Hook） | Main.cpp |
| 0x180002640 | `InitHook()` 线程主体 | Main.cpp |
| 0x180012900 | `RegisterFeaturesAndHooks()` | Main.cpp |
| 0x180012420 | `SetFovDetour` | CoreHooks.cpp |
| 0x1800124E0 | `GameUpdateDetour` / `UpdateWindowSubclass` | CoreHooks.cpp |
| 0x1800126E0 | `SetUidDetour` | CoreHooks.cpp |
| 0x180012700 / 0x18001270F | `SetWaterMaskUIDDetour` / `ReplaceAllOccurrences` | CoreHooks.cpp |
| 0x1800138A0 | 枚举回调（`EnumUnityWindowProc`） | CoreHooks.cpp |
| 0x180013580 | `SubclassProc` | CoreHooks.cpp |
| 0x1800137E0 / 0x180013840 | `SwitchInputDeviceToJoypad` / `SwitchInputDeviceToKeyboardMouse` | CoreHooks.cpp |
| 0x1800157A0 | `ProcessDelayedTasks` | CoreHooks.cpp |
| 0x180005AD0 / 0x180005B90 / 0x180005DB0 | `GetInputSwitchState` / `StartXInputHotSwitch` / `XInputThreadProc` | CoreHooks.cpp |
| 0x180003D80 / 0x180013C70 / 0x180013A80 | `LogLine` / `LogFormat` / `LogWideName` | CoreHooks.cpp |

### 3.2 解析器 / 扫描器

| 原 RVA | 重建符号 | 位置 |
|---|---|---|
| 0x1800142A0 | `ScanPattern` | Resolver.cpp |
| 0x180014590 | `ResolveClientPattern` | Resolver.cpp |
| 0x180014720 | `ResolveRel32Target` | Resolver.cpp |
| 0x180013F40 / 0x180013FA0 | `GetAddressFromRva` / `GetRvaFromAddress` | Resolver.cpp |
| 0x180010C50 | `ResolveOffsetsBySignature` | Resolver.cpp |
| 0x180011E20 | `ResolveOffsetsFallback` | Resolver.cpp |
| 0x180010B80 | `FindFastSkipTalkCallsite` | Resolver.cpp |
| 0x180010AD0 | `FindResinListFieldOffset` | Resolver.cpp |
| 0x1800109C0 | `FindPlayerDiveMosaicCallsite` | Resolver.cpp |
| 0x180012180 | `MatchUIEntryConfigSequence` | Resolver.cpp |
| 0x180012340 | `ExtractUIEntryConfigOffsets` | Resolver.cpp |

### 3.3 功能类（vtable / Init / Detour）

| ID | 类 | vtable | Init RVA | Detour RVA | 重建位置 |
|---|---|---|---|---|---|
| 0 | FovOverride | 0x180042A98 | —（逻辑在 SetFovDetour） | — | Features.cpp |
| 1 | DisablePlayerPerspective | 0x180042D98 | 0x180015B00 | 0x180015BA0 | Features.cpp |
| 2 | DisablePlayerDiveMosaic | 0x180042CD8 | 0x180015BD0 | 0x180015DC0 / 内联补丁 | Features.cpp |
| 3 | DisableFog | 0x180042E58 | 0x180015DE0 | —（Apply 调 SetFog） | Features.cpp |
| 4 | EnableSetFps | 0x180042E98 | 0x180015E80 | 0x180016030（GetFps） | Features.cpp |
| 5 | RemoveTeamProgress | 0x180042B18 | 0x180016070 | 0x1800161C0 | Features.cpp |
| 6 | HideQuestBanner | 0x180042BD8 | 0x180016220 | 0x1800163E0 | Features.cpp |
| 7 | DisableCameraMove | 0x180042D58 | 0x180016490 | 0x180016530 | Features.cpp |
| 8 | DisableDamageText | 0x180042B58 | 0x180016560 | 0x180016600 | Features.cpp |
| 9 | TouchMode | 0x1800429D8 | 0x180016960 + 0x180016650 | 内联 call 补丁 | Features.cpp |
| 10 | ResinItem | 0x180042B98 | 0x180016B60 | 0x180016C20 | Features.cpp |
| 11 | DisplayPaimon | 0x180042D18 | 0x180016D50 | 0x180016E80 / 0x180017120 | Features.cpp |
| 12 | HidePlayerInfo | 0x180042C18 | 0x180017370 | 0x180017520 | Features.cpp |
| 13 | HideGrass | 0x180042998 | 0x180017620 | 0x180017720 | Features.cpp |
| 14 | GamepadHotSwitchFunc | 0x180042DD8 | 0x1800178E0 | 内联 2 字节补丁 / XInput | Features.cpp / CoreHooks.cpp |
| 15 | InLevelClockPageSpeedUp | 0x180042C58 | 0x180017C40 | 0x180017D50 | Features.cpp |
| 16 | CombineHotkey | 0x180042E18 | 0x180017FA0 + 0x180018120 | 0x1800181B0 | Features.cpp |
| 17 | WeakMapCheck | 0x180042A58 | 0x180018240 | 0x1800182E0 | Features.cpp |
| 18 | FastSkipTalk | 0x180042A18 | 0x180018400 | 0x180018340（CheckHook）/ 0x1800187D0 | Features.cpp |
| 19 | CatherineRedirect | 0x180042AD8 | 0x180018880 | 0x180018AF0 / 0x180018C70 / 0x180018CF0 | Features.cpp |
| 20 | LegacyPaimonMenu | 0x180042C98 | 0x180018D50 | 0x180018E00 → 0x180018E30 | Features.cpp |

### 3.4 Hook 引擎

| 原 RVA | 重建符号 | 位置 |
|---|---|---|
| 0x180019880 / 0x180019910 | `InitHookLib` / `ShutdownHookLib` | HookLib.cpp |
| 0x180019610 | `CreateHook` | HookLib.cpp |
| 0x1800191B0 / 0x180019050 | `EnableAllHooks` / `DisableAllHooks`（内部 `ApplyHookState`） | HookLib.cpp |
| 0x180019400 / 0x1800199D0 | `SuspendOtherThreads` / `RelocateSuspendedThreadRips` | HookLib.cpp |
| 0x1800192A0 | 目标字节写入逻辑（`ApplyHookState` 内） | HookLib.cpp |
| 0x180019FB0 | 序言分析/跳板生成（`CreateHook` 内简化实现） | HookLib.cpp |
| 0x18001C7A4 / 0x18001BC90 / 0x18001BB40 | `memcpy` / `operator new` / `operator delete` | CRT/标准库 |

### 3.5 关键数据结构 / 常量

- 共享内存节名 `4F3E8543-40F7-4808-82DC-21E48A6037A7` → `kIslandEnvironmentName`。
- 5 个白名单 UID（0x1800010F0 初始化）→ `kUidWhitelist`。
- 7 个草地过滤区域前缀（0x180001000 初始化）→ `kAreas`（HideGrass::Detour）。
- 水印颜色 `#FFFFFF99` → `#00FF00FF`；`_Grass_`；各 UI 路径字符串（ASCII）→ 各 Detour 中的字面量。
- 树脂过滤 ID：`0x6A(106)`、`0xC9(201)`、`0x1A201(107009)`、`0x1A204(107012)`、`0x35B67(220007)`。
- 常量 FOV 阈值 `30.0f`（原 0x180043688）。

---

## 4. 与宿主的配套关系（版本更新提示）

宿主 `Snap.Hutao.Remastered.dll` 的 `GameIslandInterop.BeforeAsync` 按游戏版本拼接 DLL 文件名：
`Snap.Hutao.Remastered.UnlockerIsland_{InstalledVersion}.dll`（`InstalledVersion` 来自
`config.ini` 的 `game_version` 与 `Data\Persistent\ScriptVersion`，二者必须一致且可解析）。
宿主每次 500ms 把共享内存 `ProvideOffsets` 写为 `FALSE`，所以本 DLL 始终走内部签名扫描。
若只是版本号从 7.3.0 变为 7.4.0 而游戏代码未变：把现成 DLL 复制/重命名为对应版本文件名即可，无需重新编译本工程。

---

## 5. 独立注入器 exe（帧率解除 / 视野解除 / 附加功能）

桌面应用 `build\UnlockerIslandInjector.exe` 使用 Windows App SDK 1.8、WinUI 3 和原生 C++/WinRT。
`src\Injector.cpp` 保留 C++ 业务处理、配置读写和原有系统文件对话框，界面通过 `src\WinUI\SettingsWindow.h` 交换数据。
`src\Options.h` 定义共享选项和默认值。主窗口和设置行由 `src\WinUI\SettingsWindow.xaml` 与
`src\WinUI\SettingRow.xaml` 定义，编译为资源后由 `SettingsWindow.cpp` 在启动时加载。

左侧导航分为“常规”“画面与显示”“交互与输入”“奖励领取”和“运行状态”。窄窗口下导航自动收起，内容可滚动。
在“常规 → 外观 → 应用主题”中可以选择跟随系统、浅色或深色。关闭窗口时，主题会保存到原配置文件的
`[Settings]` 段，键为 `Theme`（`System`、`Light` 或 `Dark`）。Windows 11 支持时使用云母背景。
点击右上角的状态可以查看详情。状态每 500 毫秒更新，编辑中的选项不受影响。

### 5.1 现有功能

1. 创建/打开共享内存段 `4F3E8543-40F7-4808-82DC-21E48A6037A7`（布局同 `IslandEnvironment`，`ProvideOffsets=0`），
   并写入 `EnableSetTargetFrameRate`/`TargetFrameRate`、`EnableSetFieldOfView`/`FieldOfView`，
   以及附加功能开关：
   - `RemoveOpenTeamProgress`（+0x30）：移除队伍配置进度条；
   - `DisableEventCameraMove`（+0x38）：移除元素爆发镜头特写；
   - `DisablePlayerPerspective`（+0x20）：特殊界面修正（旧宿主字段名为 `FixLowFovScene`，7.3.0 宿主/DLL 中为 `DisablePlayerPerspective` / 反角色虚化）；
   - `RedirectCombineEntry`（+0x44）：重定向合成（`CombineHotkey::Detour`）；
   - `FastSkipTalk`（+0x80）：快速跳过对话（绕过游戏的对话冷却检查调用点，`FastSkipTalk::CheckHook` 内联补丁）；
   - `DisableFog`（+0x24）：去除雾效（`SetFog`）；
   - `DisableShowDamageText`（+0x3C）：隐藏伤害数字（Hook `DamageText`）；
   - `DisplayPaimon`（+0x5C）：显示派蒙（`AvatarPaimonAppear/Disappear`）；
   - `HidePlayerInfo`（+0x64）：隐藏玩家信息（资料页 UID/昵称/生日，Hook `SetupPlayerProfilePage`）；
   - `HideGrass`（+0x68）：隐藏草地（Hook `ObjectActive` + `GetName`，过滤 7 个 Area 的 `_Grass_`）；
   - `GamepadHotSwitchEnabled`（+0x6C）：手柄热切换（2 字节补丁 / XInput 轮询线程）；
   - `EnableInLevelClockPageSpeedUp`（+0x70）：加速游戏内时间调整（Hook `InLevelClockPageOkButtonClicked`）；
   - `CombineHotkey`（+0x74）：合成快捷键（虚拟键码，界面可选 F1–F12，0 为关闭；`SubclassProc` 捕获 `WM_KEYDOWN` 后由 `CombineHotkey::Apply` 打开 `SynthesisPage`）；
   - `LegacyPaimonMenu`（+0x88）：旧版派蒙菜单（Hook `SetupPaimonConfig`，改写 `UIEntryConfig` 的 BeyondMall/BeyondRecommended 项）；
   - `HideQuestBanner`（+0x34）：关闭地图横幅（Hook `QuestBanner`）；
   - `UsingTouchScreen`（+0x40）：使用触摸输入（TouchMode，`TouchInput` 补丁需在游戏启动时生效）；
   - `ResinListItemId000106Allowed` / `000201Allowed` / `107009Allowed` / `107012Allowed` / `220007Allowed`（+0x48..+0x58）：分别对应原粹树脂 / 原石 / 脆弱树脂 / 须臾树脂 / 浓缩树脂（Hook `SetupResinList`，0 表示从奖励列表剔除该树脂）；
   - `WeakMapCheck`（+0x78）：允许在秘境中打开地图（Hook `CheckCanOpenMap`）；
   - `DisablePlayerDiveMosaic`（+0x7C）：移除水下马赛克（`B8 00 00 00 00` 内联补丁 / Detour）；
   - `RedirectCatherine`（+0x84）：凯瑟琳重定向（`CatherineEntry` / `CatherineOpenDialog` / `CatherineDialogCtor` Hook）；
2. 以管理员权限运行（链接器嵌入了 `requireAdministrator` 清单，启动时系统会弹出 UAC 提权；程序内部也会再次检查令牌）；
   首次启动会弹出文件选择框，要求选择原神游戏路径（`YuanShen.exe` 或 `GenshinImpact.exe`），路径保存在
   `%APPDATA%\UnlockerIslandInjector\config.ini`，之后可在“常规 → 游戏路径 → 选择路径”重新选择；
3. 点击“启动原神并注入”：若未检测到正在运行的游戏进程，用 `CreateProcessW` 以游戏目录为工作目录启动所选 exe，
   等待其初始化后再注入；若游戏已在运行，则直接注入现有进程；
4. 通过 `VirtualAllocEx + WriteProcessMemory + CreateRemoteThread(LoadLibraryW)` 注入同目录的 `UnlockerIsland.dll`；
5. 提供“解除帧率限制”（默认 240 FPS）、“解除视野限制”（默认 FOV 65）和附加功能选项，支持“应用选项”；
6. 支持“卸载模块”（远程 `FreeLibrary`，DLL 的 `DllMain(DETACH)` 会恢复 Hook 并将 `View.State` 置为 `Stopped`）。

<a id="build"></a>
### 5.2 构建与测试

| 脚本 | 作用 |
| --- | --- |
| `build.bat` | 编译原生 DLL |
| `build_injector.bat` | 同时构建精简版与完整版单文件 EXE。仅在 DLL 不存在时才自动调用 `build.bat`；完整版需要 `runtime\` 下已放好两份安装程序 |
| `build_winui.bat` | 供其他脚本调用，依赖已初始化的 x64 MSVC 环境 |
| `test_winui.bat` | 编译并运行独立测试，输出 `build\WinUiSmoke.exe` |

若安装位置与脚本默认值不同，请核对两个构建入口中的 `VS_ENV` 和测试脚本中的 `vcvars64.bat` 路径。若修改了原生模块源码，需要先重新构建该模块，以免沿用旧产物。


使用 MSVC x64、C++20 和包含 `cppwinrt.exe` 的 Windows SDK（已验证 10.0.26100.0）。
`build_winui.bat` 优先使用本机 NuGet 缓存，缺包时需要 .NET SDK 和可访问的 NuGet 源以还原 `src\WinUI\Packages.proj`。
应用本身使用原生 C++。在项目根目录执行以下命令进行构建。

```bat
build_injector.bat
```

此版本采用[非打包、依赖框架的部署方式](https://learn.microsoft.com/zh-cn/windows/apps/windows-app-sdk/deploy-unpackaged-apps)。
精简版运行端需要已安装 [Windows App Runtime 1.8 x64](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/downloads-archive#windows-app-sdk-18) 与 Visual C++ x64 运行库；
完整版在启动时自动检测并静默安装内嵌的两份运行库安装程序。
`Microsoft.WindowsAppRuntime.Bootstrap.dll`、界面资源和 `UnlockerIsland.dll` 都已嵌入 EXE：启动时先由 `LoadBootstrapModule` 把（外部优先，否则内嵌的）
Bootstrap DLL 释放到 `%TEMP%\UnlockerIslandInjector\` 并 `LoadLibraryW`，随后 `MddBootstrapInitialize` 通过 `/DELAYLOAD` 复用已加载模块。
`runtime\vc_redist.x64.exe` 和 `runtime\WindowsAppRuntimeInstall-x64.exe`（均为微软签名，即原完整版附带的两份安装程序）只在构建完整版时被 `rc.exe` 嵌入；缺失时脚本会跳过完整版构建。

执行 `test_winui.bat` 可编译并运行独立的非管理员界面测试。它使用模拟数据检查导航、主题、开关、输入校验、按钮和关闭回调，
不读取或写入用户配置，也不启动游戏。执行 `test_winui.bat --build-only` 只编译测试窗口。

原有的 `build\UnlockerIsland.dll` 仍作为 RCDATA 资源嵌入 EXE（ID 100，`src\Injector.rc`）。现有查找顺序如下。
1. exe 同目录的 `UnlockerIsland.dll`（便于单独更新 DLL）；
2. 当前工作目录 / 上一级目录的 `UnlockerIsland.dll`；
3. 以上都不存在时，从 exe 内嵌资源释放到 `%TEMP%\UnlockerIslandInjector\UnlockerIsland.dll`（若被占用则用带 PID/时间的唯一文件名）并注入该文件。

### 5.3 状态与限制

“运行状态”页每 500 毫秒刷新一次，显示会话、模块状态和当前选项。未连接时显示“未注入”。状态详情可能包含 UID 和本机信息，分享截图前请遮盖个人信息。

| 状态 | 含义 |
| --- | --- |
| `None` | 尚未初始化 |
| `Started` | 模块报告已启动，不代表全部功能均已验证 |
| `Stopped` | 模块报告已停止 |
| `Error` | 初始化失败，可能与版本不匹配有关 |

注意事项：

- 若 `Snap.Hutao` 正在运行，它可能同时托管同一共享内存并每 500ms 覆盖选项，导致两边互相覆盖。
  注入器会检测并警告，建议先关闭 Snap Hutao（或使用其自带的解锁设置）。
- 注入器会在目标进程里查找任意名称包含 `UnlockerIsland` 的已加载模块；若发现已加载则不再重复注入，只更新共享内存选项。
- 本注入器使用标准 Win32 远程线程注入，未做任何反作弊规避；在线游戏可能检测/阻止此类注入，请自行评估风险。
- 重建 DLL 仅在安全替身进程上做过注入/卸载冒烟验证，尚未在真实游戏进程中验证签名解析与 Hook 行为。
