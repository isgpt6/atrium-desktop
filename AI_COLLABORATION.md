# Atrium Desktop — Fork 协作与深度优化说明（AI / 开发者必读）

本文件用于向后续接手的 AI 编程助手或开发者说明 **`isgpt6/atrium-desktop`** 相比上游 **`wynter-yaxley/atrium-desktop`** 的全部定制改造、性能架构优化、CI/CD 快速构建规则以及上游同步升级的标准流程，避免在后续合并上游更新或重构时误删优化或破坏构建流水线。

---

## 1. 仓库定位与目标运行环境

- **上游仓库**：`https://github.com/wynter-yaxley/atrium-desktop`
- **当前 Fork**：`https://github.com/isgpt6/atrium-desktop`（独立承载定制优化与自动更新发布）
- **目标硬件与系统画像**：
  - **OS**：Windows 11 24H2（64 位）
  - **CPU**：13th Gen Intel Core i5-13500H（12 核 16 线程，支持 AVX2）
  - **内存**：16 GB DDR5-5600（2 × 8 GB）
  - **GPU**：NVIDIA GeForce RTX 4050 Laptop GPU + 核显混合/独显直连扫描输出
  - **本地部署路径**：`D:\桌面美化\Atrium`（个人数据位于 `%LOCALAPPDATA%\Atrium`）
  - **本地构建与验证工具**：已安装 **Visual Studio 2022 BuildTools**（含 `cmake.exe`、`ninja.exe`、`MSBuild.exe`，`.tools/build-tests.bat` 与 `.tools/verify-local.bat` 可直接在本地完成 Release 编译、490+ 原生单测、格式化与文本/版本规则自检）；`.NET 10 SDK` 与完整 `clang-tidy 19` 仍由 GitHub Actions 兜底执行，本地拉取 Releases 时如需加速可通过系统代理（如 `127.0.0.1:10808`）。

---

## 2. 本 Fork 已落地的核心定制与深度优化（同步上游时务必保留）

### 2.1 深度性能优化清单

1. **任务窗口识别后台化与 PID 缓存**
   - **改动文件**：`native/core/shell/task_model.h`、`native/core/shell/task_model.cpp`、`native/core/shell/task_model_windows.cpp`、`native/core/shell/task_model_icons.cpp`
   - **设计要点**：
     - UI 线程的 `Rescan()` 不再同步阻塞执行重型 Shell 查询，而是先调用轻量级 `SeedTaskWinInfoFast(...)`，配合单次扫描内的 `ProcessIdentitySeed` PID 缓存快速分组。
     - 耗时的 `ComputeTaskWinInfo(...)`（Shell PropertyStore、UWP 子窗口枚举、启动器链回溯）通过 `TaskIconWorker::RequestIdentity` / `RunIdentityJob` / `TakeIdentities` 移交后台工作线程，完成后再安全合并回 `TaskModel::Impl::OnReady()`。

2. **合成器时钟同步与空转降频**
   - **改动文件**：`native/core/bar_render.cpp`
   - **设计要点**：
     - `WaitNextRenderTick` 在 `paced || readback` 时优先调用 `DCompositionWaitForCompositorClock` 与 DWM 刷新节奏对齐；无合成器时钟时的回退等待放宽至 `6 / 10 / 12 ms`，消除 3 ms 轮询导致的无效 CPU 唤醒。
     - 缓存 `cachedContentKey`（`keyGen` / `keyText` / `keyDark` / `keyDarkIcons`），避免每帧重复构造内容键字符串。

3. **零堆分配可见性比对与时钟格式缓存**
   - **改动文件**：`native/core/bar.cpp`
   - **设计要点**：
     - `Bar::SetItems` 用零分配 `sameVisible(...)` 直接比较 `TaskItem` 关键字段，替代原先逐项拼接 `std::wstring` 签名。
     - `Bar::ClockStrings` 增加线程安全的 `ClockCache`（含 `Matches(...)` 辅助方法），按分钟/秒与 5 秒区域变化窗口缓存 `GetTimeFormatEx` / `GetDateFormatEx` 结果。

