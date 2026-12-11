# GitHub 自动构建

[Native x64 build](../.github/workflows/build-x64.yml) 在每次推送和手动运行时执行。没有路径过滤或取消旧运行的设置；一次推送包含多条提交时，构建该次推送的最终提交。当前仅构建现代 x64 引擎。

工作流使用 `windows-2025-vs2026`、Visual Studio 2026 的 v145 工具集及 CMake x64 预设，输出 `RelWithDebInfo` 程序。TibSun 参考头文件固定到 `dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4`。FFmpeg 固定为已验证的 8.1.4 AMD64 LGPL shared SDK，下载时检查 SHA-256，并按哈希缓存。官方 Actions 也固定到具体提交。

FFmpeg 从本仓库的[固定构建依赖 Release](https://github.com/wenrui1245/Yuris-Revenge-x64/releases/tag/build-deps-ffmpeg-8.1.4-22b33bc196) 下载。该附件是保留原许可证的上游原包，Release 说明记录了原始下载地址和 SHA-256；避免依赖上游会定期删除的每日构建附件。它不是游戏发行版。

每次运行先构建完整程序和测试目标，再运行 CTest。包含原生 Ares 专项脚本的分支还会运行该专项。只有构建与测试全部通过，才调用现有 `package_x64.ps1` 生成日期命名的离线包。

在仓库的 **Actions → Native x64 build → 对应运行 → Artifacts** 下载：

- `Yuris-Revenge-x64-运行编号-提交短哈希`：日期命名的 ZIP，含 EXE、匹配的五个 FFmpeg DLL、说明和许可证。
- `Yuris-Revenge-x64-symbols-运行编号-提交短哈希`：与该 EXE 对应的 PDB 调试符号。
- `Yuris-Revenge-x64-logs-运行编号`：构建日志、CTest 日志和 JUnit 测试结果。构建失败时也尽量保留已有日志。

产物保留 14 天。压缩包不包含原版游戏或 MOD 素材，运行时仍需自己的游戏数据。CI 的自动回归不代替游戏内的画面、战役和联机验收。

工作流仅请求仓库内容读取权限，不创建 Release、不推送提交，也不依赖自建 runner。若 GitHub 将 fork 的 Actions 停用，需要先在仓库 Actions 页面启用工作流。
