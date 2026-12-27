# Atrium Desktop Fork — AI 交接说明

> 这份文件写给**接手本仓库的 AI**。读完它你应当能独立完成：定位代码、遵守约定、发版、部署、排障。
> 更细的领域知识在 [`AI_COLLABORATION.md`](AI_COLLABORATION.md)（**必读**）与 `docs/` 下 5 篇文档里。本文不重复它们，只补交接必需的状态、环境与陷阱。

最后更新：2026-12-09

---

## 1. 这是什么

`isgpt6/atrium-desktop` 是上游 `wynter-yaxley/atrium-desktop` 的 **fork**。Atrium 是一个 Windows 桌面状态栏工具（C++ 原生 + C# 设置界面）。

本 fork 在保留上游全部功能的前提下，加了 4 批定制（见 §4），并已于 2026-12-17 同步上游 v3.3.0。**这是单人自用项目**，不是面向公众的产品：不需要严格的语义化版本仪式，但版本号规则必须守，否则内置更新检查会把用户引向错误版本。

| 项 | 值 |
| --- | --- |
| 仓库 | `https://github.com/isgpt6/atrium-desktop` |
| 默认分支 | `main` |
| 上游 | `https://github.com/wynter-yaxley/atrium-desktop`（远程名 `upstream`） |
| 许可证 | MIT（注意 §7 的 GPL 边界） |
| 使用者 | 仅 owner 一人，本机部署 |

---

## 2. 本地环境

| 项 | 值 |
| --- | --- |
| 工作副本 | `D:\桌面美化\_src\atrium-desktop` |
| 已部署程序 | `D:\桌面美化\Atrium\` |
| 重装前备份 | `D:\桌面美化\_backup_atrium_20261209\` |
| 发布包留档 | `D:\桌面美化\Atrium-3.2.2-win-x64.zip` |
| 本地工具 | `D:\桌面美化\_tools\clang-format.exe`（19.1.5，`verify-local.ps1` 自动探测） |
| 网络代理 | `socks5h://127.0.0.1:10808`（访问 GitHub API / 下载 Release **必须**走它） |

### 环境限制（重要，会让你误判）

- **本机没有 PowerShell 7（`pwsh`）**，只有 Windows PowerShell 5.1。所以 `tools/lint.ps1` 在本地**从未真正跑通过**。不要声称"本地 lint 已过"——本地只能做编译与手工验证。
- 所以**任何门禁结论都必须以 GitHub Actions 的结果为准**，本地跑通不能替代。CI 记录绑定 commit SHA，本地结果没有这个绑定。
- 拉取 GitHub API 用 `git credential fill` 取 token，避免明文：

```bash
TOKEN=$(printf "protocol=https\nhost=github.com\n\n" | git credential fill 2>/dev/null | grep '^password=' | cut -d= -f2)
curl -s -x socks5h://127.0.0.1:10808 -H "Authorization: Bearer $TOKEN" \
  "https://api.github.com/repos/isgpt6/atrium-desktop/actions/runs?per_page=5"
```

- **不要用高频轮询等 CI**。owner 明确反感后台死循环轮询；用单次查询，或隔 3~5 分钟查一次。

---

## 3. 当前状态快照

