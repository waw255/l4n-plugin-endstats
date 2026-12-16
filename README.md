# L4N SrcStats

v0.2.1，Windows x86 / L4D2 2.2.4.3 的 L4N 原生八人终局统计插件。

## 原生八人统计

本版使用游戏原来的统计屏幕，每项最多显示 8 人，按排名每列四行排列：前四人和标题保留原生位置，第 5–8 人显示在右侧第二列，并与第 1–4 行一一对齐。原版的字体、本机玩家颜色、纪念名单、演员名单、背景、自动滚动、淡出和空格跳过投票均交给游戏处理。

插件把八人名单填入两个原生四行统计块，只有第一块带项目标题。右侧块共享前四行的高度，不推低后续统计项目，也不改变第一列的横向位置。新增列仍由原生绘制函数显示，原版数组和记录大小保持不变；使用模板原有滚动时长。

终局人数超过 8 人时，本版使用原版缓存中的前 8 名幸存者。仅在本次屏幕构建期间限制缓存人数，构建完立即恢复完整缓存，不改变服务器人数或其他统计面板。数据沿用服务器已同步的战役累计值，不补入已离线玩家。

## 暂停鼠标功能

本版 DLL 不编译自定义绘制和鼠标操作模块，没有鼠标滚轮、内容拖动、滚动条、暂停/继续按钮或左上角自定义提示。统计自动播放，空格按原版规则投票跳过。旧实验模块仍保留在源码中，方便后续继续开发，但不进入当前 DLL。

## 安装与保存

关闭游戏，将 `Release` 文件夹中的内容合并复制到游戏根目录。插件应在 `bin/neko/plugins/l4n_srcstats.dll`；需要带原生插件接口的 L4N（2.34.0 及以上）。重启游戏加载。卸载时移除此 DLL 即可。

终局统计开始时自动保存 HTML 和 JSON，位置固定为 DLL 旁的 `Statistical_Screen` 文件夹，与启动工作目录无关。当前版本导出同一批最多 8 人及每项排名。HTML 可离线打开，JSON 保留完整名字、角色状态和原始数值。保存失败会写日志，不阻止片尾播放。

## 编译和测试

需要 Visual Studio C++ x86 工具链、Windows SDK 和 CMake：

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

`Release` 为可直接复制的安装包；`Release/validation/test-release.ps1` 可复跑测试。构建不依赖开发机的游戏源码路径或外部下载。Detours 源码和 MIT 许可证在 `third_party/detours`。

## 兼容性

当前接受的 `client.dll` SHA-256 为 `4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d`。加载时检查 PE、完整文件哈希和挂钩前代码。版本不匹配或目标函数已被其他插件修改时停用，并写入 DLL 旁的 `l4n_srcstats.log`。

具体接入点见 `docs/ABI.md`，验证结果见 `docs/VALIDATION.md`。
