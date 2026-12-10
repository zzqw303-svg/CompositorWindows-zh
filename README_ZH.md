# CompositorWindows v1.6.4 简体中文汉化版

本项目基于 `CompositorWindows v1.6.4`（MIT 协议）源码改造，新增了非侵入式简体中文界面本地化引擎（`src/ui/ZhCnTranslator.h/.cpp`）与内置/可外挂中文词典（`assets/i18n/zh_CN.json`），并配置了 GitHub Actions 云端自动编译流程，**本机无需安装 Visual Studio**。

## 汉化内容与特性

- **全界面简体中文**：覆盖顶部菜单、工具栏、图层面板、蒙版、24 种 Photoshop 标准混合模式、图层样式、选区、所有调色/滤镜、Camera Raw 面板、导出与新建画布对话框、快捷键设置、命令面板（`Ctrl+F` 支持中文搜索）以及 Qt 标准文件/拾色器/提示对话框。
- **中文字体优化**：在 `Inter` / `Segoe UI Variable` 之后增加了 `Microsoft YaHei UI` 回退字体，保证 Windows 11 下中文字体清晰锐利。
- **不破坏内部逻辑**：不修改 `objectName`、`accessibleName`、`QSettings` 键、快捷键绑定与项目 `.comp` 文件格式，保护字体列表与裁剪比例下拉框。
- **随时自定义词条**：`zh_CN.json` 已内嵌到 `Compositor.exe` 中（单文件即可显示中文），同时如果将 `zh_CN.json` 放在 `Compositor.exe` 同目录，程序启动会自动优先读取外部词典覆盖，用记事本修改翻译即可立即生效，无需重新编译。
- **一键回退英文**：设置环境变量 `COMPOSITOR_DISABLE_ZH=1` 启动即可临时切回原版英文界面。

## 如何使用 GitHub Actions 云端编译（约 8~12 分钟）

1. 在 GitHub 上新建一个仓库（公开或私有均可，例如 `CompositorWindows-zh`）。
2. 在本目录（`D:\Antigravity file\CompositorWindows-zh`）打开终端并推送代码：
   ```powershell
   cd "D:\Antigravity file\CompositorWindows-zh"
   git init
   git add .
   git commit -m "Add Simplified Chinese localization and GitHub Actions workflow"
   git branch -M main
   git remote add origin https://github.com/<你的用户名>/<你的仓库名>.git
   git push -u origin main
   ```
3. 打开 GitHub 仓库页面的 **Actions** 标签页，等待 `Build Compositor Windows (Simplified Chinese)` 运行完成（绿色对勾）。
4. 点进该次构建页面，在底部 **Artifacts** 区域下载 `Compositor-v1.6.4-zh_CN-patch`（约 5 MB）。
5. 解压得到 `Compositor.exe` 和 `zh_CN.json`，将原版 `D:\CompositorWindows\Compositor.exe` 备份为 `Compositor.en.exe`，再把这两个文件复制到 `D:\CompositorWindows\` 即可启动简体中文版。