| 项 | 状态 |
| --- | --- |
| HEAD | `9ee5ad3`（2026-12-27：lint/tidy 清理完成，已推 origin/main 且 CI 全绿；下文 docs 提交仅更新记录） |
| 版本号 | `3.4.1`（上游 v3.4.0 → 本 fork 3.4.x；ci-gate 绿，SettingsChecks 189 键 / 1133 差分、LocalizationChecks、893 原生测试全过） |
| 正式 Release | `v3.4.1`（2026-12-27 发布，Latest，非 pre-release：`Atrium-3.4.1-win-x64.zip`、`Atrium-3.4.1-symbols-win-x64.zip`、`SHA256SUMS.txt`）；`3.3.1` 未单独发布，内容随 `3.4.1` 发布；`v3.3.0`/`v3.3.2` 标记 pre-release 作废 |
| 历史正式版 | `v3.2.1`（性能优化）、`v3.2.2`、`v3.2.3`（EncoDeck 弹窗） |
| 部署状态 | `D:\桌面美化\Atrium\` 已部署 3.4.1 最终版（Atrium.exe / AtriumIndexer.exe / Settings 3.4.1+9ee5ad3 + locales），2026-12-27 14:37 启动正常，设置窗口可打开；部署前备份在 `D:\桌面美化\_backup_atrium_before_upstream_341\` |
| CI | 2026-12-27 `ci-gate` 绿（build-and-test 893/893，lint 通过）；曾遇 `BarShutdownTest.SharedShutdownDeadline` 偶发计时抖动，重跑通过 |

> 2026-12-27 收尾修复（使 CI 首次转绿）：补齐 7 个截图文案本地化键（zh-Hans/ru/tr）；schema 补 `menuBarTitle`/`hideDesktop`/`desktopWhitelist`/`screenshotDwellMs` 并把 `version` 升到 3、默认 `menuBarItems` 含 `screenshot`；C# `BarSettings.CurrentVersion` 同步为 3 并移植 pre-v3 的截屏迁移；`docs/SETTINGS-PROTOCOL.md` 补齐三键与相机条目；clang-format/行宽/tidy 清理（`ShowWindowAsync`、`sleep_for`、`std::numbers::pi_v`、`emplace_back`、拆分 `RaiseByMinimizeRestore`、删除未用的 `FindExistingSettingsWindow`）。发布包本地以 `verify-package.ps1 -SmokeStart` 预检通过。

> `3.4.1` 合并要点：上游新功能（`WidgetKind::WeatherCalendar`、歌词、VPN、图标包、侧边栏 Sidebar=20 / 应用图标 App icons=21 设置页、`SetMenuGpu`/`menuSamplesNetwork`）全部吸收；fork 消息号顺延为 `WM_APP+35..37`（`WM_PERIPHERAL_BATTERIES`/`WM_EARBUDS`/`WM_PREVIEW_EARBUDS`，避让上游 32..34）；Desktop 设置页索引改为 **22**，`SettingsPageIndex` 与 `PageFromArgs` 同步；`kStacksKey` 改由上游 `drop_paths.h` 提供（`bar.h` 不再重复定义）；`DesktopWidgets::SetOnRight` 随上游移除 `onRight_` 删除。已知：`PrivilegeLifecycleTest.PipeAndMutexAcls` 本机失败，但该测试与 `process_integrity.cpp` 与上游逐字一致（疑为 Win11 24H2 命名管道 DACL 行为），非合并引入。

> `v3.3.0` / `v3.3.2` 的来历：本 fork 早期自行升了次版本号，违反了"前两位跟上游"的规则。处置方式是**不重写历史**，把两个 Release 标 pre-release，把代码并进 `3.2.2`。**不要再删 tag 或改 tag 指向**，已发布的号只增不减。

---

## 4. 已落地的定制（同步上游时逐项保住）

1. **深度性能优化** — AVX2 / LTO-data 编译选项、零分配栏位 diff、时钟缓存。清单在 `AI_COLLABORATION.md` §2.1。上游 v3.3.0 已自带时钟缓存（`bar_render.cpp` 的 `ClockCache`）与后台图标工作线程（`TaskIconWorker`），按"上游已吸收以更清晰者为准"取了上游实现；AVX2 编译选项与 fork 的内容键缓存仍是本 fork 独有。
2. **自更新源切换** — 3 处 URL 指向 `isgpt6/atrium-desktop`，不是上游。同步时务必核查（2026-12-17 已核查 ✓）。
3. **外接显示器亮度（DDC/CI）** — **已退役**：上游 v3.3.0 原生提供每显示器亮度（「显示器」页，内置屏 WMI + 外接屏 DDC/CI），fork 的 `ddc_brightness` 平行实现于 2026-12-17 同步时删除，避免重复滑条与 I2C 争用。不要再恢复。
4. **OPPO 蓝牙耳机模块** — §2.4。纯矢量绘制、`ATRIUM_EARBUDS_TRACE=1` 抓包、`ATRIUM_EARBUDS_DEMO=1` 假数据调试。机型常量已从真机抓包确认（降噪 `0` 关 / `5` 降噪 / `2` 通透），仅剩 `ParseWear` 一处 `stage0-air4pro:` 占位。2026-12-17 起：入耳胶囊已作为任务栏布局条目入库（`db566ba`），开盖卡片 / 胶囊 / 面板 / 设置页预览全套保留。
5. **设置窗口前台激活修复（`220c51e`）** — 见 §8。2026-12-27 同步 v3.4.0 后合并为 `ActivateExistingSettingsWindow(exe, page, widget, addFrom)`：优先同 exe 窗口、其次任意 `Atrium.Settings.Window`，`AllowSetForegroundWindow(pid)` → `ActivateSettingsWindow`（BringWindowToTop/SetForegroundWindow/最小化恢复）→ `PostMessageW(kOpenPageMessage, pageIndex, WidgetTarget)`；冷启动走 `CreateProcessW` 直启（保留 `AllowSetForegroundWindow(ASFW_ANY)` 与 `--add-from/--widget` 参数）。
6. **外设电量** — 数据层（`bluetooth_batteries` 融合 2.4 GHz HID，`hid_batteries`）保留；桌面「外设电量」小组件保留，但 `Peripherals`  kind 现在直接用上游 `PaintBluetooth` 的面绘制（与蓝牙小组件同一视觉），设置画廊的独立「外设」预览已删（`fe129d6`）；控制中心的外设顶栏随 v3.3.0 重做退役（上游蓝牙页原生显示电量）。
7. **菜单栏截图按钮（`291b55f`）** — 菜单栏右侧新增相机条目，点击后让 Atrium 短暂出现在截图/录屏里（几秒后自动恢复隐藏）。**背景**：Atrium 用 `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)` 把自己排除出截图，DXGI Desktop Duplication 不可用（`0x887A0002`，混合显卡独显直连的 DXGI 枚举怪象）时会回退到 Windows.Graphics.Capture，导致所有截图工具都看不到 Atrium。**实现**：新增运行时「截图模式」`SetScreenshotVisible`（`render/capture.h/.cpp`），与既有 `debugCapturable` 做「或」；经 `CaptureSourceChanged` 会话重建触发 `ShowOwnWindowsToCapture` 强制窗口可见 + 玻璃背景 `freeze`（避免采样自己）；菜单栏 `#screenshot` 条目（`Icon::Camera`）+ `onScreenshot` 回调 → 进截图模式 → 唤起 `ms-screenclip:` → `kScreenshotTimer` 到期 `EndScreenshot`。**时长**：`screenshotDwellMs` 设置项（默认 10s，clamp 3–60s），设置页 System 下拉（5/10/15/30s）。**迁移**：`kVersion` 2→3，pre-3 的 settings.json 因 `menuBarItems` 显式列出条目而缺 `screenshot`，读取时一次性补入（用户之后删了则保持删除）。**同步冲突点**：上游 `90ffb5b`、`7dc8f41`、`cf93578` 也改了 `capture.cpp`/`bar_render.cpp` 附近，merge 时这两处有小范围冲突，需手动核对「截图模式」的 `freeze` 与 `CaptureSourceChanged` 逻辑是否仍成立。
8. **隐藏桌面（`032faeb`）** — `hideDesktop` 开关隐藏桌面图标窗口（`SysListView32`），白名单 `desktopWhitelist` 里的项目由专用 organizer 保持可见；图标位置原样不动，关闭或退出 Atrium 即恢复。另附带一个前台窗口修复（taskbar 点击在 `SetForegroundWindow`/`SwitchToThisWindow` 都被拒时回退到 minimize-then-restore）。
9. **菜单栏左侧标题（`ab79f1f`）** — `menuBarTitle` 在菜单栏最左端（macOS 苹果菜单位置）显示自定义文字，点击打开设置；`NormalizeMenuBarTitle` 规范化（去首尾空白、连续空白并为一个、最多 20 字符、空回 `Atrium`），设置页可编辑、预览随键实时刷新。

