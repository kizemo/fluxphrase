# FluxPhrase 1.6.0 — 设置页导入导出与一键整机迁移

发布日期：2026-12-31

## 更新内容

- **设置页新增「数据」页签**：导入、导出现在有了明确入口，不必再去右键菜单里找。设置卡从两个标签页变成三个——**设置** / **数据** / **关于**。
- **一键整机迁移**：点「导出整机迁移包」，把**短语库 + 应用设置**打包成一个 `.fluxpkg` 文件；换台电脑后点「导入整机迁移包」即可一键恢复（热键、上屏方式、日志级别、语言、开机启动等全部还原）。迁移包是纯文本 + Base64，不含任何外部依赖，可直接放进网盘或 Git 备份。
- **只搬短语库**：点「导出短语库 / 导入短语库」只处理短语，不动任何设置；导入采用合并语义，现有数据不会被删除。
- **导入前先备份**：迁移包覆盖设置前会自动备份旧的 `config.yaml`（`config.yaml.bak-时间戳`），导出时若目标文件已存在也会先备份。写入一律原子替换，中途失败不会留下半截文件。
- **侧栏留白再加宽**：分类树左侧留白从 10px 放宽到 20px，第一行「全部短语」与窗口边缘之间的呼吸感更明显；滑动指示器的胶囊改为紧贴选中行左侧，不再孤零零地贴在窗口边缘。

## 修复

- 导入 / 导出全程使用英文诊断信息，界面提示为中英双语；非本程序格式的文件会被明确拒绝而不是误读。
- 迁移包导入后设置卡各控件会立即刷成新值，避免用户随后点「保存」时用旧字段把新设置覆盖掉。

## 升级方式

- 应用内：关于页 →「检查更新」。
- 手动：下载 `FluxPhrase-1.6.0-setup.exe` 后运行安装程序，覆盖安装即可，用户数据保留。

## Install

Download `FluxPhrase-1.6.0-setup.exe` and run it; upgrading from 1.5.0 keeps your settings and phrase library.

## Import and export, now in Settings

- The settings card gains a third tab, **Data**, next to **Settings** and **About**. Import and export no longer hide in a context menu.
- **One-click whole-machine migration**: *Export migration package* bundles your phrase library **and** your application settings into a single `.fluxpkg` file; on the new machine, *Import migration package* restores everything in one step — hotkey, delivery mode, log level, language, start-with-Windows and the rest. The package is plain text plus Base64, so it is safe to keep in a cloud drive or a Git repository.
- **Phrases only**: *Export library* / *Import library* move the phrase library without touching any setting. Import merges and never deletes existing data.
- **Backups first**: the old `config.yaml` is backed up before a migration package overwrites it (`config.yaml.bak-<timestamp>`), and an existing export target is backed up before it is replaced. Writes are atomic, so a failure never leaves a half-written file.
- **Wider sidebar gutter**: the category tree now starts 20 px from the left edge instead of 10 px, so the first row ("All phrases") has real breathing room; the sliding indicator pill now hugs the left edge of the selected row instead of sitting alone against the window border.

## Compatibility

- No data format changes: the phrase library and `config.yaml` stay exactly as they were in 1.5.0, so upgrading never touches your data.
