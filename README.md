# TightVNC-Raykol

基于官方 **TightVNC 2.8.91 (GNU GPL v2)** 源码的非侵入式定制版本，面向 Raykol 内部/日常运维场景，提供**主机分组管理、加密密码保存、节点重命名与无乱码中文界面**。

---

## 一、目录结构与设计原则

核心原则：**源码目录永久不带版本号，`upstream/` 保持 100% 官方纯净零修改，所有定制代码隔离在 `raykol/` 中，编译产物按版本号归档在 `dist/`。**

```text
TightVNC-Raykol/
├── upstream/                        # 官方 TightVNC 2.8.91 GPL 原版源码（零修改）
├── raykol/                          # Raykol 独立扩展模块（不覆盖 upstream 任何文件）
│   ├── HostBookStore.h/cpp          # 运行目录 hostbook.ini 读写（不写注册表）+ DPAPI 密码加密
│   ├── HostBookDialogs.h/cpp        # 纯内存 Unicode 对话框（添加/编辑主机、新建/重命名分组）
│   ├── HostBookPanel.h/cpp          # 右侧 Host Book 树形面板（SetWindowSubclass 非侵入挂载）
│   ├── RaykolLoginDialog.cpp        # 编译期替代 upstream/tvnviewer/LoginDialog.cpp
│   └── TvnViewer-Raykol.vcxproj     # 独立工程，直接引用 upstream 下 17 个静态库
├── .github/workflows/build.yml      # GitHub Actions 云端自动编译、打包与发版
├── TvnViewer-Raykol.sln             # Visual Studio 解决方案
├── build.ps1                        # 本地/CI 通用一键编译与版本打包脚本
├── build/                           # 编译中间目录（已 .gitignore，可随时清理）
└── dist/                            # 版本化交付目录（已 .gitignore）
    ├── TightVNC-Raykol-<版本>-x64/
    │   ├── tvnviewer.exe
    │   ├── LICENSE.txt
    │   └── VERSION.txt
    ├── TightVNC-Raykol-<版本>-x64.zip
    └── SHA256SUMS.txt
```

---

## 二、已实现与修复的功能

1. **修复根节点中文乱码**：全程采用 UTF-16 Unicode（`\uXXXX` 转义 + Win32 `W` 系列 API），默认根节点清晰显示为 `(未分组)`，不再受源文件编码/系统 ANSI 代码页影响。
2. **记录连接密码（安全加密）**：
   * 添加或编辑主机时可填写连接密码，提供“显示密码”开关；留空则在连接时手动输入。
   * 保存的密码使用当前 Windows 用户的 **DPAPI (`CryptProtectData`)** 加密后存于运行目录 `hostbook.ini` 的 `password_dpapi` 字段，**不保存明文、不写注册表**。
   * 双击主机节点或选中后点击 `Connect` 时自动解密并传入 TightVNC，实现免重复输密码直连；已存密码的节点会标记 `[已存密码]`。
3. **仅靠底部 3 个按钮完成全部管理（无右键菜单）**：
   * **`添加...`**：添加主机；`所属分组` 为可编辑下拉框，可直接选已有分组或直接输入新分组名（不存在则自动创建）。
   * **`编辑...`**（或按 `F2`）：选中主机可修改节点名称、IP/端口、所属分组、密码；选中自定义分组可直接重命名分组并自动同步组内主机。
   * **`删除`**（或按 `Delete`）：选中主机删除主机；选中自定义分组删除分组，组内主机自动移回 `(未分组)`，不会误删。
4. **绿色便携配置文件（完全不读写注册表）**：分组与主机信息全部保存在程序运行目录的 `hostbook.ini`（UTF-8 编码），拷贝程序目录即可完整带走配置。

---

## 三、版本号命名规范

采用 **`v<官方上游版本>-r<内部修订号>`**（简洁且一眼看出官方基线版本）：

* 仅迭代 Raykol 自有功能（如优化分组、修复界面）→ 递增内部修订号：`v2.8.91-r1` → `v2.8.91-r2`
* 升级官方 `upstream/` 源码（例如升级至 2.8.92）→ 同步上游版本并重置内部号：`v2.8.92-r1`

