# EARBUDS · 蓝牙耳机

栏右侧的耳机图标、开盖升起的小卡片和耳机自己的面板，都在 `native/core/shell/earbuds/` 与 `native/core/ui/earbuds_{panel,popup}.cpp`。本文说明它连什么、怎么连、协议长什么样，以及换一副耳机要改哪里。

## 支持的设备

**按服务 UUID 识别，不按型号名。** 已配对的设备里，凡是暴露 RFCOMM 服务 `0000079A-D102-11E1-9B23-00025B00A5A5` 的，都会被依次尝试连接（`RfcommChannel::Open`）。因此同协议的其他机型不需要改代码就能连上并回报电量，但降噪档位的索引和电量段数是机型相关的，写死在 `earbuds_config.h`。

| | 值 |
| --- | --- |
| 实测机型 | OPPO Enco Air4 Pro |
| 产品 ID（`0x0103`） | `0x067C10` |
| 降噪索引（`0x010C` / `0x0404`） | 关 `0`、降噪 `5`、通透 `2` |
| 电量段数（`0x0106`） | 3（左、右、盒） |

换机型时，若降噪按钮点下去设备不应或档位错乱，先看[适配新机型](#适配新机型)，不要凭猜测改索引。

## 连接

### 为什么是 Winsock，不是 WinRT

WinRT 的 `StreamSocket` 在 RFCOMM 上会报告**连接成功**，随后约半秒被蓝牙栈关掉（`RPC_E_SERVER_UNAVAILABLE`）。表现是链路反复重建，UI 上的耳机图标跟着闪。EncoDeck 用的是原始 Winsock 蓝牙套接字，地址由设备蓝牙地址和 SDP 通道号给出，链路可以长时间保持。这里照做：

```cpp
socket(AF_BTH, SOCK_STREAM, BTHPROTO_RFCOMM);
SOCKADDR_BTH addr{};            // btAddr + port(通道号)，serviceClassId 留 0
connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
```

收发用 `send` / `recv`，`recv` 设 250 ms 超时，读不到就返回 0（暂无数据）而不是阻塞。`ws2_32` 由 `native/core/CMakeLists.txt` 链接。

### 通道号必须从 SDP 读

`RfcommService.ConnectionServiceName()` 返回的是 `RFCOMM:000000` 这类无效值，不能当通道号用。真实通道在 SDP 属性 `0x0004`（`ProtocolDescriptorList`）里，`RfcommChannelFromSdp()` 解析该字节串，取最后一个 `08 <通道>`（Air4 Pro 是 `12`）。取不到就直接跳过这个设备——不是目标设备，或者服务记录不存在。

### 不扫描无线电

设备来源是**已配对列表**（`GetDeviceSelectorFromPairingState(true)`）。耳机在盒子里、关着机、或没配对过，就找不到，图标也不出现。不做蓝牙扫描，不做广播监听。

## 协议

### 帧

链路帧 `AA` + base-128 varint 长度 + CTRL + 保留 `0` + 分片号；应用包 5 字节头：命令 `2` + 序号 `1` + 载荷长度 `2`。响应的命令号是请求命令 `| 0x8000`。

### 命令

| 命令 | 含义 | 方向 |
| --- | --- | --- |
| `0x0100` | 握手 | 主机 → 设备 |
| `0x0103` | 产品 ID | 查询 |
| `0x0105` | 固件版本 | 查询 |
| `0x0106` | 电量 | 查询 / 事件回报 |
| `0x0109` | 佩戴 | 查询 / 事件回报 |
| `0x010C` | 降噪当前档位 | 查询 |
| `0x0200` / `0x0205` | 事件查询 / 订阅 | 主机 → 设备 |
| `0x0404` | 设置降噪档位 | 主机 → 设备 |
| `0x0204` | 设备主动上报（事件 `01` 电量、`02` 佩戴、`03` 降噪） | 设备 → 主机 |
| `0x0500` | 设备索要当前时间 | 设备 → 主机，回 `[00][秒 LE]` |
| `0x051C` | 设备索要主机能力位 | 设备 → 主机，可回空 |

Air4 Pro 的 `0x0205` 订阅 24 次全部超时，所以不依赖事件推送，改成**每 30 秒轮询一次** `0x0106` / `0x010C`（`Config::poll`）。

### 载荷

| 数据 | 布局 | 说明 |
| --- | --- | --- |
| 电量 | `[flag][n]{component, value}*n` | component `1` 左、`2` 右、`3` 盒；value 的 bit7 是充电、bit0–6 是百分比。`flag` 在部分机型上是会话状态、在另一些上是盒内状态，所以不解释它，只看分量个数 |
| 佩戴 | `[n]{component, flag}*n` | bit0 出盒、bit1 入耳、bit2 开盖 |
| 降噪 | `[status][subtype][type][mask LE]` | 当前档位是 mask 里被置位的那一位的下标 |

### 盒电量会变旧

盒子一旦合上就不再上报。`View::boxAge` 记「盒子上次说话是多少秒前」，面板按整分钟判新旧（`SameView` 也按整分钟比较，否则每秒都判定为「变了」而重绘）。过期的格子画灰并标出时间，不装成和左右耳一样新鲜。

## 分层

改任何一层之前先看清边界：

| 层 | 职责 | 是否碰系统 |
| --- | --- | --- |
| `earbuds_frame` | 链路帧拆装 | 否，纯字节 |
| `earbuds_messages` | 命令编解码、载荷解析 | 否 |
| `earbuds_session` | 会话状态机：喂字节和「现在几点」，吐出「要写什么」 | 否，无 socket / 线程 / 时钟 |
| `earbuds_channel.h` | `IByteChannel` 接口 | 抽象 |
| `earbuds_link` | 唯一碰设备的层：枚举、SDP、Winsock | 是 |
| `earbuds_host` | 线程、重试、发布快照 | 是 |
| `earbuds_view` | 面板要画的快照（纯值） | 否 |

前四层没有系统调用，所以整条流程能在单测里跑完（`native/tests/earbuds_protocol.cpp`）。

`IByteChannel` 是**拉取式**的：`Read(buffer, capacity, wait)` 返回 `optional<size_t>`——`nullopt` 表示链路已断、`0` 表示暂时没数据。早期写成推送式回调，会让会话被两个线程同时碰；改成拉取后，读、写、Tick、发布都在同一个线程里完成，会话不需要锁。

`Host` 把读数用 `PostMessage(WM_EARBUDS)` 交给 UI 线程，绝不从工作线程碰窗口。重试退避 2 秒起、翻倍、封顶 30 秒；单条命令 3 秒不应答算丢失，连续两次就断开重连。

## 适配新机型

1. **先看能不能连上**：把耳机配对，开 `ATRIUM_EARBUDS_TRACE=1`，看 `logs/core.log` 里是否出现 `connecting '<名字>' addr=... channel=...` 和紧随的 `connected to ...`。能连上说明服务 UUID 一致，剩下只是常量。
2. **抓真实读数**：日志里每一帧双向都在。查 `0x810C`（`0x010C | 0x8000`）的应答，看设备对上电时置的是哪一位——那一位的下标就是「关」；拨到降噪、通透各抓一次，得到另外两个下标。填进 `earbuds_config.h` 的 `NoiseIndices`。
3. **数电量的段数**：`0x8106` 应答里 `{component, value}` 的组数，填 `Config::batteryCells`。
4. **验证**：三项都填好后，重复点降噪开关，设备的实际模式和面板显示必须始终一致。面板在设备应答前保持 `busy`（半透明），应答不符就回滚。

没有真机时，`ATRIUM_EARBUDS_DEMO=1` 会用 `earbuds_fake` 这条假通道跑同一套会话、线程和绘制，卡片、降噪开关和 Dock 入口都能看，只是数字是假的。

## 调试开关

| 变量 | 作用 |
| --- | --- |
| `ATRIUM_EARBUDS_TRACE=1` | 双向每一帧都写进 `logs/core.log` |
| `ATRIUM_EARBUDS_DEMO=1` | 用假通道代替真耳机，跑完整会话 |

## 已知限制

- **只有 Air4 Pro 实测过。** 其他机型能连上不代表档位对，见上一节。
- **佩戴状态不上界面。** `0x0109` 会被解析成 `Wear`（出盒、入耳、开盖），但面板只显示电量与降噪；Air4 Pro 的佩戴上报报文尚未抓全，`ParseWear` 按单个分量的形式兜底。
- **不做多点连接。** 同一时间只维持一副耳机，最先能连上的那个赢。
- **不能控制媒体播放。** 协议里有播放控制，但 Atrium 的「正在播放」走的是各播放器自己的接口，不从这里发。
