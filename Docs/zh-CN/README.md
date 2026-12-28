<a id="dreamgui-documentation"></a>

# DreamGUI 文档

[English](../README.md) · 简体中文

本目录中的英文文档是插件的规范源文件。网站根据这些文件生成英文页面；中文译文保存在本插件的 `zh-CN/` 下，合并进本插件后即发布。

| 章节 | 从这里开始 |
| --- | --- |
| 总览 | [总览](index.md) |
| 开始使用 | [安装插件与配置项目](start/install.md)、[配置 Project Settings 与默认资源](start/settings.md)、[管理源目录与旧 DUI 目录](start/source-directory.md)、[配置键盘字符输入与输入模式](start/keyboard-input.md)、[创建第一个文本控件蓝图](start/first-widget.md) |
| 编写界面 | [用 .dui 文本编写界面](authoring/dui.md)、[设计器与文本双向编辑](authoring/designer.md)、[布局容器、锚点与枢轴](authoring/layout.md)、[DreamUI 控件库](authoring/controls.md)、[控件样式与样式表](authoring/styles.md)、[事件路由、绑定与 ViewModel](authoring/bindings.md)、[把设计器搭建的控件蓝图转换成 .dui](authoring/convert-to-dui.md)、[控件树、停放与宿主](authoring/widget-tree.md)、[.dui 速查表](authoring/cheatsheet.md)、[界面预设](authoring/presets.md)、[构建块](authoring/building-blocks.md)、[起始界面](authoring/starter-screens.md) |
| 交互、文本与动画 | [输入、焦点导航、拖放与弹层](features/input.md)、[文本排版、字体与富文本](features/text.md)、[字形包、字体排查与打包](features/glyph-packs.md)、[歌词](features/lyrics.md)、[动画：Tween、Timeline、Motion、视觉状态](features/animation.md)、[渲染、混合、遮罩、渐变与效果](features/rendering.md)、[自定义网格、精灵与图集](features/sprites-and-meshes.md)、[遮罩转场](features/mask-transitions.md)、[多人游戏与本地 UI](features/multiplayer.md)、[在 DreamGUI 中嵌入 UMG](features/umg-interop.md) |
| 空间 UI 与 XR | [空间 UI、世界空间与屏幕标记](spatial/world-space.md)、[XR 面板、指针与交互](spatial/xr.md) |
| 编辑器工具与工程化 | [使用编辑器调试工具](tools/editor-debugging.md)、[DreamMCP、脚本与 VS Code 工作流](tools/mcp-scripting.md)、[导入 Figma 与 PSD 设计稿](tools/design-import.md)、[运行自动化测试与提交前检查](tools/automation-tests.md)、[属性的 meta 标签](tools/property-meta.md) |
| 限制与排错 | [诊断、日志与排错入口](troubleshooting/diagnostics.md)、[打包、平台与已知限制](troubleshooting/platforms.md) |
| 升级、迁移与卸载 | [升级旧版本与旧资产、源目录迁移](upgrade/migration.md)、[卸载、清理与残留](upgrade/uninstall.md) |
| 版本记录 | [查阅 v1.1.0 相对 1.0.0 的变化](changelog/release-1-1-0.md)、[完整更新日志](changelog/index.md) |
| 贡献 | [报告问题、构建、测试门禁](contributing/index.md) |
| 参考 | [生成的类参考](Reference/index.md) |
| 诊断 | [概览](diagnostics/index.md)、[诊断目录](diagnostics/codes.md) |

<a id="maintaining-these-documents"></a>

## 维护这些文档

- 使用普通 Markdown 和相对链接编辑主题文件。代码示例和 API 标识符保持其确切拼写。
- `Reference/` 由 `DreamGUIReferenceDocs` 命令从反射生成。请更新源声明或生成器并重新生成它；不要手动编辑生成的页面。
- 旧的 `DuiLanguage.md`、`FontsAndPackaging.md` 和 `Migration.md` 路径是面向现有仓库链接和打包使用者的导航页面。完整文本保存在主题文件中。
- 网站页面 ID 是稳定的。源文件移动会更新网站仓库中的 `docs-sync/config.json`，而不是公开 URL。
- 来自网站 PR [#2](https://github.com/TypeDreamMoon/gui.toolchain.64hz.cn/pull/2) 和 [#3](https://github.com/TypeDreamMoon/gui.toolchain.64hz.cn/pull/3) 的文档新增内容在此维护，包括控件标签、控件树、网格修改器、精灵、歌词、反射绑定和事务性文本写回。

`zh-CN/` 目录树与英文源路径一一对应。旁边的 `zh-CN/.align/` 记录每段中文是从哪一段英文译来的，所以英文改动后只重译改过的段落。要修正译文，直接编辑中文页即可，下次运行会保留你的修改。仅网站使用的说明保留在网站仓库中。

译文由 [dreamdocs](https://github.com/TypeDreamMoon/dreamdocs) 生成和检查：`dreamdocs status` 列出过期和缺失的段落，`dreamdocs translate` 翻译这些段落，`dreamdocs check --plugin .` 是 CI 运行的检查。本插件的设置在 `dreamdocs.json` 中。
