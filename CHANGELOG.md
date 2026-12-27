# 更新日志

本仓库是 Atrium Desktop 的 fork。版本号规则：**前两位（主.次）永远与上游一致，第三位是本 fork 自己加功能的序号**——上游停在 `3.2.x`，本 fork 就是 `3.2.1`、`3.2.2`……；上游发布 `3.3.0` 之后，本 fork 才跟着变成 `3.3.1`。不自行升次版本号。详见 [AI_COLLABORATION.md](AI_COLLABORATION.md) 的 2.5 节。

## 版本线现状

| 版本 | 状态 | 内容 |
| --- | --- | --- |
| `3.4.1` | 已发布（2026-12-27） | 同步上游 v3.4.0（侧边栏 / Atrium 歌词 / 逐屏设置 / WSL 搜索 / 图标包 / 浮标通知 / 菜单栏网速与系统面板 / 控制中心 VPN）；蓝牙耳机、截图按钮、隐藏桌面、菜单栏标题、外设小组件、性能优化、自更新源全部保留 |
| `3.3.1` | 未单独发布（并入 `3.4.1`） | 同步上游 v3.3.0（Spotlight / 多显示器 / 触控手势 / 控制中心重做 / HDR 修复）；内容随 `3.4.1` 一起发布 |
| `3.2.1` | 已发布（2026-12-07） | 性能优化：AVX2 / LTO-data 编译选项、零分配栏位 diff、时钟缓存 |
| `3.3.0` | **作废**（预发布） | 外设电量顶栏与桌面小组件；次版本号是本 fork 自行升的，不符合规则 |
| `3.3.2` | **作废**（预发布） | DDC/CI 外接显示器亮度、CI 改造；同上 |
| `3.2.2` | 已发布（2026-12-09） | 外设电量、DDC 亮度、蓝牙耳机三批功能一并落地 |
| `3.2.3` | 已发布（2026-12-09） | 底部居中 EncoDeck 风格旋转耳机弹窗（3D 动画 + 入耳触发 + 设置页预览） |

`3.3.0` 与 `3.3.2` 的代码没有丢，已随 `3.2.2` 一起发布；两个 tag 与 Release 保留作为历史记录，但标记为预发布，不再作为版本依据，也不再是内置更新检查指向的「最新版」。

## 3.4.1（同步上游 v3.4.0，已发布 2026-12-27）

### 上游同步

合并上游 `wynter-yaxley/atrium-desktop` v3.4.0（`faf3d9e`，相对 v3.3.0 累计 207 个提交）：

- **新功能**：侧边栏（剪贴板 / 最近打开 / 中转站，Ctrl+Alt+V 唤出）；Atrium 歌词（桌面逐字歌词、译文、流光 / 天际屏、沉浸模式、菜单栏歌词）；显示器逐块设置（任务栏、菜单栏、侧边栏、台前调度、小组件可按屏配置）；聚焦搜索支持 WSL；图标包（任务栏、开始菜单、启动台等全链路换图标）；同一应用取消窗口合并；浮标通知；菜单栏网速与系统面板；控制中心 VPN；设置中心可直接搜索选项。
- **修复与清理**：见上游 v3.4.0 发布说明（HDR、玻璃渲染、多显示器、睡眠唤醒、输入法等大量修复）。

### Fork 定制保留情况