> 注：7/8/9 三项的 `settings.h`/`settings.cpp` 字段（`screenshotDwellMs`、`hideDesktop`/`desktopWhitelist`、`menuBarTitle`）因三功能共用该文件，统一随 `291b55f`（截图）提交。

---

## 5. 版本号规则（铁律）

**前两位跟上游，第三位记自己的功能。**

| 位 | 取值 |
| --- | --- |
| 主.次 `X.Y` | 上游最新 release 的 `X.Y`（上游 `v3.2.0` → 本 fork 一律 `3.2.x`） |
| 修订 `Z` | 每加一个功能 +1，从 1 起 |

改号时 **5 个文件 / 8 处**必须同步，`release.yml` 会与 tag `vX.Y.Z` 强制比对，漏一处发不出去：

| 文件 | 处数 | 位置 |
| --- | --- | --- |
| `native/CMakeLists.txt` | 1 | `project(... VERSION X.Y.Z ...)` |
| `native/core/core.rc` | 4 | `FILEVERSION`、`PRODUCTVERSION`、`FileVersion`、`ProductVersion` |
| `native/core/core.manifest` | 1 | `assemblyIdentity version="X.Y.Z.0"` |
| `settings/Atrium.Settings/app.manifest` | 1 | `assemblyIdentity version="X.Y.Z.0"` |
| `settings/Atrium.Settings/Atrium.Settings.csproj` | 1 | `<Version>` |

