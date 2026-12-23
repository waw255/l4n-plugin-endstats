# 求生之路 2 终局统计 · EndStats 0.4.0

合作战役通关后，最多可以看到 **32 名幸存者**的排名、演员名单和纪念名单。想看清自己的成绩，在片尾按 **E** 停住，用滚轮前后翻，按 **Q** 接着看。

![片尾操作图。按 E 停住，滚轮向上回看、向下翻阅，按 Q 从当前画面续播。](docs/controls.png)

## 玩家快速安装

适用环境为 Windows、32 位 L4D2 2.2.4.3 和支持原生插件的 L4N 2.34.0 或更高版本。每位想看扩展片尾的玩家都要安装客户端。自由查看无需服务器插件，也无需开启自动保存。

1. 退出游戏。在 Steam 库中右键《求生之路 2》，选择「管理」→「浏览本地文件」。
2. 打开客户端压缩包，把里面的 `bin` 文件夹拖进能看到 `left4dead2.exe` 的目录，合并同名文件夹。升级时只替换 DLL 即可，保留原来的 INI。
3. 启动游戏。合作战役片尾左上角出现「按 E 自由查看」，就可以开始使用。

```text
Left 4 Dead 2/
├─ left4dead2.exe
└─ bin/neko/plugins/
   ├─ l4n_endstats.dll
   └─ plugin_EndStats.ini
```

## 看完一局

| 画面 | 操作与效果 |
|---|---|
| 左上角显示「按 E 自由查看」 | 默认自动滚动。按 E 停在当前画面。空格仍按游戏规则投票跳过。 |
| 左上角显示「按 Q 键恢复」 | 用滚轮平滑移动，每格约 3 行。右侧细条显示进度。按 Q 从正在看的位置续播。 |
| 总击杀数到达屏幕中央 | 自动播放时，这行停在中央。上面的准确度、爆头率等成绩继续往上滚。此时仍可按 E 停住，再向上滚动鼠标滚轮回看。 |
| 右上角显示「本地回看」 | 队伍已离开战役，之前打开的统计仍能翻看。按 Q 续播，到末尾自动淡出。按 Esc 可直接关闭。 |

暂停只影响自己的画面，其他队友照常结算。服务器决定何时结束，游戏照常处理退服或返回大厅。插件不会替你退出仍在的 Steam 大厅。没按过 E 时，片尾照常结束。回看只在本次游戏里保留，想以后再看可开启下方的自动保存。

### 怎样找到自己的名次

先找本机高亮的昵称。每组先从上往下读左边 4 人，再读右边 4 人，然后看下面一组。一项成绩最多排 4 组。同分保留名单原有顺序。

![双列阅读示意。左列是第 1 到 4 名，右列是第 5 到 8 名，下一组从第 9 名开始。](docs/ranking.png)

图中数字是阅读顺序。游戏中 `20% 小满` 表示小满的成绩为 20%。同名玩家旁的方括号数字用于区分名单中的玩家，与名次无关。

## 保存成绩和调整设置

DLL 同目录的 `plugin_EndStats.ini` 只在启动时读取。缺项或无效值使用默认设置。

```ini
[EndStats]
AutoSave=0
Log=0
MaxRecords=365
UseServerStats=1
```

| 键 | 作用 |
|---|---|
| `AutoSave` | 设为 `1` 后在片尾生成离线 HTML 和 JSON，默认关闭。 |
| `Log` | 设为 `1` 后在 DLL 旁写入 `l4n_endstats.log`，默认关闭。 |
| `MaxRecords` | 每对同名 HTML 和 JSON 算一局，默认 365，范围 1 至 999999。 |
| `UseServerStats` | 默认接收匹配的服务器统计，设为 `0` 可只用游戏缓存。 |

报告目录为 DLL 旁的 `Statistical_Screen`。开启自动保存且两个文件都成功写入后，按文件名中的本地时间从早到晚删除超额记录。同毫秒的文件追加序号。只识别带本插件时间戳和文件头的完整报告对，包括兼容的旧版记录，跳过孤立文件、只读文件和链接。关闭保存时也不执行清理。JSON 包含昵称及可用的 Steam AccountID，分享前请留意。

## 服主安装与验收

超过 8 人时建议同时安装服务端，减少多人使用同一角色造成的串分。插件不增加服务器槽位。0.4.0 更新了客户端，已有 0.3.0 服务端的服主无需更换 SMX。

