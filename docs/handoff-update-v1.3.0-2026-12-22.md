# Handoff: FluxPhrase 1.2.4 / 1.3.0 发布与手动检查更新（2026-12-22）

## 已完成
- 1.2.4（内存改动）：commit e1710d5，站点 1.2.4 已上线，GitHub Release v1.2.4。
- 1.3.0（「关于」页手动检查更新 + 下载 + SHA-256 校验 + 启动 NSIS 安装器）：
  - 版本号：`src/manager/include/fluxmanager/Version.h`、`src/app/FluxPhrase.manifest`、`src/app/fluxphrase-app.rc`、`installer/fluxphrase.nsi` 全部 1.3.0 / 1.3.0.0。
  - 代码：`src/app/src/SettingsDialog.h`（`exit_for_update`）、`src/app/src/SettingsDialog.cpp`（WinHTTP + BCrypt + 后台线程 + 状态机）、`src/app/src/main.cpp`（更新时退出主进程）、`src/config/include/fluxconfig/I18n.h`（17 条中英文案）。
  - 构建：`tools/build-and-test.ps1` BUILD_EXIT=0；phrase-core 134/0，text-sender 31/0；`build/Release/FluxPhrase.exe` 存在（日志 `reports/release-v1.3.0-build.log`）。
  - 安装包：`release/FluxPhrase-1.3.0-setup.exe`，485,978 B，SHA-256 `648638c6cf9ff6fbd47bba4b9bc056e3c8f6ea78e0b4f410d6f41907449ef9c1`（NSIS_EXIT=0）。
  - 站点：`site/fluxphrase/version.json` 已由 `tools/update-site-manifest.ps1` 更新为 1.3.0（history 首条 1.2.4），安装包与站点文件已 SFTP 上传，远端 md5+大小校验 OK；公网回读 version.json = 1.3.0，同 sha256；安装包 HEAD Content-Length=485978。
  - 提交：`c3924c2` "Release FluxPhrase 1.3.0 with manual update check"，已 `git push origin HEAD:main`。
  - GitHub Release：https://github.com/kizemo/fluxphrase/releases/tag/v1.3.0 （资产 FluxPhrase-1.3.0-setup.exe）。
  - README：`README.md`、`README.zh-CN.md` 徽章/安装包名/1.3.0 与 1.2.4 说明已更新并随 c3924c2 提交。

## 未验证（需真机）
- 1.3.0 实机点击「检查更新 → 更新 → UAC → 安装完成」全流程未点验。
- 更新按钮/状态文案在真实 DPI 下的观感未肉眼复核；英文拼接文案未逐条实机目检。
- 1.2.4 / 1.3.0 安装器真机安装观感未人工验收。

## 备注
- 用户原文写 1.0.1，实际线上为 1.2.3，为保持版本递增改为 1.2.4（内存改动）+ 1.3.0（更新功能）。
- 手动更新检测地址：`https://www.aiec.fun/fluxphrase/version.json`；不自动检查。
- 更新流程：下载到 `%TEMP%\FluxPhrase-update\FluxPhrase-<ver>-setup.exe`，校验 SHA-256 后 `ShellExecuteW(runas, /S)` 安装，成功后主进程退出。
