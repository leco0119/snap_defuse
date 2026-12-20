# 代码质量检查

在[准备工作区](../../docs/development.md#准备工作区)后，进入 `projects/snap_defuse`。检查项由 [.pre-commit-config.yaml](../../.pre-commit-config.yaml) 配置，项目专用规则见 [policy.json](policy.json)。组件依赖和构建检查会从工作区的 `esp-mosaico-utils` 加载工具。

```powershell
python -m pip install -r tools/quality/requirements.txt
python -m pre_commit run --all-files
```

首次运行会下载各检查工具。格式化工具可能写回文件，请先看 `git diff`，确认改动后重新运行。若希望提交时自动检查暂存区，可执行 `python -m pre_commit install`。

构建固件并生成编译数据库后，可以单独运行手动检查。

```powershell
python -m pre_commit run mosaico-cppcheck --hook-stage manual --all-files
python -m pre_commit run mosaico-generated --hook-stage manual --all-files
```

游戏规则、画面和同步行为的检查入口见[本地检查](../../docs/development.md#本地检查)。