纯修复 / 文档 / CI 改动**不单独占号**，并进下一个功能版本。

---

## 6. CI/CD 约定

- `build.yml` 在 **GitHub 托管的 `windows-2022`** 上跑（`lint` job 在 `ubuntu-latest`）。本地不跑构建。
- **推送按差异分档**：`tools/ci/classify-changes.ps1` 按变更文件决定跑什么。纯文档提交（`docs/`、根目录 `*.md`）**不触发任何构建**——改文档可以直接推，不用等 CI。
- **tag 重推会取消正在跑的同类运行**（`cancel-in-progress: true`）。
- **发版流程**：`release.yml` 先由 `verify-main` 确认该 commit 在 main 上 `ci-gate` 已绿，再以 `package_only: true` 调用 `build.yml`（跳过 lint/ASan/Debug，保留 488+ 原生测试与打包冒烟）。约 20 分钟。
- **`release.yml` 的 Release 是公开的**：步骤名叫 `Create draft release`，但命令里**没有 `--draft`**。别被步骤名误导（我已因此误判过一次）。

### build-and-test 的两个慢步骤

| 步骤 | 干什么 | 耗时 |
| --- | --- | --- |
| `Test updater and package scripts` | 串行跑 `update.tests.ps1`(624 行) / `uninstall.tests.ps1`(489 行) / `verify-package.tests.ps1`(727 行)，用 `csc.exe` 编译 stub 伪造安装目录，模拟更新/卸载/校验失败 | 10~15 分钟 |
| `Verify packaged portable zip` | `verify-package.ps1 -SmokeStart`，真启动程序，UI Automation 点开关、保存、读 `settings.json`、走管道校验、关窗、单实例、**模拟点托盘** | 3~8 分钟 |

---

## 7. Lint 铁律（改代码前必看）