4. **系统状态后台 COM 代理复用与热路径优化**
   - **改动文件**：`native/core/shell/system_status.cpp`、`native/core/app_runtime.cpp`、`native/core/shell/tray_model.cpp`
   - **设计要点**：
     - `SystemStatusReader::Run()` 持有 `StatusComCache`，跨 3 秒轮询周期复用 `IMMDeviceEnumerator` 与 `INetworkListManager`（包含 `RPC_E_DISCONNECTED` / `RPC_S_SERVER_UNAVAILABLE` 断连自恢复）。
     - 拆分 `ReadNlmConnections` 与 `ReadGlobalNlmNetwork`（保持认知复杂度 `<= 40`），仅在缺失或状态提升时通过 `netName()` 按需调用 COM `GetNetwork()`。
     - `RecordGames()` 增加 `lookedPids` 去重；`RunningPrograms()` 将 `std::map<DWORD, std::wstring>` 改为 `std::unordered_map`（预留 256 桶）。

5. **针对当前 CPU 的编译优化**
   - **改动文件**：`native/CMakeLists.txt`
   - **设计要点**：非 ASan 的 `Release` C++ 构建追加 `/arch:AVX2;/Gw;/GF;/Oi`，配合既有 `/GL` 与 `/OPT:REF;/OPT:ICF` 优化指令吞吐与二进制体积。

---

### 2.2 自更新源切换与版本一致性约束

以下位置均已指向 `isgpt6/atrium-desktop`，**不可恢复成上游仓库地址**，否则用户开启 `autoUpdate: true` 后会拉回原版覆盖优化：
- `native/core/shell/update_checker.cpp`（`kLatest`）
- `settings/Atrium.Settings/ReleaseInfo.cs`（`FetchLatestAsync`）
- `settings/Atrium.Settings/MainWindow.Updates.cs`（`ReleaseNotesLink`）

发版工作流 `.github/workflows/release.yml` 强制校验以下 **5 个文件 / 8 处版本号** 与标签 `vX.Y.Z` 完全一致：
1. `native/CMakeLists.txt`（`project(atrium_native VERSION X.Y.Z ...)`）
2. `settings/Atrium.Settings/Atrium.Settings.csproj`（`<Version>X.Y.Z</Version>`）
3. `native/core/core.manifest`（`version="X.Y.Z.0"`）
4. `settings/Atrium.Settings/app.manifest`（`version="X.Y.Z.0"`）
5. `native/core/core.rc`（`FILEVERSION`、`PRODUCTVERSION`、`FileVersion`、`ProductVersion`）

此外，`.github/workflows/release.yml` 已移除 `--draft`，打标签通过测试后直接发布公开 Release，确保 `releases/latest` 接口可被客户端自动检测。

### 2.3 外接显示器亮度（DDC/CI）—— 已退役（2026-12-17）

> **状态**：上游 v3.3.0 原生提供每显示器亮度（控制中心「显示器」页：内置屏 WMI、外接屏 DDC/CI、主滑块调全部、不支持的屏标「不可调节」），功能覆盖且超过本节实现。同步 v3.3.0 时 fork 的 `ddc_brightness.{h,cpp}`、控制中心滑条集成与对应单测已删除，**不要再恢复**——两套 DDC 实现并存会造成重复滑条并争用 I2C 总线。以下内容仅存档。

控制中心的亮度滑条原本只走 WMI（`WmiMonitorBrightness`），只触得到笔记本内置屏；合盖或「仅第二屏幕」时，拖动它调的是没人看的那块屏。外接屏的亮度是 DDC/CI 的 VCP `0x10` 特性，因此为每块应答该特性的屏各加一条滑条，位置在内置屏之下、声音之上，复用同一个 `PaintSlider`，观感与现有完全一致。