---

## 四、云端自动编译、打包与发布（GitHub Actions，推荐）

本机无需安装任何 C++ 编译器，直接通过 GitHub Actions 在 `windows-latest` 云端自动编译打包。

### 1. 手动触发测试构建
日常推送代码到 `main` **不会**自动触发编译。如需打测试包，直接在 GitHub 仓库的 **Actions → Build & Release TightVNC-Raykol → Run workflow** 手动点击触发，产物会上传到该次运行记录的 **Artifacts** 中。

### 2. 正式打 Tag 自动发版（GitHub Releases）
需要发布正式版本时，在本地打一个 `v` 开头的版本标签并推送：

```powershell
git tag v2.8.91-r1
git push origin v2.8.91-r1
```

推送标签后，GitHub Actions 会自动完成：
1. 编译 `Release | x64` 版本 `tvnviewer.exe`。
2. 打包生成 `TightVNC-Raykol-v2.8.91-r1-x64.zip`（内含 `tvnviewer.exe`、`LICENSE.txt`、`VERSION.txt`）与 `SHA256SUMS.txt`。
3. 自动创建对应的 **GitHub Release** 并将压缩包与校验文件上传到 Releases 页面供团队下载。

---

## 五、本地编译与打包方法（可选）

如果需要在本机编译，在 **Visual Studio Installer → 修改 → 单个组件** 中仅勾选以下 2 项即可（约 2–3 GB，无需装整套 C++ 工作负载）：
* `MSVC C++ x64/x86 生成工具（最新）`
* `Windows 11 SDK` 或 `Windows 10 SDK`（最新版）

然后运行一键脚本：

```powershell
cd D:\Projects\TightVNC-Raykol
.\build.ps1                          # 自动识别版本并编译打包 x64 Release
.\build.ps1 -Version v2.8.91-r1      # 指定正式版本号打包
.\build.ps1 -Platform Win32          # 如需编译 32 位版本
```

---

## 六、后续如何升级官方 TightVNC 源码

1. 从 [TightVNC 官网](https://www.tightvnc.com/download.php) 下载最新 `tightvnc-x.x.xx-src-gpl.zip`。
2. 清空本仓库 `upstream/` 目录，将新版源码解压到 `upstream/` 中。
3. 如官方新增/删除了 `tvnviewer` 源文件，只需同步检查 `raykol/TvnViewer-Raykol.vcxproj` 中的源文件列表（仍排除 `upstream/tvnviewer/LoginDialog.cpp`），并更新 `build.ps1` 中的 `$upstreamVersion`。
4. 提交并打新版本 Tag 触发自动构建即可。

---

## 七、注意事项

1. **严禁直接修改 `upstream/` 目录**：所有定制逻辑应放在 `raykol/` 中，避免后续替换官方源码时产生覆盖冲突。
2. **配置文件与密码迁移说明**：
   * 配置文件位于 `tvnviewer.exe` 同级的 **`hostbook.ini`**（UTF-8 编码），请确保程序放在有写权限的目录（如 `D:\AutoInstall\...`），不要放在只读的 `C:\Program Files` 下。
   * 密码使用 Windows DPAPI 绑定**当前电脑 + 当前 Windows 登录用户**加密；将 `hostbook.ini` 拷贝到其他电脑时，分组与主机列表可直接沿用，仅已保存的密码需要在新电脑上重新填写。
3. **GPL v2 开源协议合规**：TightVNC 采用 **GNU GPL v2** 协议，打包脚本会自动随包附带 `LICENSE.txt`。如对外分发修改后的二进制版本，请遵守 GPL v2 条款（公开对应源码或向 GlavSoft 购买商业授权）。
4. **GitHub Actions 发布权限**：workflow 已声明 `permissions: contents: write`。如首次打 Tag 发布 Release 提示权限不足，请到仓库 **Settings → Actions → General → Workflow permissions** 确认已勾选 **Read and write permissions**。