1. 独立服务器需要 SourceMod 和 SDKTools，本次使用 SourceMod 1.12。把服务端包中的 `left4dead2` 文件夹合并到服务器根目录。确认 `left4dead2/addons/sourcemod/plugins/endstats.smx` 存在。
2. 在战役开始前重启服务器，或运行 `sm plugins load endstats` 后从第一章开局。首次运行会生成 `left4dead2/cfg/sourcemod/endstats.cfg`。
3. 在服务器控制台运行 `sm plugins info endstats`。有幸存者后用 `sm_endstats_snapshot` 主动发布。`verified=1 rows=31` 表示服务端成功写入并读回 31 行。客户端开启日志后可在片尾查看 `server rows matched=...`，确认收到并匹配了多少人。

`sm_endstats_enable 1` 控制发布，设为 `0` 会清空本轮已发布数据，内存采样继续。`sm_endstats_debug 0` 默认关闭自动输出，设为 `1` 后在服务器控制台打印行数、字节数和回读结果。数据只经当前游戏服务器的 InfoPanel 字符串表同步，服务端没有外部数据库。

## 常见问题

**左上角没有按键提示怎么办？** 确认当前是合作战役结算，检查 DLL 路径和游戏版本。如果需要排查，设置 `Log=1` 后重启。日志出现 `review ready` 表示查看界面已初始化。只有启动记录时，请确认已进入片尾。在线查看时先关掉菜单、聊天输入框和控制台，再试 E。

**想恢复原版怎么办？** 关闭游戏，移出 `l4n_endstats.dll` 后重启。服主可移出对应的 SMX 后重启服务器。历史记录可以保留。

## 显示与统计范围

- 左列第 1–4 名，右列第 5–8 名，再往下依次为 9–16、17–24、25–32 名。并列时维持缓存顺序。重名时排名显示方括号名单序号，长名字按字体宽度省略，JSON 保留原名。使用原版字体、滚动时长、淡出及空格跳过投票。人数多时滚动会较快。
- 真人优先匹配经验证的 Steam AccountID，对应客户端 `friendsID`。身份不明时仅在完整名单、角色、机器人标志、UserID 和槽位相符时按顺序匹配。只统计片尾缓存中的幸存者，已离线且未回来的玩家不补列。没有可信数据的行沿用原版值，原版已串分时仍可能不准。
- 服务端通过每章计数增量累计，按账号跨章和重连保留，团灭重开继续累计。新战役、插件重载、服务器重启会丢弃内存历史。机器人及未认证用户没有可靠的跨图身份，只保留当前连接的统计。挂机代理优先采用对应真人数据。命中率和爆头率来自事件估算，死亡等项目按实际章节计数，可能与原版口径有差异。
- 游戏按感染者类别同步有符号 16 位击杀数。客户端修正负值后对全部显示玩家做 64 位求和，并替换片尾最后一行。单类击杀达到 65,536 后仅凭客户端无法知道完整回绕次数。服务端每秒及结算时采样，用边界两侧的增量跨过回绕。中途加载、异常大跳变、其他插件强制改写计数仍可能造成误差。

## 构建与验证

`client/` 包含 C++ 源码、测试、INI 和 Microsoft Detours 许可证。`server/scripting/endstats.sp` 是服务端入口。`server/tests/` 只用于隔离测试服。源码仓库不跟踪 `Release/` 和构建目录。

在项目根目录使用支持 Win32 的 MSVC、Windows SDK 和 CMake。把下方的编译器路径换成本机 SourceMod 的 `scripting/spcomp64.exe`，同级应有 `include` 文件夹。

```powershell
$compiler = 'D:/sourcemod/scripting/spcomp64.exe'
cmake -S . -B build-32 -G "Visual Studio 18 2026" -A Win32 "-DSPCOMP=$compiler"
cmake --build build-32 --config Release --parallel
ctest --test-dir build-32 -C Release --output-on-failure
cmake --build build-32 --config Release --target archives
& ./Release/validation/test-release.ps1
```

`archives` 目标在 `Release/` 下生成可分别解压到游戏和服务器根目录的安装包。省略 `-DSPCOMP` 时 CMake 尝试从 PATH 查找，找不到则只构建客户端。也可用 SourceMod 自带编译器单独编译 `server/scripting/endstats.sp`。

当前接受的 `client.dll` SHA-256 为 `4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d`。版本或目标代码不匹配时插件停用。详见[技术说明](docs/ABI.md)和[测试范围及联机复核方法](docs/VALIDATION.md)。
