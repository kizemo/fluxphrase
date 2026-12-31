# FluxPhrase 1.5.0 — 侧栏排版与分类切换指示器

发布日期：2026-12-31

## 更新内容

- **侧栏第一行不再贴边**：分类树左侧留白从 2px 放宽到 10px，第一行「全部短语」与侧栏边缘之间有了呼吸空间，整列分类不再显得挤在左上角。
- **分类切换新增滑动指示器**：侧栏左缘的留白槽里多了一颗强调色胶囊；切换分类时它会平滑滑到新选中项所在的那一行（16ms 一帧、指数逼近、落位无硬跳变）。滚动分类树或改变窗口大小后指示器会重新对齐。
- 指示器画在窗口自己的留白槽里，不占用树控件的绘制，动画不触发分类树重绘。

## 修复

- 本次不含数据格式变更：短语库结构、`config.yaml`、导入 / 导出语义与 1.4.0 完全一致，升级不会改动你的数据。

## 升级方式

- 应用内：关于页 →「检查更新」。
- 手动：下载 `FluxPhrase-1.5.0-setup.exe` 后运行安装程序，覆盖安装即可，用户数据保留。

## Install

Download `FluxPhrase-1.5.0-setup.exe` and run it; upgrading from 1.4.0 keeps your settings and phrase library.

## Sidebar breathing room

- The category tree now starts 8 px further from the left edge. The first row ("All phrases") no longer sticks to the window border, so the whole category column no longer looks crammed into the top-left corner.

## Sliding indicator

- Switching categories now slides an accent-coloured pill along the empty gutter at the left edge of the sidebar, easing into the row of the newly selected category (16 ms per frame, exponential approach, no hard jump at the end).
- The indicator re-aligns itself after the category tree is scrolled or the window is resized. It is painted in the window's own gutter, so the animation never repaints the category tree.

## Compatibility

- No data format changes: the phrase library, `config.yaml` and the import/export behaviour are identical to 1.4.0, so upgrading never touches your data.