| 类型 | 要求 |
| --- | --- |
| `.cpp` `.h` `.hlsl` `.cs` `.xaml` `.md` `.yml` `.json` | UTF-8 **无 BOM** + **LF** |
| `.ps1` `.sln` | UTF-8 **带 BOM** + **CRLF**（`Update.ps1`/`Uninstall.ps1` 强制） |
| 缩进 | 禁止 Tab；代码文件禁止双空行 |
| 行宽 | ≤ 160 列 |
| C++ 复杂度 | 认知复杂度 ≤ 40，语句数 ≤ 180（`tools/lint-baseline.json` 为 `{}`，没有豁免） |
| 注释 | 禁止 `TODO` / `FIXME` / `XXX` / `HACK`。占位只能写成 `stage0-air4pro:` 这种纯标记 |

`clang-format` 用 `AlignAfterOpenBracket: Align`，多行条件与聚合初始化超长时要拆短行或抽方法。

### GPL 边界（合规，别踩）

耳机模块的**协议**移植自 EncoDeck（GPL-3.0）的协议文档，用 C++ 重写。**绝不复制其 `.cs` 源码、二进制或图片素材**，否则会污染本仓库的 MIT 许可。

> 待办：`NOTICE` 文件尚未落地，需要补一份出处与许可声明。

---

## 8. 最近一次改动：设置窗口激活（`220c51e`）

**症状**：已有设置窗口时，从系统托盘点击"设置"没反应。

**根因**：过渡进程调 `SetForegroundWindow` 时，被 Windows 前台锁静默拒绝（不是崩溃，也不是窗口没创建——窗口确实恢复了，只是停在后台）。用高频轮询才抓到那个过渡进程 PID。

**修法**（`settings/Atrium.Settings/App.xaml.cs`）：先 `ShowWindow(other, SW_RESTORE)`，再 `AttachThreadInput` 挂到当前前台线程上再 `SetForegroundWindow`，最后解除挂接。

```csharp
ShowWindow(other, 9 /* SW_RESTORE */);
uint fgThread = GetWindowThreadProcessId(GetForegroundWindow(), out _);
AttachThreadInput(GetCurrentThreadId(), fgThread, true);
SetForegroundWindow(other);
AttachThreadInput(GetCurrentThreadId(), fgThread, false);
```

**注意**：CI 的托盘冒烟只断言"Settings 进程被拉起、窗口存在、能关闭"，**不断言窗口是否到了前台**。所以 CI 绿 ≠ 这个 bug 修好了，必须人工点一次托盘验证。

---

## 9. 本机环境坑（换人会重踩）