- **蓝牙耳机**：入耳胶囊、开盖卡片、面板、设置页预览、`WM_EARBUDS` / `WM_PREVIEW_EARBUDS` 全部保留；消息号顺延为 `WM_APP+35..37`，避让上游新占用的 32..34。
- **截图按钮与截图可见模式**：`SetScreenshotVisible`、冻结采样、`#screenshot` 菜单项、`screenshotDwellMs`、`kScreenshotTimer` 保留。
- **隐藏桌面与白名单**：`ApplyDesktopHiding`、`DesktopIconHider`、白名单 organizer 保留；Desktop 设置页索引改为 **22**（上游新增 Sidebar=20、App icons=21），`--page desktop` 与托盘 / Dock 跳转同步更新。
- **菜单栏左侧标题**：`SetTitle`、`NormalizeMenuBarTitle` 保留，与上游新版 `MenuBar::Apply(..., visibility, appsRunningOnly)` 合并。
- **外设电量**：桌面「外设电量」小组件、控制中心外设数据层保留；`WidgetKind::Peripherals` 继续复用蓝牙绘制。
- **性能优化**：AVX2 / `/Gw` `/GF` `/Oi` 编译选项、`ClockCache`、后台图标工作线程与快速身份种子保留。
- **自更新源**：3 处 URL 仍指向 `isgpt6/atrium-desktop`。
- **设置窗口激活修复**：`ActivateExistingSettingsWindow(exe, page, widget, addFrom)` 合并上游页面 / 小组件直达参数；`CreateProcessW` 直启、`AllowSetForegroundWindow(ASFW_ANY)`、最小化恢复兜底保留。
- **CI**：推送差异分档、`package_only`、并发取消、`release.yml` 先验 `ci-gate` 再打包且公开发布，全部保留。

### 兼容性处理（合并冲突要点）

- `kStacksKey` 改由上游 `shell/drop_paths.h` 提供，`bar.h` 删除重复定义。
- 上游移除 `DesktopWidgets::onRight_`，同步删除过时的 `SetOnRight`。
- `DesktopWidgets` 合并上游 `menuSamplesNetwork` / `OrganizerPins` / `SetMenuGpu` 与 fork 的 `SetPeripherals` / `SetWhitelist`。
- `native/core/CMakeLists.txt` 合并新增链接库 `rasapi32 bthprops mfplat mf mfuuid delayimp` 与 `/DELAYLOAD` 行。
- `widget_faces` / `widget_storage` 追加 `WeatherCalendar` 与 `Peripherals` 的绘制与存取分支。

### 已知事项

- `PrivilegeLifecycleTest.PipeAndMutexAcls` 在开发机（Windows 11 24H2）失败；该测试与 `process_integrity.cpp` 与上游逐字一致，疑为系统对命名管道自动附加 ACE 的行为，待 CI 复核。
- 入耳胶囊、隐藏桌面白名单、截图模式等 fork 定制仍需在实机日常使用中观察；上游新功能（侧边栏、歌词、图标包、WSL 搜索等）待逐项体验确认。

## 3.3.1（同步上游 v3.3.0，未单独发布，并入 3.4.1）

### 上游同步

合并上游 `wynter-yaxley/atrium-desktop` v3.3.0（95 个提交、573 个文件、+63050/−10584 行）：

- **新功能**：Spotlight 聚焦搜索与 AtriumIndexer NTFS 索引服务；多显示器全面适配（每屏菜单栏、每屏桌面小组件、台前调度按显示器分开）；触控与手势（`touchGestures`）；控制中心重做（天气页、Wi-Fi 就地加入、蓝牙音频就地连接、每块显示器单独调亮度、按行自定义模块 `controlRows`）；桌面文件/应用收纳盒；按界面分别设置材质。
- **修复**：HDR 显示器液态玻璃过曝；渲染卡死自动留存 minidump；自动隐藏任务栏滑出后被普通窗口盖住；Win+D 后任务栏与小组件恢复；菜单栏关闭后不再占用顶部空间等。
- **清理**：约 4300 行生产代码的冗余状态机、防御分支与死代码被删减，常驻线程与锁减少。

### Fork 定制保留情况

- **性能优化**：AVX2 / LTO-data 编译选项保留；上游已吸收时钟缓存与后台图标工作线程（以更清晰者为准取上游实现）；零分配栏位 diff 由上游 `AreBarItemListsVisuallyEqual` 承接。
- **自更新源**：3 处 URL 仍指向 `isgpt6/atrium-desktop`。
- **耳机模块**：开盖卡片、入耳灵动岛胶囊（任务栏内嵌）、佩戴轮询、设置页预览全部保留。
- **外设电量**：桌面「外设电量」小组件（四圆环）保留。
- **设置窗口前台激活修复**（`220c51e`）：并入上游新的 `ActivateExistingWindow`，AttachThreadInput 挂接逻辑保留。
- **CI**：推送按差异分档、`-DiffOnly` 轻量门禁、tidy 内容寻址缓存、`release.yml` 先验 `ci-gate` 再 `package_only` 打包，全部保留。

