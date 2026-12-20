# 给两台 Mosaico 安装《咔嗒拆弹》

[首页](../README.md) · [第一次玩](play.md) · [在电脑上试玩](development.md)

准备两台支持 Vibe Mode 的 ESP-Mosaico 和一根可以传数据的 USB 线。**两台都装同一个包，每次只连一台。** 安装会替换选中设备的应用并重启，请先保存需要保留的内容。已装好游戏的玩家可以直接看[组队步骤](play.md#从组队到开局)。

## 获取固件

从 [2.1.1 正式首发页](https://github.com/leco0119/snap_defuse/releases/tag/v2.1.1) 下载以下两个文件，放在同一目录。

- [snap_defuse-2.1.1.irisfw](https://github.com/leco0119/snap_defuse/releases/download/v2.1.1/snap_defuse-2.1.1.irisfw) 是可直接安装的更新包，无需解压。
- [SHA256SUMS.txt](https://github.com/leco0119/snap_defuse/releases/download/v2.1.1/SHA256SUMS.txt) 用来核对下载内容。发布页的 Source code 压缩包供阅读和编译使用。

在下载目录打开 PowerShell，执行以下命令。后续操作请留在这个窗口，以便保留 `$bundle` 的完整路径。

```powershell
$bundle = (Resolve-Path -LiteralPath .\snap_defuse-2.1.1.irisfw).Path
$expected = ((Get-Content -LiteralPath .\SHA256SUMS.txt -First 1) -split '\s+')[0]
if ((Get-FileHash -LiteralPath $bundle -Algorithm SHA256).Hash -ne $expected) {
    throw '校验不通过，请重新下载固件和校验文件'
}
```

## 准备安装工具

安装使用 [ESP-Mosaico 工作区](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/README_CN.md) 的 `mosaico.py`。第一次使用请按[准备工作区](development.md#准备工作区)操作一次，然后回到含有 `mosaico.py` 的 `esp-mosaico-vibe` 根目录。安装下载包可跳过字体生成、模拟器和编译步骤。

本指南适用于已有 Vibe Mode 的设备。全新空白设备请先按官方[设备模式说明](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/device-modes_CN.md)完成初始化。

## 逐台安装

1. 连接第一台。列出设备，核对完整的 `device_id`。如果设备正由其他项目使用，先结束相应操作。

   ```powershell
   $project = 'projects/snap_defuse'
   python mosaico.py iris status --all
   python mosaico.py iris list --project $project --details
   ```

2. 输入刚才的 ID，确认选中的设备在线。若 ID 不符或存在未完成的更新，先停在这一步。

   ```powershell
   $id = Read-Host '请输入刚连接的设备完整 ID'
   python mosaico.py iris claim --project $project --device-id $id
   python mosaico.py iris device-status --project $project --device-id $id
   ```

3. 使用已校验的本地包。更新期间保持连接，等待命令完成和设备重启。

   ```powershell
   python mosaico.py iris system-update --device-id $id --bundle $bundle
   ```

4. 重新查询，确认 `project_name` 是 `snap_defuse`、`app_version` 是 `2.1.1`。看到配对页后，断开第一台，换上第二台，从第 1 步重新读取 ID。

   ```powershell
   python mosaico.py iris device-status --project $project --device-id $id --json
   ```

两台都完成后，分开放平，等「校准完成」再吸合。若更新中途断开，请先按[官方 CLI 指南](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/mosaico-cli_CN.md)查询原操作状态，确认结果后再决定是否重试。
