<h1 align="center">咔嗒拆弹 · Snap&nbsp;&amp;&nbsp;Defuse</h1>

<p align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/showcase/pairing.png">
    <img src="docs/images/showcase/pairing.webp" width="960" alt="咔嗒拆弹组队首页，橙色和青色机器人在两块 Mosaico 屏幕上等待吸合">
  </picture>
</p>

<p align="center"><strong>两个人，两块屏。吸合组队，拉开计时。</strong></p>

<p align="center">
  <a href="https://github.com/leco0119/snap_defuse/releases/download/v2.1.1/snap_defuse-2.1.1.irisfw"><img src="docs/images/showcase/download.svg" width="172" alt="下载固件 2.1.1"></a>&nbsp;&nbsp;<a href="docs/install.md"><img src="docs/images/showcase/install.svg" width="128" alt="安装指南"></a>
</p>

<p align="center">
  <a href="docs/development.md">在电脑上试玩</a>　·　<a href="docs/play.md">玩家手册</a>　·　<a href="docs/maze.md">六张迷宫地图</a>
</p>

## 项目简介

**你看得见炸弹，搭档看得懂手册。** 《咔嗒拆弹》是一款为两台 ESP-Mosaico 设计的中文双人合作解谜游戏。试着只看自己的屏幕，靠说话、触摸、倾斜和磁吸，在倒计时结束前一起拆弹。两台设备通过 ESP-NOW 直接通信，玩的时候不需要路由器、手机或电脑。

