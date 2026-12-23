# EndStats 0.4.0 客户端接口与服务端协议

## 客户端

以下地址为受支持的 Windows x86 2.2.4.3 `client.dll` 的 RVA。保留 0.2.1 的 PE、文件 SHA-256、入口指令与字体接口校验。插件使用原版 Paint、空格投票和播放完成通知。

| 接入点 | RVA | 工作 |
|---|---:|---|
| CStatsCrawl::PrepareContent | 0x2c3a80 | 在 ROLL_STATS 建立上下文，返回时恢复缓存人数 |
| PrepareMemorial | 0x2c2bc0 | 记住 Init 填入的完整人数，原版 GetTeamStat 路径最多见到 8 人 |
| ReadStatsTemplate | 0x2c3580 | 读取完整快照、合并服务端数据、扩充名单，原模板返回后更新末行 |
| ReadStatBlock | 0x2c16d0 | 将排序后的最多 32 人拆成最多 8 个四行块 |
| vector 插入助手 | 0x2c2550 | 追加名单，插入排名的前 N−1 块，最后一块由原版追加 |
| GetGameStat | 0x26d190 | 保留原版难度、战役时间和重启次数 |
| InitStatBlockYPositions | 0x2c19b0 | 对齐每对左右块，减掉右列占位并校正滚动距离 |
| DrawStatBlock | 0x2c1b40 | 临时平移右列绘制原点，作用域结束恢复宽度 |

统计集合在根对象 +0x1e0，vector 的数据、容量和人数位于集合 +4、+8、+0x10。每人 0x130 字节，角色位于 0，flags 4–8，名字 9，统计数组 0x2c，friendsID 0x12c。游戏只填统计 0–56，57–63 视作不可用。`GetTeamStat` 的 `cPlayers` 可能大于已填充的 8 项，故在原版使用固定数组时保持人数上限。`Snapshot` 验证完整人数、容量、可读性及名字结尾后直接读取 backing vector。

`OriginalLine` 为 0x414 字节。`OriginalBlock` 为 0x146c，含 main、players[4]、style 和 count，后两项偏移为 0x1464 和 0x1468。排名使用连续块对，首块保留标题。每对右列对齐左列的 Y，后续块减去已移除的高度。存储 vector 索引可容忍追加时的重新分配。绘制右列时临时增加根对象 +0x20c 的屏幕宽度，偏移取左列最宽名字、最宽分数、原版 8px 间距及列间距。字体从原生 style 获取，Surface 槽 66 和 72 分别测行高及文本尺寸。

超过 8 人时，确认模板前缀为预置纪念行、演员标题、空白及演员行后，按原版样式重建。长纪念名单随演员滚动。模板末行仅在本次追加了无玩家行的非预置块时替换，并按本地化 `#L4D_Stat_Tagline` 和实际字体重测宽度。击杀按类别 20–28 校正有符号 16 位负数，再由全体有效玩家的统计 1 做 64 位合计。

## 自由查看与退服接续

原生 `CStatsCrawl::LevelShutdown` 会清空统计列表。客户端在排版完成后保存一份独立的统计块、字体句柄和列偏移。按 E 前由原版直接绘制，绘制后读首行位移，左上角提示沿用跳过提示的字体（根对象 +0x55c）。窗口子类只在统计期间接收前台游戏窗口的 E、Q、滚轮等消息。

按 E 后，原生 DrawStatBlock 仍绘制当前可见块的副本，暂时关闭原生位移（+0x27d）并设置文字透明度（+0x284），绘制后恢复。真实末行每帧仍执行一次，临时隐去文字，由游戏决定何时发送 `outtro_stats_done`。插件不主动发出退服或退大厅命令。

按 Q 恢复时，普通行继续按原生速度移动，末行的位移单独限制在文字中心到达屏幕中线处。再次按 E 保留普通行已多走的距离，滚轮回退至中线之前时末行重新随列表移动。续播末行停留 5 秒，再用 1 秒淡出。

已进入查看且尚未播完时，离开游戏地图后由独立的 VGUI 弹出面板接管。面板只使用客户端保存的副本，不读取失效的地图 HUD。Esc、续播完成或进入下一局会收起回看，移除窗口子类和面板的 Tick 回调。新片尾会重置上一份副本。相关代码在 `client/src/view.cpp` 和 `client/src/review.cpp`。

## SS1 字符串表

服务端在 `finale_vehicle_leaving` 和 `finale_win` 事件及下一帧发布，另监听 `StatsCrawlMsg`。单个 InfoPanel 条目 `l4n_endstats_v1` 存放 ASCII 数字和地图名，每行以 LF 结束，末尾附一个 NUL，共不超过 15000 字节。关掉发布、重开或正常卸载时清空已发布值。手动命令会覆盖当前快照。

```text
SS1|地图名|人数
槽位,UserID,AccountID,bot,角色,统计0,统计1,...,统计33
```

客户端用 `VEngineClientStringTable001` 的 FindTable，随后用 FindStringIndex、GetNumStrings 和 GetStringUserData 读取。不会接管表的回调。校验短地图名、行数、槽位顺序、唯一 UserID、唯一非零 AccountID、数值范围、百分比及各类击杀之和。完整解析通过后才合并。直接账号匹配要求真人且本地账号唯一。顺序匹配额外核对整份名单和 `GetPlayerForUserID`，避免把同一份数据交给两个人。客户端不会按昵称或角色 ID 单独合并。

服务端 `GetSteamAccountID` 使用默认验证参数。个人章节增量保存在内存，过关或断线才提交到按账号索引的 StringMap，重复发布不会重复记账。`map_transition` 后的下一图沿用历史，其他地图启动清空。`round_end` 和离开幸存者队时额外采样。`m_checkpointZombieKills` 使用低 16 位差值，从 61440 以上降至 4096 以下视作回绕，其他下降按重置处理。其他章节计数按增量累加，奖励和准确度相关项来自游戏事件。
