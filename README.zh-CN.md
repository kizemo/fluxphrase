<p align="center">
  <a href="README.md"><img alt="English" src="https://img.shields.io/badge/English-read-d0d7de?style=flat-square"></a>
  <a href="README.zh-CN.md"><img alt="简体中文" src="https://img.shields.io/badge/%E7%AE%80%E4%BD%93%E4%B8%AD%E6%96%87-%E5%BD%93%E5%89%8D-2f6feb?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/platform-Windows%20x64-0078d4?style=flat-square">
  <img alt="Version" src="https://img.shields.io/badge/version-1.6.2-2ea043?style=flat-square">
  <img alt="License" src="https://img.shields.io/badge/license-MIT-8250df?style=flat-square">
</p>

<p align="center"><sub><a href="README.md">English</a> · <b>简体中文</b></sub></p>

<p align="center">
  <img src="docs/assets/banner-zh.jpg" width="820" alt="FluxPhrase 宣传海报：同一句话，不必打第二遍 —— Windows 托盘高频短语快捷工具">
</p>

# FluxPhrase

**同一句话不必打第二遍。一个快捷键，随叫随到。**

FluxPhrase 是一个常驻 Windows 托盘的小工具，专门管理那些你一天要重复输入几十遍的文字：客服话术、收件地址、签名档、工单模板、代码片段、表情串、那串总也记不住的编号。在任何界面按 `Alt` + `.` 唤出面板，敲几个字母，回车——文字就落回你刚才正在用的那个窗口，不用来回切界面，也不用去剪贴板历史里翻找。

<p align="center">
  <img src="docs/screenshots/zh-main.png" width="760" alt="FluxPhrase 短语面板：左侧带滑动指示器的分类栏、搜索框与短语列表">
</p>

## 它要解决什么问题

我们每天敲下的内容，大部分并不新鲜。就是那二十来句话，稍作变形，一周重复几十次。现成的办法都不太顺手：一类是全局键盘钩子式的文本扩展工具，功能很全但很重，往往还要注册账号；另一类是剪贴板管理器，把你复制过的一切都堆在列表里，真正常用的那行反而被淹没了。

FluxPhrase 走的是窄路：一份**你自己维护**的短语清单，一个全局快捷键，一块用完即走的面板。后台常驻的只有一个托盘图标和一个注册过的热键。

## 你能得到什么

**随处唤出。** 在任意窗口上按 `Alt` + `.` 打开面板，`Esc` 收起。不用的时候，它只是托盘里的一个图标。

**打字即筛选。** 在搜索框里敲字，列表跟着实时收窄；`↑` / `↓` 移动选择，`Enter` 发送；双击条目效果一样。

**文字落回光标处。** FluxPhrase 记得你从哪个窗口过来，把短语送回那个窗口，两种投递方式按目标程序挑：

| 投递方式 | 工作方式 | 适合场景 |
| --- | --- | --- |
| **剪贴板粘贴**（默认） | 把短语放进剪贴板，发送 `Ctrl` + `V`，再把你原来的剪贴板内容放回去。若剪贴板被占用或里面不是文本，自动退回真实按键。 | 绝大多数程序。速度快，是默认选择。 |
| **逐字输入** | 把短语拆成 Unicode 按键，一个字符一个字符发出去。 | 不响应 `Ctrl` + `V` 的程序，或只接受键入的输入框。 |

两种方式结束后，剪贴板都还原成你原来那样。

**列表再长也不乱。** 用分类把短语分堆，可新建、重命名、删除；条目能上移下移，常用的排在最上面。双开一条即可编辑。

**侧栏会告诉你选中了谁。** 分类列左侧留出了 20px 的呼吸空间，第一行不再贴着窗口边缘；切换分类时一颗强调色胶囊会沿着留白槽滑到新选中项那一行，当前在哪一类一眼可见。

**短语就是一个文件。** 全部内容存在一个纯文本 YAML 里：备份、用任意编辑器手改、放进 Git 或网盘、直接发给同事都行。`--export` 和 `--import` 让整个短语库在一台机器上搬进搬出只需一行命令。

**换机一键搬走。** 设置卡新增「数据」页签，导入导出入口都在这里。点「导出整机迁移包」把**短语库 + 应用设置**打包成一个 `.fluxpkg` 文件；换台电脑后点「导入整机迁移包」，热键、上屏方式、日志级别、语言、开机启动全部一键还原。只想搬短语的话，用「导出短语库 / 导入短语库」，设置一个字都不动。

