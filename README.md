# DeskGlade

A small Windows desktop for shortcuts. Keep the familiar wallpaper, pick just the icons you need, and switch back with **Alt + W**.

DeskGlade 给 Windows 主屏加一个从空白开始的快捷方式桌面。它沿用系统壁纸，保留任务栏。原桌面上的文件、图标、公共快捷方式都留在原处。

![DeskGlade 演示，显示两个示例快捷方式与底部工具栏](docs/preview.png)

*图中为程序内置的备用背景和演示文件。正常使用时会读取本机壁纸。*

## 使用

双击 `DeskGlade.exe` 即可运行。无需管理员权限，不添加开机启动项。

| 操作 | 用法 |
| --- | --- |
| 显示或收起 | 按 **Alt + W**。桌面在前台时也可按 **Esc** 或点「返回」收起 |
| 添加 | 点击「添加」选择文件或文件夹，也可以拖入，或从资源管理器复制后按 **Ctrl + V** |
| 打开 | 双击图标，或用方向键选中后按 **Enter** |
| 移除 | 选中后按 **Delete**，或用右键菜单。只移除列表里的快捷方式 |
| 翻页 | 图标放不下时，用鼠标滚轮或 **Page Up / Page Down** |
| 完全退出 | 点底部「···」或右键托盘图标，选择「退出 DeskGlade」 |

如果 **Alt + W** 已被占用，程序会尝试 **Ctrl + Alt + W**。两个热键都不可用时，单击托盘图标或再次运行程序即可打开。程序运行时会占用注册成功的热键。

## 边界与数据

- DeskGlade 是覆盖主屏工作区的普通窗口。返回时会显示之前的窗口。它不替换 Windows 外壳，也不隔离正在运行的应用。
- 每个图标指向原文件或文件夹。原文件移动后需要重新添加。不要打开来源不明的快捷方式。
- 只有修改列表时才写入 `%LOCALAPPDATA%\DeskGlade\links.txt`。这个 UTF-8 文件每行保存一个路径。程序不上传列表，也没有后台轮询。
- 完全退出后，删除程序即可卸载。若想同时清空快捷方式记录，可再删除上述列表文件。

## 从源码构建

Windows 10 / 11 x64，Visual Studio 2019 或更新版本的 C++ 桌面生成工具和 Windows SDK。无需下载第三方库。

在仓库根目录的 PowerShell 中运行以下命令。

```powershell
.\build.cmd test
.\build\DeskGlade.exe
```

只编译可运行文件可执行 `.\build.cmd`。测试使用 `build` 下的临时样本，覆盖 Unicode 路径、重复拖入、保存与重载、移除原件保护、翻页和缩放下的点击区域。
