# Snake Neon

一个零依赖的 C++14 贪吃蛇：带渐变与发光效果的连续蛇身、方向蛇头、实时状态面板、最高分记录，死亡时播放程序合成的尖叫声。Windows 下是原生窗口程序（双击 exe 即弹出游戏窗口），Linux / macOS 下为终端版本。

## 编译

标准：C++14，无第三方库。

```bash
# MinGW / GCC（Windows）：源码在运行时加载 GDI，无需额外链接库
g++ -std=c++14 -O2 snake_neon.cpp -o snake_neon

# 若想让生成的 exe 可脱离 MinGW 环境双击运行：
g++ -std=c++14 -O2 -mwindows -static-libstdc++ -static-libgcc snake_neon.cpp -o snake_neon

# CMake
cmake -S . -B build
cmake --build build
```

MSVC（在 “Developer Command Prompt for VS” 中执行）：

```bat
cl /nologo /EHsc /std:c++14 /O2 snake_neon.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
```

使用 CMake + MSVC（Visual Studio 2026）：

```bat
cmake --preset msvc-x64-debug
cmake --build --preset msvc-x64-debug
```

CLion 中选择 `MSVC 2026 x64 (Debug)` CMake Preset 作为配置，然后运行 `snake_neon` 目标。

## 运行

```bash
./snake_neon          # Linux / macOS（终端版本）
snake_neon.exe        # Windows（双击即可弹出游戏窗口）
```

Windows 下不再依赖控制台：运行后会弹出一个独立的游戏窗口，直接用键盘操作即可。Linux/macOS 请把终端调到至少 115 列 × 34 行，并确保终端支持 UTF-8 与 24 位颜色。

## 操作

| 按键 | 功能 |
| --- | --- |
| `W A S D` / 方向键 | 移动 |
| `Space` | 暂停 / 继续 |
| `R` | 重新开始 |
| `Q` / `Esc` | 退出 |

## 规则

- 吃到食物 `●` 得 10 分，蛇身变长。
- 每 40 分升一级，速度逐渐加快（最高 `INSANE`）。
- 撞墙或撞到自身即结束（并播放死亡音效）。
- 最高分保存在当前目录的 `.snake_neon_best.txt`。

## 许可证

MIT License，详见 [LICENSE](LICENSE)。
