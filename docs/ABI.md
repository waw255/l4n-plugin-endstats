# 原生八人统计的二进制接入

以下均为当前 2.2.4.3 client.dll 的 RVA。插件不修改磁盘上的游戏文件，也不扩容原版固定数组。

| 接入点 | RVA | 用途 |
|---|---:|---|
| CStatsCrawl::PrepareContent | 0x2c3a80 | 只在 ROLL_STATS 建立作用域，最后恢复完整缓存人数 |
| PrepareMemorial | 0x2c2bc0 | 原版缓存 Init 完成后，把本次统计人数限制到 8，再调用原函数 |
| ReadStatsTemplate | 0x2c3580 | 取得同一缓存快照，继续运行原模板解析并保存报表 |
| ReadStatBlock | 0x2c16d0 | 将每项最多八人的排名拆成两个连续原生四行块 |
| 原版 vector 插入助手 | 0x2c2550 | 在模板原本追加最后一块之前插入前四行块 |
| GetGameStat | 0x26d190 | 读取原版难度、战役时间和重启次数 |
| InitStatBlockYPositions | 0x2c19b0 | 原版布局完成后把第二块四行对齐第一块，并移除额外纵向占位 |
| DrawStatBlock | 0x2c1b40 | 仅平移第二块的原生绘制原点，随后恢复根对象宽度 |

v0.2.1 不挂钩 Paint、PrepareCast、鼠标或窗口消息。原版 InitStatBlockYPositions 和 DrawStatBlock 先后通过薄适配层调用原函数，其余 Paint、KeyInput 和完成通知保持原样。普通章节过关统计、制作人员字幕及非终局调用不进入自定义排名路径。

统计缓存位于根对象 +0x1e0，缓存 vector 数量位于集合 +0x10。每条玩家缓存 stride 0x130：角色 0，flags 4–8，名字 9，统计数组 0x2c，friendsID 0x12c。Init 只填充统计 0–56；57–63 按不可用值导出。

OriginalLine 为 0x414 字节，OriginalBlock 为 0x146c，固定包含 main 和 players[4]，style/count 位于 0x1464/0x1468。拆分后的每块 count 始终不大于 4。第二块只带玩家行和相同 style，不带第二个标题。块对使用原生 vector 索引关联，避免 vector 重分配后旧指针失效。

InitStatBlockYPositions 原函数完成后，将第二块各行 Y 复制为第一块对应行的 Y，后续块减去第二块原本占用的高度。原始标题和前四行保持原生布局。分辨率或字体方案变化后重复此过程，恢复布局不会累积偏移。

已核对当前 DrawStatBlock 的玩家行绘制在函数体内展开，没有调用 DrawStatLine。因此只针对第二块临时将 m_screenWide（根对象 +0x20c）增加两倍列间偏移量，使原生 half-width 原点右移；函数返回时通过作用域恢复宽度。偏移量取第一列最大数值宽度、最大名字宽度、原版 8px 值名间隔和一个字体行高的列间距。第一列及标题没有横移；每帧两块仍由同一原版逻辑滚动。

本机颜色从根对象 +0x260 取得，普通文字颜色从 +0x25c 取得，字体由原模板生成的 style 指定。只调用原生 Surface 的 GetTextSize（72）和 GetFontTall（66），不进行绘制或鼠标调用。

参考用户提供的源码，使用本机 MSVC dumpbin 核对当前实际函数签名、this 指针和原版绘制循环。原生八人适配测试在独立测试进程中用自有地址空间模拟这些辅助函数，直接执行本插件真实 hooks，验证数组边界、追加顺序、缓存恢复和非终局透传。
