# 搭建、测试与装机

这是一个 ESP-Mosaico 应用仓库。模拟器、主机测试和固件构建都从上级工作区取得依赖。请保持 `esp-mosaico-vibe/projects/snap_defuse` 的目录关系。

## 1　准备工作区

以下为 PowerShell 命令。使用 Python 3.10+ 和 Git 2.28+。固定的工作区提交包含 BSP、工具和游戏引擎的子模块版本。

```powershell
git clone https://github.com/esp-mosaico/esp-mosaico-vibe.git
Set-Location esp-mosaico-vibe
git checkout --detach 1872fd88c01d7807556d01fd2a19864e40a307c9
git submodule update --init submodule/esp-mosaico-bsp submodule/esp-mosaico-utils submodule/raylib-lite-engine
git clone https://github.com/leco0119/snap_defuse.git projects/snap_defuse
Set-Location projects/snap_defuse
```

| 依赖 | 参考提交 |
| --- | --- |
| [ESP-Mosaico Vibe](https://github.com/esp-mosaico/esp-mosaico-vibe/tree/1872fd88c01d7807556d01fd2a19864e40a307c9) | `1872fd88` |
| [BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/5f88b91e1be055d1d3674364123b2779a1758377) | `5f88b91e` |
| [Mosaico Utils](https://github.com/esp-mosaico/esp-mosaico-utils/tree/be151ae047014e79a9c7ae0092dd203844499003) | `be151ae0` |
| [Raylib Lite Engine](https://github.com/espressif2022/raylib-lite-engine/tree/99acdc58ee43380ef1c7f6eb215c06ee70af8dd8) | `99acdc58` |

## 2　生成中文字体并启动双屏模拟器

使用系统 Python 安装 Pillow。字形脚本默认读取 Windows 系统字体 `C:/Windows/Fonts/NotoSansSC-VF.ttf`。如果在其他位置安装了 Noto Sans SC 可变字体，请先设置环境变量 `SNAP_FONT` 指向对应的 TTF。脚本扫描界面文字，在 `build-host/type.inc` 生成字形表。修改中文文案后应重新生成。

```powershell
python -m pip install Pillow
python assets_src/prepare_type.py
```

模拟器需要兼容的 C 编译器。Windows x64 没有 GCC 时，可以在应用目录执行以下命令。启动脚本会自动选用本地 Zig 和仓库内的适配器。

```powershell
python -m pip install --only-binary=:all: --target .codex-runs/host-cc ziglang==0.13.0
```

```powershell
.\tools\simulator\Run-M3.ps1 -Port 8462
```

打开 [双屏模拟器](http://127.0.0.1:8462/)。端口占用时可以换用其他端口。按 Ctrl+C 结束。

- 「模拟吸合」进入大厅。两端各自准备后点「拉开设备」。第一次试玩也可以直接点「随机开局」。
- 「教学示例」使用种子 1499，编号为 `S39-3A9`。从三线页点「返回」，打开四线面板，同时把专家手册切到四线，便能重现首页画面。
- 「换题重开」保留角色、难度、当前面板与手册页，清空进度和标记。
- 「模拟断联」用于检查提示和重连。计时由现场端掌握，专家标记只存在本机。

## 3　验证

以下命令在应用目录执行。先生成字形表再配置 CMake，否则不会创建 `test_render`。主机测试需要 CMake 和本机 C11 工具链。Windows 上可使用 Visual Studio 2022 的 C++ 生成工具。

```powershell
python assets_src/prepare_type.py
cmake -S tests/host -B build-host
cmake --build build-host --config Release
ctest --test-dir build-host -C Release --output-on-failure
.\tools\simulator\Run-M3.ps1 -Mode check
.\tools\simulator\Run-M3.ps1 -Mode replay
```

`check` 通过真实双端触摸输入运行场景，输出原生画面及状态到 `build-host/m3/`。`replay` 通过项目 CLI 回放 [869 帧轨迹](../tools/simulator/walkthrough.json)，核对零失误通关、两端副本、状态哈希和最终画面 SHA-256。两次检查要使用同一版代码与字体。

## 4　实机固件

设备目标为 `esp32s31`。安装工作区要求的 ESP-IDF 提交 `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`，激活其环境。下列命令从应用目录返回工作区根目录，先检查 SDK，再编译。实机和模拟器使用相同的字形表。

```powershell
Set-Location ../..
git -C $env:IDF_PATH rev-parse HEAD
$project = 'projects/snap_defuse'
$runner = './submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py'
python $runner --project $project doctor
python $runner --project $project build
python mosaico.py iris status --all --json
python mosaico.py iris list --project $project --details --json
```

保留原有 Vibe Mode 和分区布局。安装前检查设备归属及实时身份，保存需要的日志和有效崩溃记录。按工作区的[更新方式说明](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/mosaico-cli_CN.md#选择更新方式)选择流程。下面是已配备 Vibe Mode 的设备安装完整应用包的示例。更新会重启设备并替换当前应用。每次仅指定一台，两台须使用相同的固件。

```powershell
$device = '<从实时设备列表取得的完整 ID>'
python mosaico.py iris claim --project $project --device-id $device --json
python mosaico.py iris device-status --project $project --device-id $device --json
python mosaico.py iris system-update --project $project --device-id $device --json
python mosaico.py iris device-status --project $project --device-id $device --json
```

确认同一设备重新上线，运行 `snap_defuse`，启动 ID 更新，版本和 ELF 校验值相符。启动日志应出现 `SDM3 first frame 480x480 healthy=ESP_OK`。分开放平完成校准后，再按[首页流程](../README.md)组队试玩。

版本号在 `CMakeLists.txt` 与 `sdkconfig.defaults` 中声明。已有构建目录还会读取 `build/sdkconfig.m3`，发布前核对应用描述符与更新包版本是否一致。

## 5　同步采集与分析

每台设备单独打开一个终端，以不同的设备 ID 运行 `python mosaico.py iris logs --project projects/snap_defuse --device-id <ID> --json`。将两路 JSONL 保存到同一目录，文件名分别为各自的 `<设备尾号>-stream.jsonl`。每端可用同一命令加 `--snapshot` 保存含本次启动首帧的 `<设备尾号>-post.jsonl`，用于排除网关历史记录。

从应用目录分析一轮完整记录。若没有启动快照，去掉 `--from-post` 并手动核实时间范围。

```powershell
python tools/board/report.py ./snap-runs/session --from-post
python tools/board/gestures.py ./snap-runs/session
```

第一个脚本输出事件时间线、配对结果和摘要。第二个脚本从时间线提取现场端手势和各阶段刷新样本。两路接收时间差包含 USB 和网关延迟。原始日志、设备截图和网关状态可能包含硬件标识，建议留在本地。历史磁吸回放有单独的[采集约束](../components/app_link/README.md)。

[开发进展](progress.md) · [应用质量工具](../tools/quality/README.md) · [工作区游戏指南](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/game-development_CN.md)