- **改动文件**：`native/core/shell/ddc_brightness.{h,cpp}`（新增）、`native/core/ui/control_center.{h,cpp}`、`native/core/ui/control_center_paint.cpp`、`native/tests/ddc_brightness.cpp`（新增）
- **设计要点**：
  - `ListDdcDisplays()` 经 `EnumDisplayMonitors` → `GetPhysicalMonitorsFromHMONITOR` 取物理监视器句柄。虚拟显示器、切到其它输入源、或在自身菜单里关掉 DDC/CI 的屏都不会给出句柄，所以「没插屏就不画、不占高度」由枚举结果天然保证，不需要额外的存在性判断。
  - `dxva2.dll` 运行时 `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)` 动态加载，不新增导入库；`PhysicalMonitor` 按 `PHYSICAL_MONITOR` 布局本地定义，绕开 SDK 头。`GetMonitorInfoW` 的形参是 `LPMONITORINFO`，传 `MONITORINFOEXW*` 必须 `reinterpret_cast`。
  - **绝不轮询**：只在面板打开时读一次，以及 `WM_DISPLAYCHANGE` 时重读。部分显示器应答 VCP 读取时会瞬时闪黑。
  - 写入复用内置屏的「跟随最新值」节流，但 `ddcBusy_` / `ddcPending_` 与内置屏的 `brightBusy_` / `brightPending_` **必须分开**，否则拖外接屏会卡住内置屏的滑条。`SetDdcBrightness()` 写完回读确认（部分屏会量化到档位）。
  - 枚举与写入落在不同 worker 上，`ddc_brightness.cpp` 内部用一把锁串行化：同一面板一次只应答一个请求，争用 I2C 会读到错值。
  - 标题取 EDID 的 `0xFC` 描述符（如 `AOC 24G15`），取不到时回退 `External display`（zh-Hans / ru / tr 三处都要补，`check-localization.ps1` 强制全 key）。
  - **EDID 只能用设备接口名定位**：`EnumDisplayDevicesW` 不加 `EDD_GET_DEVICE_INTERFACE_NAME` 时给出的 `DeviceID` 是兼容 ID 形式（`MONITOR\AOC2415\{class guid}\0001`），拼出的注册表路径 `HKLM\SYSTEM\...\Enum\MONITOR\...` 在本机根本不存在（实际的键在 `Enum\DISPLAY\<硬件ID>\<实例ID>`），于是 EDID 读空、标题永远退化成兜底文案。加该标志后 `DeviceID` 变成 `\\?\DISPLAY#AOC2415#5&37cb5b9b&0&UID4354#{guid}`，由 `MonitorInstancePath()` 拆成 `DISPLAY\AOC2415\5&37cb5b9b&0&UID4354` 才能读到 `Device Parameters\EDID`。该函数有独立单测，不要退回旧写法。
  - **`MainHeight`、`MaxHeight`、`MainShapes`、`PaintMain` 四处必须同步按 `ddc_.size()` 计算**；漏掉 `MaxHeight` 会把玻璃底边裁掉，漏掉 `MainShapes` 会出现没有玻璃的悬空滑条。

### 2.4 OPPO 耳机（Enco Air4 Pro）

> **状态（2026-12-17，随 v3.3.0 同步更新）**：耳机 UI 已不在控制中心——入耳「灵动岛」胶囊是任务栏 `#earbuds` 条目原位展开的布局条目（`db566ba` 入库：`LayoutMetrics.earbudsExtraW`、`kCapsuleW=148`、弹簧 `earbudsCapsuleOpen_`、3 秒停留 + 4 秒再武装冷却）；开盖卡片（`earbuds_card`）、独立面板（`earbuds_panel`）、弹窗类（`earbuds_popup`，历史兼容保留）与设置页预览（`preview-earbuds` 管道操作）全套保留。另：桌面「外设电量」小组件的 `Peripherals` kind 现在直接用上游 `PaintBluetooth` 的面绘制（数据仍来自 fork 的 `bluetooth_batteries`，含 2.4 GHz HID），设置画廊的独立外设预览已删。

控制中心与 Dock 上多了一对耳机：连上才出现，点图标开面板，链路建立时从状态栏右端升起一张 284×184 的卡片。协议移植自 EncoDeck（GPL-3.0）的**协议文档**，用 C++ 重写，不复制其 `.cs`、不引其二进制或图片素材（否则污染 MIT 仓库）。

