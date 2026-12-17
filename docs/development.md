# 搭建、测试与装机

这是一个 ESP-Mosaico 应用仓库。模拟器、主机测试和固件构建都从上级工作区取得依赖。请保持 `esp-mosaico-vibe/projects/snap_defuse` 的目录关系。

> 先查 `CMakeLists.txt` 中的应用版本。公开源码 1.4.2 支持接线、激光防火墙和两次磁吸放电。符文、触觉和同步锁的操作与测试记录分别对应 1.5、1.6 和 1.7 系列开发版。本机试玩链接需要先启动对应版本的模拟器。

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
- 「双轴试玩」打开大厅第 6 项「双轴同步锁」。用鼠标或触屏拖动各自的滑杆，F 和 J 分别按下现场端与专家端的同步键。[双屏示例与操作路线](sync-interaction.md)
- 「符文试玩」打开现场端键盘和专家端符文表。完整流程从大厅第 4 项「符文密语」进入。[双屏操作示例](m5-interaction.md)
- 「触觉试玩」打开大厅第 5 项「触觉脉冲」。按住空格，方向键模拟倾斜，拖动「幅度」滑杆调角度。用 Tab 聚焦滑杆后可用方向键每次调 1°。三拍由浏览器用声音模拟。点「触觉示例」重现种子 40。[双屏操作示例](tactile-interaction.md)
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

以下回放按版本选用。1.5 系列加入 `runes`，1.6 系列加入 `tactile`，1.7 系列加入 `sync`。

```powershell
.\tools\simulator\Run-M3.ps1 -Mode runes
.\tools\simulator\Run-M3.ps1 -Mode tactile
.\tools\simulator\Run-M3.ps1 -Mode sync
```

`check` 通过双端触摸和模拟接触运行场景，输出原生画面及状态到 `build-host/m3/`。覆盖两次放电、失误后换边、断联重查和极速模式失败复盘。`replay` 通过项目 CLI 回放 [993 帧轨迹](../tools/simulator/walkthrough.json)，核对零失误通关、两端副本、状态哈希和最终画面 SHA-256。两次检查要使用同一版代码与字体。

回放中的吸合动作码 20、21、25、26 分别表示第一台设备使用右、左、顶、底边，第二台使用相对的边。22 为分离，23 切换模拟断联，24 模拟同名边错误。模拟器按钮按角色映射，换角后两台设备的动作也相应互换。

`firewall` 用两路触摸先过地图再解四线，重试后交换角色，反向走图并改变解题顺序。还会检查关门回退、超时、断联、激光、重复触摸和失败复盘。原生截图、场景轨迹和状态写入 `build-host/m4/`。脚本再用项目 CLI 回放首局，核对两端状态、零失误结算和最终画面。主机测试 `test_firewall` 另行枚举全部 48 种开局，`test_radio` 注入丢包与重复包。

`runes` 先走一局固定种子 40 的符文、四线、两次放电，再交换角色测误按、断联、失败和超时。脚本使用两个指针操作 C 画面，输出在 `build-host/m5/`，并调用 CLI 回放首局，比对双端快照序号、终态和最终画面。主机测试 `test_runes` 穷举标记组合，`test_render` 检查 30 个格子的命中和局部绘制。