1. **开机自启写不进 `HKCU\Run`**：联想电脑管家会拦截写入，`HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 会保持为空，且**不报错**。重装后需要用户手动添加，或先退出管家。
2. **重装会清空用户配置**：`%LOCALAPPDATA%` 下的设置被清掉。备份在 `D:\桌面美化\_backup_atrium_20261209\`（旧安装 202 MB + LocalAppData 412 KB），需要时从那里还原。
3. **桌面优化相关脚本**：`D:\桌面美化\Apply-HostOptimization.ps1`（GPU 首选项锁定）、`D:\桌面美化\Monitor-Atrium.ps1`（性能/资源/管道延迟审计）。
4. **v3.3.0 合并教训（2026-12-17）**：
   - **自动合并会静默丢掉上游的行**：本次丢了 `desktop_widgets.h` 的 `bluetooth_` 成员声明（C++ 编译期才暴露）。以后合并完，对每个双方都改过的文件跑 `git diff upstream/main -- <file>`，确认差异只剩 fork 有意的增量。
   - `build-tests.bat` 曾硬编码旧机器的 scratch 路径，本地永远跑不到测试；已改为按脚本自身位置取仓库根（`%~dp0..`，注意只有一级 `..`）。
   - 改耳机轮询周期（`earbuds_config.h` 的 `poll`）必须同步 `earbuds_protocol.cpp` 的 `AsksAgainOnlyWhenThePollIsDue`：ee2c9db 把 30s 改 3s 时没动测试，坏了整整一周才被发现。

---

## 10. 待办（按优先级）

| # | 事项 | 说明 |
| --- | --- | --- |
| 1 | 确认 `25a2b8c` 的 CI 结论 | run `49993182944`（build）与 `49993182975`（codeql），2026-12-17 14:34 触发；本次合并 500+ 文件，tidy 耗时会长 |
| 2 | 用户目视确认 3.3.1 新界面 | 入耳胶囊（148 宽 / L-R 标签）、Spotlight、新控制中心（行式模块、显示器页亮度）、触控；确认后推 tag `v3.3.1` 走 release 工作流 |
| 3 | 人工验证托盘激活 | CI 不覆盖前台断言，必须手动点一次（220c51e 的修复已并入上游新函数，需重验） |
| 4 | README 缺耳机面板截图 | 有 `ATRIUM_EARBUDS_DEMO=1` 可造图 |
| 5 | 开机自启需用户手动加 Run 项 | 见 §9.1 |
| 6 | `AtriumIndexer` 服务按需安装 | 仅在用户开启 Spotlight「增强搜索」时由更新程序提权安装；手动部署只放了 exe |

---

## 11. 我曾犯的误判（省你时间）

| 误判 | 事实 |
| --- | --- |
| "lint 慢是因为缓存 key 用全树哈希" | 错。真因是**变更文件数**：合并带进 59 个文件 → 44 分钟；只改 3 个文件 → 6.2 分钟。缓存 key 改动只是次要因素 |
| "Release 是草稿" | 错。照步骤名推断的，命令里没有 `--draft`，实际公开 |
| "本地跑通就等于 CI 会过" | 错。本地没有 `pwsh`，`lint.ps1` 根本没跑过；且 CI 结论绑定 SHA |

---

## 12. 常用操作

```bash
# 查最近几次 CI 运行
curl -s -x socks5h://127.0.0.1:10808 -H "Authorization: Bearer $TOKEN" \
  "https://api.github.com/repos/isgpt6/atrium-desktop/actions/runs?per_page=5" \
  | python -c "import json,sys;[print(r['id'],r['status'],r['conclusion'],r['head_sha'][:7],r['name']) for r in json.load(sys.stdin)['workflow_runs']]"

# 查某个 run 的 job/步骤进度
curl -s -x socks5h://127.0.0.1:10808 -H "Authorization: Bearer $TOKEN" \
  "https://api.github.com/repos/isgpt6/atrium-desktop/actions/runs/<RUN_ID>/jobs?per_page=100"

# 核对 Release 的 pre-release 标记
curl -s -x socks5h://127.0.0.1:10808 -H "Authorization: Bearer $TOKEN" \
  "https://api.github.com/repos/isgpt6/atrium-desktop/releases?per_page=10"
```

**发版**：改 8 处版本号 → 更新 `CHANGELOG.md` → 推 `main` → 等 `ci-gate` 绿 → 打 tag `vX.Y.Z` 并推 → 等 `release` 工作流。

**部署**：下载 Release zip + `SHA256SUMS.txt` 校验 → 解压覆盖 `D:\桌面美化\Atrium\` → 跑 `Monitor-Atrium.ps1` 做健康检查。重装前先备份 `%LOCALAPPDATA%` 下的 Atrium 配置。

---

## 13. 沟通约定

- owner 用中文，偏好**先给结论再给依据**，不接受未经验证的推断。
- 结论错了他会直接指出，**立即承认并更正**，不要辩解。
- 他反感"卡住不动"的体验：长任务要主动说明当前在做什么、大概还要多久。
- 他不要求这个项目走完整 release 仪式（自用），但**版本号规则和 CI 门禁不能松**。