- **改动文件**：`native/core/shell/earbuds/` 下 `earbuds_frame`、`earbuds_config`、`earbuds_messages`、`earbuds_channel`、`earbuds_fake`、`earbuds_session`、`earbuds_view`、`earbuds_link`、`earbuds_host`；`native/core/ui/earbuds_panel.{h,cpp}`、`earbuds_popup.{h,cpp}`、`control_center*`、`control_layout.h`、`bar*`、`render/bar_extras_painter.*`、`app_runtime.*`、`app_handlers.cpp`、`host_messages.h`、`native/tests/earbuds_protocol.cpp`
- **分层与可测性**（改任何一层前先看清边界）：
  - `earbuds_frame` / `earbuds_messages` / `earbuds_session` 是**纯逻辑**：无 socket、无线程、无时钟。`Session` 只接收「字节 + 现在几点」，吐出「想写什么」。因此整条流程能在单测里跑完。
  - `IByteChannel` 是**拉取式**接口（`Read(buffer, capacity, wait)` 返回 `optional<size_t>`：`nullopt` 表示链路已断、`0` 表示暂无数据）。早期写成推送式回调，会让会话被两个线程同时碰；改成拉取后单线程完成读、写、Tick、发布，会话不需要锁。
  - `earbuds_link` 是唯一碰设备的一层：枚举已配对设备（`GetDeviceSelectorFromPairingState(true)`）→ `GetRfcommServicesForIdAsync` 确认服务 → 从 SDP `0x0004` 解析通道号 → 用 **Winsock `AF_BTH` 原始套接字**（`BTHPROTO_RFCOMM`，地址 = 蓝牙地址 + 通道）连接，收发走 `send` / `recv`。**不要改回 WinRT `StreamSocket`**：它在 RFCOMM 上会报告连接成功，随后约半秒被蓝牙栈关掉（`RPC_E_SERVER_UNAVAILABLE`），表现就是耳机图标反复闪烁；原始套接字能长连接（实测 142 秒零断连）。`ConnectionServiceName()` 返回的是无效的 `RFCOMM:000000`，通道号只能从 SDP 读，Air4 Pro 为 `12`。**不扫描无线电**，没开的耳机就是不在列表里。
  - `earbuds_host` 是线程 + 重试策略：连上 → 握手 → 30 秒轮询 → 掉线后按 `RetryDelay` 退避（2s 起、翻倍、封顶 30s）重连。它把读数通过 `PostMessage(WM_EARBUDS)` 交给 UI 线程，绝不从工作线程碰窗口。
- **设计要点**：
  - 链路帧 `AA` + base-128 varint 长度 + CTRL + 保留 0 + 分片号；应用包 5 字节头（cmd 2 + seq 1 + payload 长度 2）；响应 = 请求 CMD | `0x8000`；服务 UUID `0000079A-D102-11E1-9B23-00025B00A5A5`。
  - **降噪按钮只是「请求」**：写成功不算数，设备回了对应模式才改 `View`；未回期间 `busy` 为真、药丸半透明。写失败要回滚，绝不能显示耳机实际不在的模式。
  - **盒子一旦取出就停止上报**，所以盒电量用 `boxAge` 判新旧：过期画灰 + 时钟标记，不假装和左右耳一样新鲜。`SameView` 按**整分钟**比较 `boxAge`，否则每秒都判定「变了」。
  - `MainHeight`、`MaxHeight`、`MainShapes`、`PaintMain` 四处同样要按 `EarbudsOffset()` 同步；耳机卡片只在自己 `connected` 时占位，Dock 图标同理（`kEarbudsKey` 只在连接时进 `extras`）。
  - 弹窗是**纯矢量绘制**，不解码任何图片，因此没有「用到才解码、关闭即释放」的生命周期问题；全屏应用在前、游戏暂停、Dock 不在屏上、已有其它弹窗时都不弹。
  - **机型常量已实测填回**：`earbuds_config.h` 里 Air4 Pro 的降噪索引（`0` 关 / `5` 降噪 / `2` 通透）与电量 3 段均已从真机抓包确认，不是占位值。仅剩 `ParseWear` 一处 `stage0-air4pro:` 标记——佩戴上报报文尚未抓全，按单分量兜底，且佩戴状态目前不上界面。用 `grep -rn "stage0-air4pro" native/` 可列全。换机型时按 `docs/EARBUDS.md` 的步骤重新抓取并填表。
  - lint 禁止 `TODO`/`FIXME`/`XXX`/`HACK`，占位标记只能写成 `stage0-air4pro:` 这种纯注释形式。

### 2.5 版本号规则

**前两位跟上游，第三位记自己的功能。** 不要自行升次版本号——这是本 fork 之前犯过的错。

