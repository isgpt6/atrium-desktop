# 更新日志

本仓库是 Atrium Desktop 的 fork。版本号规则：**前两位（主.次）永远与上游一致，第三位是本 fork 自己加功能的序号**——上游停在 `3.2.x`，本 fork 就是 `3.2.1`、`3.2.2`……；上游发布 `3.3.0` 之后，本 fork 才跟着变成 `3.3.1`。不自行升次版本号。详见 [AI_COLLABORATION.md](AI_COLLABORATION.md) 的 2.5 节。

尚未发布独立安装包：3.2.1 目前只存在于 `feat/earbuds` 分支和 CI 的构建产物里，没有对应的 GitHub Release，也没有 tag。

## 3.2.1 — 未发布

基于上游 3.3.2。主要变化是蓝牙耳机，其次是构建与 CI。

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

### 修复

- **耳机图标反复闪烁**。根因是连接层用了 WinRT `StreamSocket`：它在 RFCOMM 上报告连接成功，随后约半秒被蓝牙栈关闭（`RPC_E_SERVER_UNAVAILABLE`），链路因此反复重建。改为 EncoDeck 同款的 Winsock `AF_BTH` + `BTPROTO_RFCOMM` 原始套接字，地址由蓝牙地址与 SDP 通道号给出，长连接稳定。
- **RFCOMM 通道号取错**。`ConnectionServiceName()` 返回 `RFCOMM:000000` 这类无效值；改为从 SDP 属性 `0x0004`（`ProtocolDescriptorList`）解析，Air4 Pro 为 `12`。
- **改用原始流读取**。`DataReader` 一次只允许一个未完成的 `LoadAsync`，重新发起会让下一次调用直接失败；改为保留未完成的读并在下一次 `wait_for`。
- **降噪索引纠正为 Air4 Pro 的实际值**：关 `0`、降噪 `5`、通透 `2`（原为占位值，点下去设备不应答或档位错乱）。
- 耳机在「耳机卡片」和「外设」两处各列一次的问题。
- 栏在耳机入口出现或消失时的高度跳变（`MainHeight`、`MaxHeight`、`MainShapes`、`PaintMain` 四处需按 `EarbudsOffset()` 同步）。

### 构建与 CI

- 新增 `.tools/` 本地编译脚本，不依赖 `tools/build.ps1` 的完整链路也能出 exe。
- **`build-native.bat` 默认产出正式版**（`-DATRIUM_DEVELOPMENT=OFF`）。此前不带参数编译会命中 CMake 的默认 `ON`，静默跳过应用注册、开始菜单快捷方式和开机启动同步，装出来的程序在「已安装应用」列表里查不到。传 `dev` 参数才编开发版。
- CI 支持手动打包分支（`package_only`），跳过 lint / asan / debug，产出含设置面板的完整 zip。

### 测试

- 新增 `native/tests/earbuds_protocol.cpp`：帧拆分、载荷解析、会话状态机、假通道整链路。

### 文档

- 新增 [docs/EARBUDS.md](docs/EARBUDS.md)：连接方式、协议帧与命令表、分层边界、适配新机型的步骤、调试开关、已知限制。
- [AI_COLLABORATION.md](AI_COLLABORATION.md) 增补 2.4 节（同步上游时必须保留的耳机改动）。
- [CONTRIBUTING.md](CONTRIBUTING.md) 补充两个调试环境变量的用途。
- README 中英文各增一节「蓝牙耳机」。

### 版本号

- 3.4.0 → **3.2.1**。上游官方最新仍是 `v3.2.0`，因此本 fork 回到 `3.2.x` 线，耳机是本 fork 在 3.2 线上的第一个功能增量。此前把自己升到 3.4.0 不符合「次版本号跟上游」的规则，见 [AI_COLLABORATION.md](AI_COLLABORATION.md) 2.5 节。
