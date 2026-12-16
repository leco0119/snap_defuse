# 咔嗒拆弹 · Snap & Defuse

两台 ESP-Mosaico，一人看接线面板，一人查专家手册。**吸合组队，拉开计时，再把两台设备按约定的方向拼回去。** 两位玩家掌握不同的线索，只有说清楚各自看到了什么，才能一起通关。

**当前版本 1.3.2 · M3 第一关可玩**　[开发进展与实测](docs/progress.md) · [开发计划](docs/plan.md) · [原始游戏设计 v2.0](docs/game-design-v2.en.md) · [搭建与测试](docs/development.md)

![四线教学题双屏画面。左侧现场端有红白红蓝四根线，右侧专家手册提示询问编号的最后一位](docs/images/03-serial.png)

> “从上往下，红、白、红、蓝。”<br>
> “看你屏幕顶部的编号，最后一位是几？”<br>
> “9。”<br>
> “那就选最后一条红线，从上往下第三条。”

## 玩一局

1. **组队**　两台设备分开放平，校准完成后正向左右吸合。橙色是现场端，青色是专家端。可以在大厅交换角色。
2. **开局**　双方各点一次「准备就绪」，看到分离提示后拉开设备。稳定分开 600 毫秒后开始倒计时。
3. **接线**　现场端点开面板，从上到下报颜色。专家从上往下找到第一条符合的规则，点按可做标记。现场端沿选中的线短划，出现「松手剪断」后松手。
4. **对接**　完成三线和四线两题后，现场端报出核心颜色与失误次数。专家查表，以现场端的左右为准指挥吸合。方向错了先分开，再按「有失误」列重查。

| 模式 | 时限 | 失败条件 |
| --- | ---: | --- |
| 接线初训 | 120 秒 | 时间耗尽或第 3 次失误 |
| 极速接线 | 60 秒 | 时间耗尽或第 2 次失误 |

两种模式共用第一关的接线模块。实机使用同一份固件，通过 ESP-NOW 交换状态，支持音效和振动。终局目前只使用左右正向吸合。

## 在电脑上试玩

将本仓库克隆到 [ESP-Mosaico Vibe](https://github.com/esp-mosaico/esp-mosaico-vibe) 工作区的 `projects/snap_defuse`。首次使用请先按[开发指南](docs/development.md)准备引擎、编译器与中文字体。

```powershell
# 从工作区根目录运行
Set-Location projects/snap_defuse
.\tools\simulator\Run-M3.ps1
```

打开 [本机双屏模拟器](http://127.0.0.1:8462/)，点「教学示例」进入固定题，或点「随机开局」。模拟器和实机共用 C 语言规则与 RGB565 绘制代码，每块屏幕为 480 × 480 像素。

## 从哪里读代码

| 关注点 | 入口 |
| --- | --- |
| 出题、规则、计时与结算 | [app_game](components/app_game/README.md) |
| 画面、手册与触摸手势 | [app_game_runtime](components/app_game_runtime/README.md) |
| 双机状态、无线帧和角色交接 | [app_game_sync](components/app_game_sync/README.md) |
| 磁吸方向和双端确认 | [app_link](components/app_link/README.md) · [snap_link](components/snap_link) |
| 显示、音效、振动与实机入口 | [app_display](components/app_display/README.md) · [app_play](components/app_play/README.md) · [main](main/README.md) |
| 测试、双屏模拟与日志分析 | [主机测试](tests/host) · [模拟器](tools/simulator) · [分析工具](tools/board) |

下一阶段 **M4** 计划用一张 5 × 5 地图验证实时协作。专家按住开关，现场端才能穿过对应的门。详见[开发计划](docs/plan.md)。

项目保留了早期 Snap Lab 的界面资源。DejaVu 字体的授权说明见[随附许可证](components/app_lab/ui/fonts/LICENSE)。中文字体在本地生成，仓库不包含系统字体文件。