| 位 | 取什么 | 例 |
| --- | --- | --- |
| 主.次 `X.Y` | 上游 `wynter-yaxley/atrium-desktop` **最新 release** 的 `X.Y` | 上游 `v3.2.0` → 本 fork 一律 `3.2.x` |
| 修订 `Z` | 本 fork 每加一个功能 +1，从 1 起 | `3.2.1`、`3.2.2`、`3.2.3`…… |

- 上游发 `v3.3.0` 之后，本 fork 的下一个版本才是 `3.3.1`；不是 `3.3.0`，更不是 `3.4.0`。上游不动，前两位就不动。
- 若本 fork 已因历史原因发出过更高的次版本（见下），则在该次版本上继续加第三位，不回退；等上游发到同一次版本或更高时再对齐。
- 纯修复、文档、CI 改动不单独占一个号，并进下一个功能版本一起发。
- 改号时 **5 个文件 / 8 处必须同步**（清单见 2.2）；`release.yml` 会把它们和 tag `vX.Y.Z` 强制比对，漏一处发不出去。

**历史遗留与处置**：本 fork 在 2026-12-07 / 12-08 自行发出 `v3.2.1`、`v3.3.0`、`v3.3.2` 三个 tag，且三者的 Release 均已发布。

- `v3.2.1`（性能优化）符合本规则，保留为正式历史，不重打、不覆盖。
- `v3.3.0`、`v3.3.2` 的次版本号是自己升的，代码已随 `3.2.2` 一并发布；两个 tag 保留不改（不重写历史），Release 标记为 **pre-release**，不再作为版本依据，也不再是内置更新检查指向的「最新版」。
- 当前发布线为 `3.2.2`，随蓝牙耳机合并进 `main` 后发出；`feat/earbuds` 合并完成即删除。
- **发布过的号只增不减**：内置更新检查读 `releases/latest`（发布时间最新的非 pre-release），回退版本号只会把用户引向旧包，所以已发布的号一律不回收、不复用，只能往后加第三位。

---

## 3. Fork 专属 CI/CD 规则与 Lint 规范（修改代码前必读）

### 3.1 CI 提速与并发规则（`.github/workflows/build.yml` & `release.yml`）
- **标签并发取消**：`build.yml` 中 `cancel-in-progress` 对所有 `push`（含 tag 重推）均为 `true`，重推同标签时自动取消作废运行，避免阻塞队列。
- **推送按差异分档与轻量化门禁**：`tools/ci/classify-changes.ps1` 对 `pull_request` 以 PR base 为基准、对 `push` 以 `github.event.before` 为基准（经 `merge-base --is-ancestor` 校验）。纯文档提交（`docs/`、根目录 `*.md`、`NOTICE`）不触发任何构建；日常 `push` 到 `main` 默认只对 `git diff` 实际改动的 `.cpp/.h` 文件运行 `clang-tidy -DiffOnly`（不再因 `CMakeLists.txt` 或共用头改动升级为 60 分钟全仓扫描），仅在改动 `.cs`/`.xaml`/`.csproj` 时运行 `-DotNet`，仅在改动打包/升级脚本时运行 15 分钟的脚本测试与冒烟；`debug`、`asan` 与全仓 `clang-tidy` 仅在 `schedule`（每周一 03:00）、`workflow_dispatch` 或 `force_full: true` 时执行。
- **本地先检再推**：改码后先运行 `.tools/verify-local.bat`（VS BuildTools Release 编译 + 全套原生 CTest + `clang-format` + 文本/8 处版本号自检），确认通过后再推送 GitHub，严禁盲目推代码试错。
- **标准化 AI 交接协议**：
  1. 本文件（`AI_COLLABORATION.md`）为**唯一固定开发总说明**，负责长期规则、架构边界、版本号铁律与上游同步规范；
  2. `HANDOFF.md` 为**唯一动态交接板**，每次交接只在原地更新状态快照（`HEAD` / 版本号 / CI / 本机部署状态 / 待办事项 / 本机坑），禁止散落新建多份互相冲突的交接文件。
