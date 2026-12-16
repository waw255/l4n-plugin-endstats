# SrcStats 0.3.0 验证记录

## 已通过

环境为 Windows、MSVC Win32 Release、Visual Studio 18 2026、SourcePawn 1.12.0.7220。项目根目录运行 `ctest --test-dir build-32 -C Release --output-on-failure`，4 组通过。发布目录中运行 `./validation/test-release.ps1` 可复测同一批测试。

| 测试 | 覆盖范围 |
|---|---|
| core | 名单与排名、并列和缺项、滚动模型、UTF-8、HTML 转义和 JSON |
| native_load | 实际 DLL 加载、L4N 导出和版本 |
| native_32 | 在独立进程执行客户端适配函数，模拟缓存、模板、Surface 和 InfoPanel。检查 0、1、4、5、8、9、12、13、16、24、31、32、33 人边界、四行块、成对定位、120 帧滚动、长名字、分辨率、演员和纪念名单、缓存恢复及制作人员字幕透传 |
| bridge_and_reports | 31 行实服样本、32 个同名账号倒序匹配、损坏包和过期槽位、16 位回绕、64 位总数、INI 默认及错误值、保存第 366 局、同毫秒重名和非报告文件保护 |

模拟完整缓存时，未装服务端的末行合计为 3,100,065,535，加入匹配第 32 人的服务端数据后为 3,100,090,000。两次均校验了末行文字和字体测量结果。

## 本机独立服务器

使用 `l4d2-server-tui.exe --ai` 单独配置回环地址、LAN 模式、31 个槽位和 `c5m5_bridge`。服务端加载 `srcstats.smx` 后，`sm_srcstats_snapshot` 在 1、10、30 和 31 行时写入、读回并比对成功。关闭发布时命令拒绝发布，重新开启后可再次读回。最终版 31 行测试连续两次返回 `verified=1 rows=31 bytes=2495`。

隔离测试辅助脚本 `server/tests/srcstats_smoke.sp` 只供无真人测试服使用。它在 30 个机器人之外临时增加 1 个假客户端，将第一个机器人的普通感染者计数设为 65,534 再提高到 65,540。读取快照时普通击杀和总击杀均为 65,540。`client/tests/bridge31.txt` 来自第一次测试，去掉 NUL 共 2502 字节，两次测试的 UserID 长度不同。辅助插件及临时导出已从测试服移除，发布包只含正式插件。

该环境执行 `quit` 后日志已关闭，随后 `threadtools.cpp (3885)` 报告 `Illegal termination of worker thread`，进程退出码 1。在同样的启动参数下移走正式和测试插件，确认 `srcstats.smx is not loaded` 后仍复现该退出断言。原因未定位。测试结束后已恢复正式插件并核对哈希，服务器已停止。

## 尚需真实联机复核

服务器回读只能证明数据已写入字符串表。尚未实测真实 Steam 账号跨章、网络同步到客户端的时序和游戏内最终画面。建议按以下步骤复核。

1. 服务器从战役第一章启动，打开 `sm_srcstats_debug 1`。客户端临时开启 `Log=1` 和 `AutoSave=1`，重启游戏。
2. 以多名真人和机器人组成超过 8 人的队伍，让同角色玩家取得不同计数，测试改名、团灭、换章、挂机和重连。
3. 通关后对照服务端的 `rows`、客户端 `server rows matched` 和 `native snapshot`。核对演员和纪念名单、每组第 4/5、8/9、16/17、24/25 名、长名字、本机高亮、滚动与跳过投票。
4. 对照 JSON 中 `friendsId`、每人的 `stats[1]`、`totalKills` 以及屏幕最后一行。换到未装服务器插件的服，或设 `UseServerStats=0` 重启，核对原生缓存回退。
5. 测试完成后按需关掉保存和日志。