| [十关战役](docs/play.md#十关战役) | [自由挑战](docs/play.md#自己出题) | [红外迷宫](docs/maze.md) |
| :--- | :--- | :--- |
| 从接线起步，最后挑战四个模块、零失误通关。 | 自选两到四个模块，用四位挑战码约朋友比时间。 | 六张图任选。一个人控上下，一个人控左右。 |

## 核心玩法

### 第一道题，你会剪第几根？

> **现场**　「从上往下，红、白、红、蓝。」
>
> **专家**　「等等，编号最后一位是几？」

左屏有编号，右屏有规则。从上往下读，遇到第一条符合的就停。

![左屏是四根彩线和编号 S39-3A9，右屏是专家的四线规则表](docs/images/wires.png)

<details>
<summary><strong>想好了吗？展开看剪线结果</strong></summary>

**剪第三根。** 编号末位是 9，面板上有两根红线。手册第一条说的是「最后一条红线」，所以要剪第三根。沿着它横划一小段，看到「松手剪断」就松手。

![第三根红线从中间断开，现场端显示已完成，专家端进入放电](docs/images/showcase/answer.png)

</details>

### 换一块面板，换一种配合

<table>
<tr>
<td width="50%" valign="top">
<a href="docs/images/showcase/runes.png"><img src="docs/images/showcase/runes.png" alt="现场端的四枚符文和专家端标出顺序的符文表"></a>
<p><strong>古代符文</strong>　「沙漏后面是锚。」</p>
现场描述四个图案，专家找出包含它们的那一列，报出顺序。只有现场端需要点按符文。
</td>
<td width="50%" valign="top">
<a href="docs/images/showcase/gate.png"><img src="docs/images/showcase/gate.png" alt="专家按住 A 门开关，现场端的机器人正穿过闸门"></a>
<p><strong>激光防火墙</strong>　「先别松，我还在门里！」</p>
现场看得见巡逻激光，专家看得见墙。通过 ESP-NOW 同步开关，专家按住闸门，现场趁机穿过。
</td>
</tr>
<tr>
<td width="50%" valign="top">
<a href="docs/images/showcase/gravity.png"><img src="docs/images/showcase/gravity.png" alt="现场按住黄色按钮，专家根据绿色灯带查倾角和松手时机"></a>
<p><strong>重力按钮</strong>　「往前倾，看到 2 就松手。」</p>
现场按住按钮，报出灯带颜色。专家指挥方向、角度和松手时机，IMU 加速度计读取真实倾角。
</td>
<td width="50%" valign="top">
<a href="docs/images/showcase/pulse.png"><img src="docs/images/showcase/pulse.png" alt="现场选择频段，专家查三拍长短和两项频段加成"></a>
<p><strong>触觉脉冲</strong>　「短、长、长。灯是亮的。」</p>
现场用手感受马达的三拍振动。专家查节奏，再核对 FRK 圆灯和编号，算出最终频段。关闭振动时可看灯光。
</td>
</tr>
<tr>
<td width="50%" valign="top">
<a href="docs/images/showcase/sync.png"><img src="docs/images/showcase/sync.png" alt="现场端看到红色障碍与竖杆，专家端看到绿色目标与横杆"></a>
<p><strong>双轴同步锁</strong>　「再往左一点。停！」</p>
现场拖竖杆避开红区，专家拖横杆对准绿框。准星到位后，两人按下同步键的时间最多相差 650 毫秒。
</td>
<td width="50%" valign="top">
<a href="docs/images/showcase/discharge.png"><img src="docs/images/showcase/discharge.png" alt="双方互报紫色和红色核心，零失误时两台都查到左边"></a>
<p><strong>双人放电</strong>　「你也是左边？我转半圈。」</p>
每台用两颗 BMM150 磁力计识别贴合边。互报颜色，各自查表。第一次接对只完成一半，分开后再来一次。
</td>
</tr>
</table>

### 红外迷宫，两个人控制同一颗球

<p align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/showcase/rotor.png">
    <img src="docs/images/showcase/rotor.webp" width="960" alt="旋转风车双屏演示，两人倾斜设备让球穿过旋转光束，停稳点亮铜环，到达右上角并同步断电">
  </picture>
</p>

**「我往上，你往右。进铜环，一起放平。」** 现场端压低上沿，专家端压低右沿，球就会斜着向右上滚。球停下了，激光还在转。等风车叶片划过，再一起冲向闪电标记，同步按下断电键。

[挑一张图练习](docs/maze.md#六张地图) · [查看移动安全区的走法](docs/maze.md#06-移动安全区)

## 如何使用

1. **装好两台。** 按[安装指南](docs/install.md)逐台安装[正式版 2.1.1](https://github.com/leco0119/snap_defuse/releases/tag/v2.1.1)。分开放平，等两台都显示「校准完成」。手边没有设备也可以用[双屏模拟器](docs/development.md)试玩。
2. **吸合选关。** 侧边吸合后，橙色是现场端，青色是专家端。第一次建议选「01 接线初训」。想直接玩上面的风车，从 01 向左翻一次，再点地图 04。
3. **准备，拉开。** 两边都点「准备就绪」，再拉开设备。战役后五关在大厅只展示难度组合。开局时现场端用 ESP 硬件随机数抽题，两台用相同的种子生成面板和手册。
4. **最后两次放电。** 现场端在最后 10 秒会每秒响一声。解完所有模块，互报核心颜色，查表完成[两次放电](docs/play.md#两次放电)。迷宫单图练习在同步断电后结束。

**无线组队**　配对页上两人分别长按「无线组队」1.5 秒。放电时向查到的边滑动，两人松手相差不超过 1.5 秒。

**换搭档再玩**　NVS 在设备上保存成绩和偏好。重新组队时分别合并最快用时和最高星级。通过第 05 关后，现场端还可以在大厅打开「自由」，自己出题。

## 设计理念

两块 **480 × 480** 方屏分别是一台拆弹仪和一本电子手册。现场端用深色点阵、琥珀橙和闪电图标，专家端用蓝色图纸方格、薄荷青和书本图标。两边共用一套状态色。

![现场端琥珀橙，专家端薄荷青。文字用象牙白，操控焦点用亮蓝，进行中用黄色，完成用绿色，警报用红色](docs/images/palette.svg)

| 设计规范 | 在屏幕上怎样使用 |
| --- | --- |
| [颜色与形状](components/app_game_runtime/sd_theme.h) | 放电核心用红、白、紫三色，旁边写明颜色名。FRK 用圆灯，联网用三格信号条。 |
| [字体](assets_src/prepare_type.py)与[计时器](components/app_game_runtime/illustrations.c) | Noto Sans SC，字重 750。以 40、28、22、18、15 px 为五档字号。倒计时单独绘制七段数字，剩余 30 秒时由暖白转红。 |
| [布局与触控](components/app_game_runtime/sync_view.c) | 间距基准 8 px，外边距基准 24 px，标签、按键、卡片的基准圆角为 6、12、20 px。竖杆放左侧，横杆放下方，手指避开准星和同步键。 |

## 从哪里读代码

想跟着第一道接线题读源码，可以从 [触摸手势](components/app_game_runtime/screens.c) 进入 [接线规则](components/app_game/wires.c)，再看 [对局状态机](components/app_game/app_game.c) 怎样记录断线和失误。

| 想了解什么 | 代码入口 |
| --- | --- |
| 设备如何启动游戏 | [程序入口](main/main.c) · [设备主循环](components/app_play/app_play.c) · [声音](components/app_play/sound.c) |
| 两端怎样组队、同步和保存成绩 | [磁吸识别](components/app_link/README.md) · [对局同步](components/app_game_sync/README.md) · [NVS 存档](components/app_play/score_store.c) |
| 怎样出题、绘制两种角色的画面 | [抽题与挑战码](components/app_game/operations.c) · [界面与手势](components/app_game_runtime/README.md) · [角色底纹](components/app_game_runtime/paint.c) |
| 倾斜设备时，小球如何穿过激光 | [倾角](components/app_play/motion.c) · [运动和碰撞](components/app_game/maze.c) · [六张地图](components/app_game/maze_maps.c) |
| 如何在电脑上运行和构建 | [开发指南](docs/development.md) · [双屏模拟器](tools/simulator/pair.c) |

## 项目许可

游戏的 C 源码和头文件采用 [Apache License 2.0](LICENSE)。中文界面使用 [Noto Sans SC](licenses/NotoSansSC-OFL.txt) 生成字形，随附的 [DejaVu 字体](components/app_lab/ui/fonts/LICENSE) 按其各自许可使用。
