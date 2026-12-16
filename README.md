# L4N SrcStats 0.3.0

把《求生之路 2》合作战役的片尾排名、演员名单和纪念名单扩到最多 **32 名当前幸存者**。插件只改变统计，不增加服务器槽位。实服已用 31 个机器人验证快照，32 人绘制和 Steam 账户匹配通过模拟测试。尚需真人跨章联机和游戏内画面复核。

## 安装

1. **客户端**需要 Windows x86、L4D2 2.2.4.3 及支持原生插件的 L4N 2.34.0 或以上。关闭游戏，把 `Release/client/` 里的 `bin` 合并到游戏根目录，确认 `bin/neko/plugins/` 下有 `l4n_srcstats.dll` 和 `plugin_SrcStats.ini`。更新时保留自己改过的 INI，重启游戏生效。
2. **服务端**需要 SourceMod 和 SDKTools，本次使用 SourceMod 1.12。将 `Release/server/` 中的 `left4dead2` 合并到独立服务器根目录，确认 `left4dead2/addons/sourcemod/plugins/srcstats.smx` 存在。建议在战役开始前装好并重启服务器，或在服务器控制台运行 `sm plugins load srcstats` 后从第一章开局。
3. 在服务器控制台运行 `sm plugins info srcstats` 查看状态。有幸存者后用 `sm_srcstats_snapshot` 主动发布，`verified=1 rows=31` 表示服务端成功写入并读回了 31 行。客户端开启日志后可在片尾查看 `server rows matched=...`，确认实际匹配数量。

只装客户端也能显示完整的原生缓存。超过 8 人建议两端配合，服务端按玩家分别累计，避免原版因复用角色而串分。每位想看到扩展片尾的玩家都需要安装客户端。卸载时移除相应的 DLL 和 SMX 并重启，历史文件可保留。

## 配置

DLL 同目录的 `plugin_SrcStats.ini` 只在启动时读取。缺项或无效值使用默认设置。

```ini
[SrcStats]
AutoSave=0
Log=0
MaxRecords=365
UseServerStats=1
```

| 键 | 作用 |
|---|---|
| `AutoSave` | 设为 `1` 后在片尾生成离线 HTML 和 JSON，默认关闭。 |
| `Log` | 设为 `1` 后在 DLL 旁写入 `l4n_srcstats.log`，默认关闭。 |
| `MaxRecords` | 每对同名 HTML 和 JSON 算一局，默认 365，范围 1 至 999999。 |
| `UseServerStats` | 默认接收匹配的服务器统计，设为 `0` 可只用游戏缓存。 |

报告目录为 DLL 旁的 `Statistical_Screen`。开启自动保存且两个文件都成功写入后，按文件名中的本地时间从早到晚删除超额记录。同毫秒的文件追加序号。只识别带本插件时间戳和文件头的完整报告对，包括兼容的旧版记录，跳过孤立文件、只读文件和链接。关闭保存时也不执行清理。JSON 包含昵称及可用的 Steam AccountID，分享前请留意。

服务端首次运行会生成 `left4dead2/cfg/sourcemod/srcstats.cfg`。`sm_srcstats_enable 1` 控制发布，设为 `0` 会清空本轮已发布数据，内存采样继续。`sm_srcstats_debug 0` 默认关闭自动输出，设为 `1` 后在服务器控制台打印行数、字节数和回读结果。数据只经当前游戏服务器的 InfoPanel 字符串表同步，服务端没有外部数据库。

## 显示与统计范围

- 左列第 1–4 名，右列第 5–8 名，再往下依次为 9–16、17–24、25–32 名。并列时维持缓存顺序。重名时排名显示方括号名单序号，长名字按字体宽度省略，JSON 保留原名。使用原版字体、滚动时长、淡出及空格跳过投票。人数多时滚动会较快。
- 真人优先匹配经验证的 Steam AccountID，对应客户端 `friendsID`。身份不明时仅在完整名单、角色、机器人标志、UserID 和槽位相符时按顺序匹配。只统计片尾缓存中的幸存者，已离线且未回来的玩家不补列。没有可信数据的行沿用原版值，原版已串分时仍可能不准。
- 服务端通过每章计数增量累计，按账号跨章和重连保留，团灭重开继续累计。新战役、插件重载、服务器重启会丢弃内存历史。机器人及未认证用户没有可靠的跨图身份，只保留当前连接的统计。挂机代理优先采用对应真人数据。命中率和爆头率来自事件估算，死亡等项目按实际章节计数，可能与原版口径有差异。
- 游戏按感染者类别同步有符号 16 位击杀数。客户端修正负值后对全部显示玩家做 64 位求和，并替换片尾最后一行。单类击杀达到 65,536 后仅凭客户端无法知道完整回绕次数。服务端每秒及结算时采样，用边界两侧的增量跨过回绕。中途加载、异常大跳变、其他插件强制改写计数仍可能造成误差。

## 构建与验证

`client/` 包含 C++ 源码、测试、INI 和 Microsoft Detours 许可证。`server/scripting/srcstats.sp` 是服务端入口。`server/tests/` 只用于隔离测试服。源码仓库不跟踪 `Release/` 和构建目录。

在项目根目录使用支持 Win32 的 MSVC、Windows SDK 和 CMake。把下方的编译器路径换成本机 SourceMod 的 `scripting/spcomp64.exe`，同级应有 `include` 文件夹。

```powershell
$compiler = 'D:/sourcemod/scripting/spcomp64.exe'
cmake -S . -B build-32 -G "Visual Studio 18 2026" -A Win32 "-DSPCOMP=$compiler"
cmake --build build-32 --config Release --parallel
ctest --test-dir build-32 -C Release --output-on-failure
cmake --build build-32 --config Release --target archives
& ./Release/validation/test-release.ps1
```

`archives` 目标在 `Release/` 下生成可分别解压到游戏和服务器根目录的安装包。省略 `-DSPCOMP` 时 CMake 尝试从 PATH 查找，找不到则只构建客户端。也可用 SourceMod 自带编译器单独编译 `server/scripting/srcstats.sp`。

当前接受的 `client.dll` SHA-256 为 `4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d`。版本或目标代码不匹配时插件停用。源码中的 `docs/ABI.md` 记录接口和数据格式，`docs/VALIDATION.md` 记录测试范围及联机复核方法。
