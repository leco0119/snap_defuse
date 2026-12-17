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
- 「防火墙试玩」直达随机地图。完整流程从大厅用箭头切换到「防火墙突围」，再准备、拉开。专家点选「防火墙」查看图纸。单人测试可按住键盘 A 或 B 操作专家开关，同时用方向键移动。键盘事件转换成两路触摸，交换角色后跟随各自屏幕。
- 「教学示例」使用种子 1499，编号为 `S39-3A9`。从三线页点「返回」，打开四线面板，同时把专家手册切到四线，便能重现[四线教学题](images/03-serial.png)。
- 「换题重开」保留角色、难度、当前面板与手册页，清空进度和标记。
- 「模拟断联」用于检查提示和重连。计时由现场端掌握，专家标记只存在本机。
- 「04 磁吸终局」直接进入随机放电题。双方在自己的只读表中按搭档颜色和失误数找方向，用屏幕外的按钮模拟吸合。点击「拉开设备」并保持分开 600 毫秒，才能再次对接。

## 3　验证

以下命令在应用目录执行。先生成字形表再配置 CMake，否则不会创建 `test_render`。主机测试需要 CMake 和本机 C11 工具链。Windows 上可使用 Visual Studio 2022 的 C++ 生成工具。

```powershell
python assets_src/prepare_type.py
cmake -S tests/host -B build-host
cmake --build build-host --config Release
ctest --test-dir build-host -C Release --output-on-failure
.\tools\simulator\Run-M3.ps1 -Mode check
.\tools\simulator\Run-M3.ps1 -Mode replay
.\tools\simulator\Run-M3.ps1 -Mode firewall
```

`check` 通过双端触摸和模拟接触运行场景，输出原生画面及状态到 `build-host/m3/`。覆盖两次放电、失误后换边、断联重查和极速模式失败复盘。`replay` 通过项目 CLI 回放 [993 帧轨迹](../tools/simulator/walkthrough.json)，核对零失误通关、两端副本、状态哈希和最终画面 SHA-256。两次检查要使用同一版代码与字体。

回放中的吸合动作码 20、21、25、26 分别表示第一台设备使用右、左、顶、底边，第二台使用相对的边。22 为分离，23 切换模拟断联，24 模拟同名边错误。模拟器按钮按角色映射，换角后两台设备的动作也相应互换。

`firewall` 用两路触摸先过地图再解四线，重试后交换角色，反向走图并改变解题顺序。还会检查关门回退、超时、断联、激光、重复触摸和失败复盘。原生截图、场景轨迹和状态写入 `build-host/m4/`。脚本再用项目 CLI 回放首局，核对两端状态、零失误结算和最终画面。主机测试 `test_firewall` 另行枚举全部 48 种开局，`test_radio` 注入丢包与重复包。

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

若 Windows 终端默认使用 GBK，启动期间的异常字符可能中断日志导出。采集前在两个终端分别设置 UTF-8，将 JSONL 保存为 UTF-8。

```powershell
$env:PYTHONIOENCODING = 'utf-8'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
```

从应用目录分析一轮完整记录。若没有启动快照，去掉 `--from-post` 并手动核实时间范围。

```powershell
python tools/board/report.py ./snap-runs/session --from-post
python tools/board/gestures.py ./snap-runs/session
```

第一个脚本输出事件时间线、配对结果和摘要。第二个脚本从时间线提取现场端手势和各阶段刷新样本。两路接收时间差包含 USB 和网关延迟。原始日志、设备截图和网关状态可能包含硬件标识，建议留在本地。历史磁吸回放有单独的[采集约束](../components/app_link/README.md)。

### 核对两次磁吸放电

1. 在 `timeline.csv` 按 `session` 找同一次 `MAGLAB attached`。核对两端的 `local` 和 `peer` 互换，`rot=0`。同一会话每端只应有一次 `MAGLAB counted`，两端的 `total` 相同。仅出现单端 `contact` 不能算成功。
2. 查看 `SDGAME`。第一次正确对接后两端均为 `vents=1`。拉开后 `dock=0`，持续在线分开 600 毫秒后 `can=1`。第二次正确对接产生新会话，两端均为 `vents=2 result=1`。接错则检查 `err` 只加一、`vents` 保持原值。累计吸合数还包含组队，不能用它推断放电进度。
3. 用同一台设备的 `board_ms` 计算从 `candidate` 到 `attached` 的等待时间、从 `attached` 到 `detached` 的保持时间。USB 重新接入时，积压的日志可能一起到达。报告按主机接收时间在 4 秒内匹配，超过窗口的记录需要按局次、会话、状态变化顺序与剩余时间交叉核对。最后比对两端的 `SDSPLIT`。[1.4.2 实测结果](progress.md#142-双机放电通关)

### 判断机器人是否过门

先按同一局的时间顺序核对 `timeline.csv`。专家端按下开关会记录 `SDINPUT op=9`。现场端 `SDFW role=A` 中的 `gate` 表示已生效的门，`left` 是剩余毫秒数。格子编号仅用于日志，从左上角按行由 0 开始计数。

| 门 | 开门信号 | 现场端两次有效点按后的 `pos` 变化 |
| --- | --- | --- |
| A | `gate=1` | 向右 16 → 17 → 18，向左反过来 |
| B | `gate=2` | 向下 1 → 6 → 11，向上反过来 |

一次 `move_right` 只表示提交了向右移动。要确认过门，需要看到机器人进门再到达对侧，关门后仍在对侧。关门时若还在门格中，会出现 `note=10` 并退回入口。若只有一次移动，检查第二次 `SDTOUCH` 是否点在门另一侧相邻的格子上，按下和抬手是否在同一格，期间是否滑出该格或触发回退。

[开发进展](progress.md) · [应用质量工具](../tools/quality/README.md) · [工作区游戏指南](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/game-development_CN.md)