- **发版只打包、不再复跑审查**：`release.yml` 先由 `verify-main` 确认该 commit 在 main 上的 `ci-gate` 已绿（未绿即失败并提示先推 main；`workflow_dispatch` 可用 `skip_green_check` 绕过），再以 `package_only: true` 调用 `build.yml`，跳过 lint / ASan / Debug，保留全部 488+ 原生测试、Settings 与本地化检查、打包及真机冒烟验证。发版关键路径由约 90 分钟降到约 20 分钟。
- **tidy 缓存内容寻址**：`build.yml` 的 clang-tidy 结果缓存 key 由 `github.sha` 改为 `native/**` 源码树哈希（`tidy-v2-`），文档/工具提交可直接命中，源码改动时仍按前缀 restore 复用上一份。
- **Fork 缺历史标签兼容**：Fork 创建时通常只复制 `main` 分支而无上游旧标签，`tools/tests/update.tests.ps1` Case 5a 已支持在缺少 `v2.7.0` tag 时回退读取历史提交 `63ea4ed6783823293f1169ecf6e638935b8255e5`。

### 3.2 `tools/lint.ps1` 与 `.clang-tidy` 铁律
- **编码与换行**：
  - `.cpp` / `.h` / `.hlsl` / `.cs` / `.xaml` / `.md` / `.yml` / `.json`：**UTF-8 无 BOM + LF (`\n`)**
  - `.ps1` / `.sln`：**UTF-8（`Update.ps1` 与 `Uninstall.ps1` 强制带 BOM）+ CRLF (`\r\n`)**
  - 禁止 Tab 缩进、禁止双空行（代码文件）、代码行上限 **160 列**。
- **C++ `.clang-tidy` / `.clang-format`**：
  - 函数认知复杂度严格 `<= 40`，语句数 `<= 180`（`tools/lint-baseline.json` 为 `{}`）。
  - 注意 `clang-analyzer-cplusplus.Move` 与 `AlignAfterOpenBracket: Align` 格式规则（超长多行条件或结构聚合初始化建议拆分为短行或短方法）。

---

## 4. 后续同步上游新版本时的标准 AI 操作流

当用户要求“同步上游 `wynter-yaxley/atrium-desktop` 新版，保留优化并升级”时，请按以下流程执行：

1. **合并而非丢弃覆盖**：
   - 将上游最新 `main` 合并或变基到本 Fork 的 `main`（**严禁**执行丢弃提交的同步操作）。
   - 若上游在 `task_model*`、`bar_render.cpp`、`bar.cpp`、`system_status.cpp` 等处有冲突，逐文件合并保留本 Fork 的优化机制（若上游已吸收某项优化，以更清晰高效者为准）。
2. **核查 Fork 不变量**：
   - 确认 3 处自更新 URL 仍为 `isgpt6/atrium-desktop`。
   - 确认 `.github/workflows/release.yml` 保持“先验 `ci-gate`、再 `package_only` 打包”的模式与公开发布（无 `--draft`），`.github/workflows/build.yml` 保持推送差异分档与并发取消逻辑，`tools/tests/update.tests.ps1` 保持历史 commit 回退。
   - 统一更新 **5 个文件 / 8 处版本号**（高于当前版本，如上游 `3.3.0` -> `3.3.1`）。
3. **验证与发布**：
   - 推送 `main` 与对应 `vX.Y.Z` 标签触发 `release` 工作流，确认全绿发布到 Releases。
   - 使用本地代理下载发布 zip 与 `SHA256SUMS.txt` 校验并部署至 `D:\桌面美化\Atrium`（或提醒用户通过软件内 `autoUpdate` 升级），最后运行 `D:\桌面美化\Monitor-Atrium.ps1` 进行实机健康验证。

---

## 5. 本机运维工具约定

- `D:\桌面美化\Apply-HostOptimization.ps1`：宿主机 GPU 首选项锁定脚本（`UserGpuPreferences` `GpuPreference=1;`）。
- `D:\桌面美化\Monitor-Atrium.ps1`：按需运行的综合性能、资源、GPU、管道延迟与日志审计脚本（UTF-8 with BOM + CRLF，零常驻开销）。
- 本机日常默认配置策略：开启 `pauseDuringGames: true`、`autoUpdate: true`、`notifyWeChat` / `notifyQQ` / `notifyListener`，关闭非必要办公通知，桌面小组件数量保持极简。