`tactile` 通过原生指针和 IMU 事件验证长按、姿态锁定与回落、分秒判定、脉冲重播、频段拖动、返回、断线、交换角色与两种完成顺序。结果和回放写入 `build-host/tactile/`。从配对页可打开[随机题](http://127.0.0.1:8462/?play=tactile)、[重力示例](http://127.0.0.1:8462/?play=sample)或[脉冲示例](http://127.0.0.1:8462/?play=pulse)。动作码 46、47 使用同一种子 40，分别打开重力按钮与脉冲解码。已有对局会保留，切换链接前可点「重置」。修改 `components/` 或 `tools/simulator/` 下的 C 源码后重新启动进程，避免页面已更新而原生程序仍是旧版。

`sync` 验证两种模块顺序、换角、单次与连续拖动、碰撞回弹、同步超时、重试、断联和两次放电。在 `build-host/sync/` 保存原生画面、输入和回放。动作码 48 为随机双轴题，49 为固定种子 40。主机测试 `test_sync_lock` 检查 10 万个种子的可达性及 650/651 毫秒边界，`test_radio` 覆盖丢包、重复帧和专家快速连按的顺序。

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

只做本机打包时，先检查应用构建目录中的 `CMakeCache.txt` 已配置可用的 `ESP_IRIS_PYTHON`。在上级工作区运行 `cmake --build projects/snap_defuse/build --target system-update-bundle` 生成 `build/snap_defuse-system-update.irisfw`。普通应用构建只更新镜像，目录里已有的安装包可能仍是旧版本。打包工具会将分区表补齐到 4,096 字节再计算校验值。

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

第一个脚本输出事件时间线、配对结果和摘要。1.5.0 的 `SDGAME` 增加任务号和符文进度，配对时同时核对 `mission`、`rune` 和 `vents`，旧记录中缺失的字段留空。第二个脚本提取现场端手势和各阶段刷新样本。符文操作在 `gestures.csv` 中标为 `rune_*`，提交时 `row` 为从左上到右下的键位 1 至 4。是否按对需核对 `SDRUNE` 和失误数。两路接收时间差包含 USB 和网关延迟。原始日志、设备截图和网关状态可能包含硬件标识，建议留在本地。历史磁吸回放有单独的[采集约束](../components/app_link/README.md)。

### 核对两次磁吸放电

1. 在 `timeline.csv` 按 `session` 找同一次 `MAGLAB attached`。核对两端的 `local` 和 `peer` 互换，`rot=0`。同一会话每端只应有一次 `MAGLAB counted`，两端的 `total` 相同。仅出现单端 `contact` 不能算成功。
2. 查看 `SDGAME`。第一次正确对接后两端均为 `vents=1`。拉开后 `dock=0`，持续在线分开 600 毫秒后 `can=1`。第二次正确对接产生新会话，两端均为 `vents=2 result=1`。接错则检查 `err` 只加一、`vents` 保持原值。累计吸合数还包含组队，不能用它推断放电进度。
3. 用同一台设备的 `board_ms` 计算从 `candidate` 到 `attached` 的等待时间、从 `attached` 到 `detached` 的保持时间。USB 重新接入时，积压的日志可能一起到达。报告按主机接收时间在 4 秒内匹配，超过窗口的记录需要按局次、会话、状态变化顺序与剩余时间交叉核对。最后比对两端的 `SDSPLIT`。[1.4.2 实测结果](progress.md#142-双机放电通关)

### 核对双轴同步锁

保留两端本轮启动快照与连续日志，先运行上面的两个脚本，再运行下列命令。

```powershell
python tools/board/sync_lock.py ./snap-runs/session
python -m unittest discover -s tools/board -p test_sync_lock.py
```

- `gestures.csv` 以一次触摸为单位。双轴题中 `axis_x` 为专家横杆，`axis_y` 为现场竖杆，`trigger` 表示按键。按键在按下时触发，成功切换阶段后松手的 `cancel=1` 不会撤销已生效的按键。
- `sync-inputs.csv` 以采样序号为单位。先按局次、种子、角色、序号配对。用 `down=0` 的 `value` 与 `remote_value` 核对松手位置。没有同序号回传的中间采样可能被新位置覆盖，不能直接计为丢包。横轴的 `ack_ms` 使用专家本机时钟，包含排队、传输和现场处理。纵轴由现场直接处理。
- `sync-frames.csv` 记录 LCD 提交。只对本轴实际改变、数值和序号匹配的画面计时。跨机采用专家触摸、现场接收、专家确认的因果顺序以及纵轴反向样本给时钟差划定范围，假设单局内偏移稳定。没有可用范围时留空。`remote_lcd_est_ms` 取范围中点，包含绘制和 LCD 提交，不能当作单向无线传输耗时。
- `sync.json` 记录角色、延迟分布、按键结果与分段统计。按键差值以现场端 `SDSYNC delta_ms` 为准。用两端的 `epoch`、`note`、`x`、`y` 复核同一次判定，再查 `SDGAME` 和 `SDSPLIT` 确认通关。[首测数据](progress.md#170-双轴同步锁首测)

### 核对重力按钮与三拍

`report.py` 同时导出 `buttons.csv`、`bands.csv` 和 `pulses.csv`。旧固件未提供的字段留空。

- `buttons.csv` 每次松手或取消占一行。1.6.1 在清除按压状态之前保存锁定标志。核对 `event=0`、`valid=1` 和 `held_ms≥350` 的松手记录。灯带 `strip=0/1/2/3` 对应左倾、右倾、前倾、放平。只有 `margin=1`、`lock=1` 且 `error=0` 才能确认这一按直接受益于容差。按住期间回落后又回到原范围的情况见 `SDTILT`。
- `bands.csv` 按设备、局次和种子编号。只统计实际锁定，滑块改选不算提交。1.6.1 记录基础频段 `base`、两项加成 `frk` 和 `vowel`、目标 `target` 和所选 `band`。评估专家提示时，只比较需要加成的题第一次提交的结果，并结合玩家反馈。专家可以直接读表，未点选不能说明没有看手册。
- `pulses.csv` 每次马达开启占一行。查看 `interrupted` 区分中断与正常结束。若关断日志还未到达，宽度留空。每次重播的第一拍不计算间隔。

1. 两台使用 1.6.0，启动时应记录 `SDIMU start=ESP_OK sample_ms=20`、`SDIMU raw_mg` 的有效读数，以及 `SDHW sensors=1 motor=1`。配对画面的 `cal=1` 代表磁吸校准完成。右侧贴桌点机器人成功时另有 `SDIMU align=right`，其中 `axis` 的正负号表示方向，绝对值 1、2 分别表示 X、Y。
2. 大厅第 05 项对应 `mission=4`。现场端进入重力按钮后检查 `SDTILT` 的 `valid`、横滚角 `roll`、前倾角 `pitch` 和 `lock`。用 `SDBUTTON` 核对松手时的角度、按压毫秒数和剩余时间。错误码 1 至 5 依次表示应短按、应长按、姿态、松手时机、频段。取消按压不计错。
3. 按现场端的 `SDPULSE play` 分组。每遍完整三拍要看到 3 组开关事件。用同一块板的 `at` 计算指令间隔，用 `width` 核对 140 和 420 毫秒两档。相邻拍之间留 180 毫秒。中断单列，驱动日志只能证明马达指令是否成功，长短能否辨认要由玩家确认。
4. 用 `SDBAND` 核对提交的频段，并比较两端同局 `SDGAME` 的 `done`、`err`、`band`、`cause` 和 `vents`。完成位 1 表示按钮，2 表示脉冲，3 表示两项完成。结算时检查两端 `SDSPLIT` 的 `gravity`、`pulse`、`elapsed`。若先做脉冲也按字段名核对。

### 判断机器人是否过门

先按同一局的时间顺序核对 `timeline.csv`。专家端按下开关会记录 `SDINPUT op=9`。现场端 `SDFW role=A` 中的 `gate` 表示已生效的门，`left` 是剩余毫秒数。格子编号仅用于日志，从左上角按行由 0 开始计数。

| 门 | 开门信号 | 现场端两次有效点按后的 `pos` 变化 |
| --- | --- | --- |
| A | `gate=1` | 向右 16 → 17 → 18，向左反过来 |
| B | `gate=2` | 向下 1 → 6 → 11，向上反过来 |

一次 `move_right` 只表示提交了向右移动。要确认过门，需要看到机器人进门再到达对侧，关门后仍在对侧。关门时若还在门格中，会出现 `note=10` 并退回入口。若只有一次移动，检查第二次 `SDTOUCH` 是否点在门另一侧相邻的格子上，按下和抬手是否在同一格，期间是否滑出该格或触发回退。

[开发进展](progress.md) · [应用质量工具](../tools/quality/README.md) · [工作区游戏指南](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/game-development_CN.md)