### 功能取舍（被上游原生能力取代）

- **控制中心 DDC/CI 亮度滑条移除**：上游 v3.3.0 原生提供每显示器亮度（内置屏 WMI、外接屏 DDC/CI，「显示器」页 + 主滑块调全部），功能等价且更完整；fork 的 `ddc_brightness` 平行实现下线，避免重复滑条与 I2C 争用。
- **控制中心外设电量顶栏移除**：该功能由桌面「外设电量」小组件承载；上游蓝牙页亦原生显示蓝牙设备电量。
- **控制中心采用上游行式模块布局**：旧 `controlModules` 设置由上游自动迁移到 `controlRows`。

### 待人工确认

- 入耳胶囊最新样式（148 宽、内缩、L/R 标签）是否完全符合预期。
- 上游新功能（Spotlight、触控、天气页、每屏亮度等）在本机的实机表现。

## 3.2.3（2026-12-09 已发布）

### 新增

- **EncoDeck 风格底部居中旋转耳机弹窗**：
  - `EarbudsPopup` 改为屏幕底部工作区水平居中（悬浮在任务栏 Dock 上方），卡片尺寸为 `360×336` DIP 液态玻璃卡片。
  - 新增本地资源发现与 Media Foundation 循环播放（`earbuds_assets.{h,cpp}` / `earbuds_video.{h,cpp}`），自动读取 `%LOCALAPPDATA%\Atrium\earbuds\` 或 `%LOCALAPPDATA%\EncoDeck\Resources\downloads\` 缓存中的 `video-night/boot.mp4`（含前景色去黑边解混与宽裁剪避免开盖裁切）及 `img_left/right/box.png` 分体图，弹窗关闭即释放内存与解码器，无缓存时回退内置矢量动效。
  - 弹窗底部直接内置「降噪 / 通透 / 关闭」三档切换按钮（悬停保持不关闭，离开 5 秒自动淡出）。
  - 支持蓝牙 `WM_DEVICECHANGE` 即时唤醒、开盖恢复冷却重弹，以及 `kEvent 0x02` 佩戴事件触发的**入耳检测弹窗**（戴上耳机后再次弹出 3D 旋转卡片）。
  - 在设置应用「系统」页新增 **耳机连接弹窗 · 预览** 按钮（`op: "preview-earbuds"` / `WM_PREVIEW_EARBUDS`），可随时预览弹窗效果。

## 3.2.2（2026-12-09 已发布）

基于上游 `v3.2.0` 之后的 main，含本 fork 在此之上的全部改动。

### 新增

- **蓝牙耳机模块**。已配对的耳机连上后，栏右侧出现耳机图标：
  - 链路建立时从栏的末端升起一张卡片，显示型号、左右耳和盒子的电量、当前降噪档位；4 秒后收起，指针悬停则保持；点击打开面板。
  - 面板常驻至关闭，含型号、三格电量、降噪三档开关（降噪 / 通透 / 关闭）。
  - 降噪开关是**请求**语义：按下后先置 `busy`（半透明），设备回报对应档位才更新显示，未回报则回滚，不显示耳机实际不在的模式。
  - 盒电量带新鲜度：盒子合上后停止上报，该格按 `boxAge` 判新旧，过期画灰并标出上次读数时间。
  - 全屏应用在前、游戏暂停、栏不在屏上、已有其它弹窗时不弹卡片。
  - 支持 OPPO Enco Air4 Pro；其他机型按服务 UUID `0000079A-D102-11E1-9B23-00025B00A5A5` 识别，能连上但档位与电量段数需填 `earbuds_config.h`。详见 [docs/EARBUDS.md](docs/EARBUDS.md)。
- **`ATRIUM_EARBUDS_TRACE=1`**：双向每一帧写入 `logs/core.log`，链路建立单独标记。机型相关的常量只能由此抓取，无法猜测。
- **`ATRIUM_EARBUDS_DEMO=1`**：用假通道代替真耳机，卡片、降噪开关、Dock 入口在无真机时也能查看和调试。
- 降噪三档的界面文案，补齐简体中文、俄语、土耳其语。
- **统一的外设电量顶栏**。HID 与蓝牙外设的电量合并到栏上同一处，不再各占一格；配套的桌面小组件可单独摆放。
- **外接显示器亮度**。通过 DDC/CI 直接控制显示器亮度，不必再按显示器的物理按键。
- **`ATRIUM_HID_DEBUG=1`**：把原始 HID 电量报文写进日志，接入新外设时用。

### 修复

- **设置窗口前台置顶失效**（`220c51e`）：已有设置窗口时从托盘再次点“设置”，过渡进程调用 `SetForegroundWindow` 会被 Windows 前台锁拦在后台；改为先 `ShowWindow(other, SW_RESTORE)`，再通过 `AttachThreadInput` 临时挂接前台线程后置顶并解除挂接。
- **耳机图标反复闪烁**。根因是连接层用了 WinRT `StreamSocket`：它在 RFCOMM 上报告连接成功，随后约半秒被蓝牙栈关闭（`RPC_E_SERVER_UNAVAILABLE`），链路因此反复重建。改为 EncoDeck 同款的 Winsock `AF_BTH` + `BTPROTO_RFCOMM` 原始套接字，地址由蓝牙地址与 SDP 通道号给出，长连接稳定。
- **RFCOMM 通道号取错**。`ConnectionServiceName()` 返回 `RFCOMM:000000` 这类无效值；改为从 SDP 属性 `0x0004`（`ProtocolDescriptorList`）解析，Air4 Pro 为 `12`。
- **改用原始流读取**。`DataReader` 一次只允许一个未完成的 `LoadAsync`，重新发起会让下一次调用直接失败；改为保留未完成的读并在下一次 `wait_for`。
- **降噪索引纠正为 Air4 Pro 的实际值**：关 `0`、降噪 `5`、通透 `2`（原为占位值，点下去设备不应答或档位错乱）。
- 耳机在「耳机卡片」和「外设」两处各列一次的问题。
- 栏在耳机入口出现或消失时的高度跳变（`MainHeight`、`MaxHeight`、`MainShapes`、`PaintMain` 四处需按 `EarbudsOffset()` 同步）。
- 多显示器下按设备接口名查找 EDID，修复部分显示器识别不到的问题。

### 构建与 CI

- 新增 `.tools/` 本地编译脚本，不依赖 `tools/build.ps1` 的完整链路也能出 exe。
- **`build-native.bat` 默认产出正式版**（`-DATRIUM_DEVELOPMENT=OFF`）。此前不带参数编译会命中 CMake 的默认 `ON`，静默跳过应用注册、开始菜单快捷方式和开机启动同步，装出来的程序在「已安装应用」列表里查不到。传 `dev` 参数才编开发版。
- CI 支持手动打包分支（`package_only`），跳过 lint / asan / debug，产出含设置面板的完整 zip。
- 推送按差异分档、发版只打包、tidy 缓存按源码树内容寻址，发版关键路径从约 90 分钟降到约 20 分钟。

### 测试

- 新增 `native/tests/earbuds_protocol.cpp`：帧拆分、载荷解析、会话状态机、假通道整链路。

### 文档

- 新增 [docs/EARBUDS.md](docs/EARBUDS.md)：连接方式、协议帧与命令表、分层边界、适配新机型的步骤、调试开关、已知限制。
- [AI_COLLABORATION.md](AI_COLLABORATION.md) 增补 2.4 节（同步上游时必须保留的耳机改动）与 2.5 节（版本号规则）。
- [CONTRIBUTING.md](CONTRIBUTING.md) 补充两个调试环境变量的用途。
- README 中英文各增一节「蓝牙耳机」。

### 版本号

- 本次取 **3.2.2**，不是 3.2.1：`v3.2.1` 已在 2026-12-07 发布（性能优化），tag 与 Release 均存在，不重写、不覆盖。
- 累积原则：纯修复、文档、CI 改动不单独占号，与下一个功能版本一起发。`3.2.2` 因此同时收下了此前两个作废号里的外设电量与 DDC 亮度。
- 内置更新检查读本 fork 的 `releases/latest`，按发布时间的那个 release 判定；`3.3.0` / `3.3.2` 标为预发布后不会再把用户往旧版本上引。
