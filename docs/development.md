# 双屏模拟器与源码构建

[首页](../README.md) · [安装固件](install.md) · [玩家手册](play.md)

模拟器在电脑上并排显示现场端和专家端。两块屏幕使用与 Mosaico 上相同的 C 语言规则、绘制代码和同步逻辑。以下命令适用于 Windows PowerShell。

## 准备工作区

需要 Python 3.10 或更高版本和 Git 2.28 或更高版本。项目通过相对路径引用 ESP-Mosaico 的 BSP、工具和 Raylib Lite 引擎。请把应用放在 `esp-mosaico-vibe/projects/snap_defuse`。

```powershell
git clone https://github.com/esp-mosaico/esp-mosaico-vibe.git
Set-Location esp-mosaico-vibe
git checkout --detach 1872fd88c01d7807556d01fd2a19864e40a307c9
git submodule update --init submodule/esp-mosaico-bsp submodule/esp-mosaico-utils submodule/raylib-lite-engine
git clone --branch v2.1.1 https://github.com/leco0119/snap_defuse.git projects/snap_defuse
```

现在位于工作区根目录。只安装固件可以回到[逐台安装](install.md#逐台安装)。要修改源码，可在应用目录创建自己的开发分支。

## 启动双屏模拟器

进入应用目录。字形生成器默认读取 `C:\Windows\Fonts\NotoSansSC-VF.ttf`。若字体在其他位置，先将 `$env:SNAP_FONT` 设为 [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc) 可变字重 TTF 的完整路径。

```powershell
Set-Location projects/snap_defuse
python -m pip install Pillow
python assets_src/prepare_type.py
```

模拟器需要可用的 C 编译器。在 Windows x64 上没有 GCC 时，可在应用目录安装本地 Zig 工具链。启动脚本会自动调用随项目提供的编译适配器。

```powershell
python -m pip install --only-binary=:all: --target .codex-runs/host-cc ziglang==0.13.0
.\tools\simulator\Run-M3.ps1 -Port 8462
```

浏览器打开 `http://127.0.0.1:8462/`，点「模拟吸合」。两边各点一次「准备就绪」，再点「拉开设备」。同一端口的标签页共用一对设备。按 `Ctrl+C` 结束模拟器。

| 想做的事 | 操作 |
| --- | --- |
| 剪线、按符文、查手册 | 在对应的屏幕上点击或拖划 |
| 控制重力按钮 | 空格按住，方向键选姿态，滑杆调角度，放开空格松手 |
| 控制防火墙 | 方向键走格，按住 `A` 或 `B` 控制闸门 |
| 练习红外迷宫 | 在「迷宫练习」选图。`W` / `S` 控制上下，`←` / `→` 控制左右，松开回中 |
| 同步按键 | `F` 和 `J` 分别操作现场端和专家端 |
| 模拟磁吸放电 | 在屏幕外选吸合方式。同名边先点「转半圈」，两次之间点「拉开设备」 |

## 从一次剪线读代码

1. [双屏模拟器](../tools/simulator/pair.c) 把鼠标输入分配给对应设备。[界面层](../components/app_game_runtime/README.md) 识别手势，并把目标线号转换为操作。
2. [对局同步](../components/app_game_sync/README.md) 把输入交给现场端。[对局规则](../components/app_game/README.md) 检查局号、当前模块和目标线号，更新题目进度与失误数。
3. 专家端收到状态快照，双方分别绘制面板和手册。若要接触设备相关的代码，从 [app_play](../components/app_play/README.md) 看输入、传感器、音效与存档，从 [app_display](../components/app_display/README.md) 看画面提交。

## 构建固件

在应用目录生成 `build-host/type.inc` 后，激活工作区指定的 ESP-IDF 提交 `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe` 和 `esp32s31` 工具链。若只构建固件，字体生成后可直接执行下面的命令。

```powershell
Set-Location ../..
$project = 'projects/snap_defuse'
$runner = './submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py'
python $runner --project $project doctor
python $runner --project $project build
cmake --build projects/snap_defuse/build --target system-update-bundle
```

打包目标生成 `projects/snap_defuse/build/snap_defuse-system-update.irisfw`。修改中文文案时，请先在应用目录重新执行 `python assets_src/prepare_type.py`。应用版本见 [CMakeLists.txt](../CMakeLists.txt) 和 [sdkconfig.defaults](../sdkconfig.defaults)。

## 本地检查

在应用目录运行以下命令。主机测试使用 CMake 和 C11 工具链，Windows 可使用 Visual Studio 的 C++ 生成工具。先生成字形表，才能一并构建画面测试。

```powershell
cmake -S tests/host -B build-host
cmake --build build-host --config Release
ctest --test-dir build-host -C Release --output-on-failure
.\tools\simulator\Run-M3.ps1 -Mode courses
```

[主机测试](../tests/host)覆盖纯规则和同步逻辑。[六图场景](../tools/simulator/verify_courses.py)从两个玩家的输入驱动共同的游戏状态。提交前还可以运行[代码质量检查](../tools/quality/README.md)。
