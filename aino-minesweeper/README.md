# aino 扫雷

使用 [aino 0.5.5](../aino-v0.5.5/) 单头文件 UI 库编写的 Windows 扫雷。Windows 文字使用 DirectWrite 软件栅格化（系统 ClearType 参数），GDI 仅作兼容回退。规则与操作参考 EGE 版扫雷，但交互按本项目的约定重做：

- **第一下必为空**：第一次左键翻开时才布雷，点击格及周围 3×3 保证无雷。
- **按下即触发**：左键、右键都在 `WM_*BUTTONDOWN` 的当帧执行，不等待抬起。
- **左键**：未翻开格直接翻开；已翻开的数字在旗数正确时快速翻开（chord）；带旗格可直接翻开。
- **右键**：标记 / 取消标记，只有“旗”和“无旗”两种状态，没有问号。
- **按住拖动**：左键连续翻开经过的格子，右键连续标记；每个格子每次拖动只处理一次。
- **Ctrl + 滚轮**：以指针为锚点缩放地图。
- **Ctrl + 左键拖动**：平移地图；“适应窗口”一键复位。
- 初级 9×9 / 10 雷、中级 16×16 / 40 雷、高级 30×16 / 99 雷。
- 计时、剩余雷数、3BV、雷密度、笑脸重开、胜负提示、深浅外观。

![游戏预览](screenshots/preview.png)

## 运行前必读：关闭 GamePP

> **运行本程序前，请先完全退出「游戏加加 / GamePP」。**
>
> GamePP 的 `GPP64.dll` 会注入到本程序中，并在其中触发 `0xc0000005` 崩溃，
> 表现为程序刚打开或刚开始操作就闪退。关闭 GamePP 后即可稳定运行。
>
> 关闭方式：在系统托盘右键 GamePP 图标选择退出；或打开任务管理器结束
> `GamePP.exe`。如果 GamePP 设置了开机自启，每次运行前都需要先退出它。

## 运行

预编译版本：

```text
dist/aino_minesweeper.exe
```

`dist/` 中同时放置了窗口图标 `aino_minesweeper.ico`。**关闭 GamePP 后**直接双击
exe 即可。

## 构建

需要 Visual Studio 2022/2026 的 C++ 桌面工具链，以及同级的 `aino-v0.5.5` 目录：

```text
workspace/
├─ aino-v0.5.5/
│  └─ aino.hpp
└─ aino-minesweeper/
   ├─ main.cpp
   ├─ model.hpp
   └─ CMakeLists.txt
```

```powershell
cmake -S . -B build-release -G "Visual Studio 18 2026" -A x64
cmake --build build-release --config Release --target aino_minesweeper
```

使用 VS 2022 时把生成器换成 `"Visual Studio 17 2022"`。产物在
`build-release/Release/aino_minesweeper.exe`，CMake 会把 ico/png 一并复制到 exe 旁。

发布版默认 `/MT` 静态链接 MSVC 运行时，不依赖本机 VC++ 运行库。可用
`-DAINO_MS_STATIC_CRT=OFF` 改为动态运行时。

## 规则测试

`tests/model_tests.cpp` 不创建窗口，直接验证规则层：

```powershell
g++ -std=c++17 -O2 -Wall -Wextra -o tests/model_tests.exe tests/model_tests.cpp
.\tests\model_tests.exe
```

覆盖首格 3×3 必空、标记/取消标记、带旗直接翻开、快速翻开（正确旗与错旗）、
踩雷、全开获胜、胜利后自动插旗、3BV 计算等。

## 代码结构

- `model.hpp`：零 UI 依赖的规则层。第一次翻开时布雷，BFS 展开 0 连通块，计算 3BV。
- `main.cpp`：aino 界面、自绘棋盘、按下/拖动状态机、缩放/平移、主题。
- `tools/drive.py`：实窗消息注入与截图脚本，用于本地验收。
- `tools/make_icon.py`：生成多尺寸应用图标。

## 交互细节

- 左键拖动经过格子时按两帧鼠标位置之间的线段采样，快速拖动也不会跳过格子。
- 左键拖动中途按下 Ctrl 会截断本次翻开，避免与地图平移冲突。
- 右键拖动使用本次拖动的访问集合，同一个格子不会被反复翻旗。
- 第一次左键点击才启动计时；胜负后计时冻结。
- 失败时翻开所有未标记的雷，错误旗显示红叉，触发雷显示红色。

## 许可

本项目的 `aino` 依赖为 Apache-2.0，版权归 sudoevolve；许可全文见
[LICENSE-aino.txt](LICENSE-aino.txt)。应用代码可自由修改使用。