**开箱中英双语。** 界面提供简体中文与英文，默认跟随 Windows 显示语言，也可以在设置里锁定其中一种。

**原生，轻。** FluxPhrase 是 C++ 直写 Win32，没有 Electron，没有内嵌浏览器，没有要单独安装的运行时。唯一的第三方组件是 [yaml-cpp](https://github.com/jbeder/yaml-cpp)，随解决方案一起从源码编译。

## 再靠近看一眼

<p align="center">
  <img src="docs/screenshots/zh-settings.png" width="380" alt="FluxPhrase 设置卡：上屏方式、日志级别、快捷键、数据目录、语言、开机启动开关">
</p>

<p align="center">
  <img src="docs/screenshots/zh-data.png" width="380" alt="FluxPhrase 设置卡「数据」页：导出短语库、导入短语库、导出整机迁移包、导入整机迁移包">
</p>

设置卡分「设置」「数据」「关于」三个标签页。**设置**页含**上屏方式**（剪贴板粘贴 / 逐字输入）、**日志级别**、**快捷键**、**数据目录**、**语言**（跟随系统 / 简体中文 / English），以及**开机启动**开关——默认开启，写入当前用户的启动项（`HKCU\...\Run`），无需管理员权限。**数据**页是导入 / 导出入口。**关于**页显示版本号、[GitHub 仓库](https://github.com/kizemo/fluxphrase)链接和**检查更新**按钮。更新只在你手动点击时检查：按钮会向 [aiec.fun](https://www.aiec.fun/fluxphrase/) 读取最新版本，若有新版本则变为**更新**——点击后自动下载安装包、校验 SHA-256 并启动静默安装（Windows 会弹出管理员确认）。后台不会自动检查更新。

<p align="center">
  <img src="docs/screenshots/zh-edit.png" width="360" alt="FluxPhrase 编辑短语卡：标题、内容与所属分类">
</p>

编辑短语同样是就地弹出的小卡片：写标题、写内容、选分类，保存即可，不必离开面板。

## 安装

### 直接下载安装包

到 [下载页](https://www.aiec.fun/fluxphrase/) 或 [**Releases 页面**](https://github.com/kizemo/fluxphrase/releases) 下载 `FluxPhrase-1.6.2-setup.exe` 运行。安装包由 NSIS 打包，并在「应用和功能」里登记卸载项。本机存在固定磁盘 `D:` 时默认装到 `D:\Program Files\FluxPhrase`，否则装到系统盘的 `Program Files`；安装时也可自选目录。

### 从源码构建

需要：Windows（x64），以及安装了 **使用 C++ 的桌面开发** 工作负载的 Visual Studio 2022 或更新版本（MSVC x64 工具集 + Windows SDK）。

```powershell
git clone https://github.com/kizemo/fluxphrase.git
cd fluxphrase
.\tools\build-and-test.ps1
```

脚本会构建 `Release|x64`、跑单元测试，并把程序留在 `build\Release\FluxPhrase.exe`。任何一步失败都会以非零码退出，所以它也能直接当 CI 门禁用。也可以打开 `flux-phrase.sln`，选 **Release | x64** 构建。

想自己重新打包安装程序：安装 [NSIS](https://nsis.sourceforge.io/) 后执行 `makensis installer\fluxphrase.nsi`。

## 怎么用

| 按键 / 操作 | 效果 |
| --- | --- |
| `Alt` + `.` | 显示或隐藏短语面板（全局，任意程序上可用） |
| 直接打字 | 筛选短语列表 |
| `↑` / `↓` | 移动选择 |
| `Enter` | 把选中短语发送到你刚才的窗口 |
| 双击条目 | 等同于 `Enter` |
| `Esc` | 收起面板 |

短语的新建、编辑、删除、排序，以及分类的新建、重命名、删除，都在面板自带的工具栏和右键菜单里，整理词库不必离开这个弹窗。

## 配置文件

数据目录里放着 `config.yaml` 和 `phrases.yaml`。默认取 `FluxPhrase.exe` 所在目录（该目录可写时，适合放 U 盘里做绿色版），否则回落到 `%APPDATA%\FluxPhrase`。日志固定写在 `%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log`。

| `config.yaml` 键 | 含义 | 默认值 |
| --- | --- | --- |
| `hotkey` | 唤出面板的全局快捷键 | `Alt+.` |
| `inject_mode` | `clipboard`（剪贴板粘贴）或 `sendinput`（逐字输入） | `clipboard` |
| `language` | `auto`（跟随系统）、`zh-CN` 或 `en-US` | `auto` |
| `autostart` | 登录 Windows 时启动 FluxPhrase（当前用户启动项） | `true` |
| `log_level` | 写入日志文件的详细程度 | — |
| `panel_x`、`panel_y` | 上次面板位置，下次在哪儿打开 | — |
| `version` | 配置结构版本，由程序自己改写 | — |

## 命令行

```text
FluxPhrase.exe [--data-dir <目录>] [--import <文件>] [--export <文件>] [--help]
```

| 参数 | 用途 |
| --- | --- |
| `--data-dir <目录>` | 指定数据目录，替代默认位置 |
| `--import <文件>` | 从 YAML 文件导入短语 |
| `--export <文件>` | 把短语导出成 YAML 文件 |
| `--help` | 打印用法 |

`--import` 与 `--export` 互斥，同时给出会被拒绝，退出码 2。

## 说明与限制

- **仅 Windows，x64 构建。** 界面是手绘 Win32，没有跨平台计划。
- **不需要账号，不走云端，不带遥测端点。** 短语就是本地一个 YAML 文件；想在多台机器间同步，用你已有的网盘或 Git 同步它即可。
- **1.6.2** 修掉「全部短语」文字与蓝色选中胶囊左缘过近的问题：给树项文字加了 10px 左内距（175% 缩放下实测由 7px 增至 27px），选中胶囊仍从控件左缘起画；侧栏留白与滑动指示胶囊位置不变。数据格式不变。
- **1.6.1** 修掉你反馈的两个问题：分类右侧的短语数量在新增短语、调整分类后**立刻刷新**，不再停在旧数字上；分类侧栏左侧留白从 20px 放宽到 32px，第一行文字和蓝色指示胶囊不再贴着窗口边缘。数据格式不变。
- **1.6.0** 设置卡新增「数据」页签，导入导出入口集中在这里；新增一键整机迁移：短语库与应用设置打包成一个 `.fluxpkg` 文件，换机导入即可全部还原；分类侧栏左侧留白从 10px 放宽到 20px。数据格式不变。
- **1.5.0** 打磨分类侧栏：分类树左侧留白从 2px 放宽到 10px，第一行不再贴着窗口边缘；切换分类时，侧栏留白槽里的强调色胶囊会滑向新选中项所在行。数据格式不变。
- **1.4.0** 新增短语库导出与导入：短语列表和分类树的右键菜单都能把整个短语库导出成一个文件（正文、编码、分类归属、分类层级、排序顺序、创建与修改时间全部保留），也能把短语库导回来；导入前先预演一遍，显示新增多少分类、新增多少短语、跳过多少重复，确认后才合并，现有数据不会被删除。
- **1.3.0** 在「关于」页加入手动**检查更新**按钮：读取 aiec.fun 的 `version.json`，有新版本时按钮变为**更新**，点击后下载安装包、按清单中的 SHA-256 校验并启动静默安装。不会自动检查更新。
- **1.2.4** 降低空闲内存：关闭面板后收缩工作集，纯托盘启动时收缩一次，面板阴影缓冲区复用内存 DC 与 DIB。
- **1.2.3** 改善排序与焦点反馈：焦点移到分类树时选中行不再保留底色，全部短语视图拖拽按落点跨分类平铺重排，分类拖拽显示插入横线。
- **1.2.2** 修好托盘右键菜单不再弹出的问题；去掉系统方形阴影（它会在面板右侧和下部留下残影，且每次显示都新分配 4.2 MB 不回收）；应用图标换成项目 logo。24 小时常驻工作集增长实测为 −12.494 MB。
- **1.1.0** 加固文本上屏：更安全的剪贴板还原、Unicode SendInput、提权与远程会话处理、双语设置，以及可复跑的资源/稳定性测量工具。
- **1.0.0** 是第一个公开发布版本：短语与分类管理、两种投递方式、全局快捷键、托盘、命令行导入导出、双语界面、开机启动开关、关于页、安装包。

## 许可证

[MIT](LICENSE) © 2026 Kizemo

<p align="center"><sub><a href="README.md">English</a> · <b>简体中文</b></sub></p>