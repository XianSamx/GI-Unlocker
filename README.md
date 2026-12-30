# GI-Unlocker

本项目包含 **Windows x64 桌面应用** 和 **原生 C++ 模块**。桌面应用使用 Windows App SDK 1.8 和 C++/WinRT，提供独立的设置窗口。

> **权限与风险**　正式程序请求管理员权限，会修改游戏进程内存。在线游戏可能阻止这类操作或对账号采取限制。项目仅用于研究与互操作性学习。真实游戏环境下的兼容性尚未验证。只检查界面时可使用普通权限的模拟测试。

[版本选择](#packages) · [配置与默认值](#settings) · [构建与测试](#build) · [常见问题](#faq)

<a id="packages"></a>
## 版本选择

两个版本均为**单文件 EXE**，点击即可运行，无需解压或携带额外 DLL。

| 版本 | 当前大小 | 适用情况 |
| --- | ---: | --- |
| [精简版](dist/GI-Unlocker-x64.exe) | 1.05 MiB | 已安装 Windows App Runtime 1.8 x64 和 Visual C++ v14 x64 |
| [完整版](dist/GI-Unlocker-x64-WithRuntime.exe) | 120.97 MiB | 新电脑、离线环境或不确定是否已安装依赖；首次运行自动安装缺失运行库 |

两个 EXE 都内嵌了桌面应用本体、WinUI 界面资源、`Microsoft.WindowsAppRuntime.Bootstrap.dll`（启动时释放到 `%TEMP%\GI-Unlocker\` 并动态加载）和原生注入模块 `GI-Unlocker.dll`。发布文件不含个人配置、游戏文件、源码或测试程序。

完整版额外内嵌了两个微软签名的运行库安装程序（`vc_redist.x64.exe` 与 `WindowsAppRuntimeInstall-x64.exe`，1.8.12）。启动时先检测 Windows App Runtime 1.8 x64；缺失时会弹出提示并**自动静默安装**（约 1–3 分钟），完成后直接进入主界面，无需手动解压或双击安装程序。

微软参考资料：[Windows App Runtime 1.8 版本归档](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/downloads-archive#windows-app-sdk-18) · [Visual C++ 运行库](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist)

<details>
<summary>校验当前 EXE 的 SHA-256</summary>

在项目根目录的 PowerShell 中执行 `Get-FileHash -Algorithm SHA256 -Path .\dist\*.exe`。以下值仅对应当前两份 EXE，重新编译后需要更新。

| 文件 | SHA-256 |
| --- | --- |
| `GI-Unlocker-x64.exe` | `FE68FA735CF5B7D50897D5180CCD98128418EA2BE3F8EEC25085588BE158B380` |
| `GI-Unlocker-x64-WithRuntime.exe` | `5966A36A4074EAA44FBF415206848D9E842A572CDAB70233D25FC576B82468A4` |

</details>

<a id="settings"></a>
## 配置与默认值

在 **常规 → 外观 → 应用主题** 选择跟随系统、浅色或深色，即时预览，正常关闭窗口时保存。默认跟随系统。

配置文件为 `%APPDATA%\GI-Unlocker\config.ini`。可在资源管理器地址栏输入 `%APPDATA%\GI-Unlocker` 打开配置目录。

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
| 找不到发布 EXE | `dist/` 存放本次发布的两份单文件 EXE。编译脚本生成 `build/GI-Unlocker.exe`（精简版）和 `build/GI-Unlocker-WithRuntime.exe`（完整版）。 |

## 验证范围

独立界面测试曾连续三次通过，覆盖五个页面、主题切换、开关、快捷键、数值边界、状态显示和关闭回调。两份 EXE 已核对内嵌资源（`GI-Unlocker.dll`、Bootstrap DLL、两份安装程序）哈希与管理员清单，并在空目录下实测单文件启动。未在全新系统上验证运行库自动安装，也未在真实游戏进程中验证业务功能。
