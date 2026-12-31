# FluxPhrase 1.4.0

## 短语库导出与导入

- **导出短语库**：把常用短语导出成一个文件，短语正文、编码、分类归属、分类层级、排序顺序、创建与修改时间全部保留。
- **导入短语库**：选好文件后先在内存里预演一遍并显示统计（新增多少分类 / 新增多少短语 / 跳过多少重复），确认后才合并进当前库；现有数据不会被删除。
- 入口在短语列表和分类树的右键菜单里：「导入短语库」「导出短语库」；另提供命令行参数 `--import <文件>` / `--export <文件>`，方便脚本化迁移。
- 导出文件带专属格式标记，导入时能识别并拒绝非本程序格式的文件（例如旧的 Fluxing YAML）。
- 导出前自动备份同名旧文件，导入前自动备份当前库文件；写入采用原子替换，中途失败不会留下半截文件。
- 当前短语库为空时导入走「原样恢复」，连 id、层级、排序、时间戳一并还原，方便换机迁移。

## 兼容性

- 升级保留 `config.yaml` 与 `phrases.yaml`，原有短语与分类不受影响。
- 本次升级不改动既有导出（Fluxing YAML）格式与行为。

## 修复

- 修复了「托盘图标右键菜单里点『设置』毫无反应」的问题：刚启动还没打开主窗口时，从托盘菜单点「设置」现在会正常弹出设置窗口。

## Install

下载 `FluxPhrase-1.4.0-setup.exe`，运行安装程序即可；从 1.3.0 升级会保留你的配置与短语库。

## Phrase library export and import

- **Export**: saves your phrases to one file with the text, code, category, category hierarchy, sort order and timestamps intact.
- **Import**: previews the result first (categories added, phrases added, duplicates skipped) and only merges after you confirm — existing data is never deleted.
- Right-click entries in both the phrase list and the category tree, plus `--import <file>` / `--export <file>` for scripted migration.
- The exported file carries its own format marker, so files from other formats (for example the old Fluxing YAML) are rejected instead of misread.
- The old file is backed up before an export or import overwrites anything, and writes are atomic.
- Importing into an empty library restores ids, hierarchy, sort order and timestamps as they were.
- Upgrading keeps `config.yaml` and `phrases.yaml`; the existing Fluxing YAML export is unchanged.

## Fixes

- Fixed the tray menu entry "Settings" doing nothing when the main window had not been opened yet: it now opens the settings window as expected.

Download `FluxPhrase-1.4.0-setup.exe` and run it; upgrading from 1.3.0 keeps your settings and phrase library.
