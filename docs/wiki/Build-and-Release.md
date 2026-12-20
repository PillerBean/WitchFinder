# Build and Release

## 环境

- Windows 10/11 x64；Visual Studio 2026（MSVC）、CMake 3.21+、Qt 6.11.2 `msvc2022_64`。
- 运行便携包不需要 JDK / Python / Qt 安装。
- 构建 Java 26.3 模块时会包含 `reference/cubiomes` 头文件（只读 submodule，不编译入应用）；
  `early/mineshaft263.c` 是 MIT cubiomes 26.3 mineshaft 生成器副本（带 moveBelowSeaLevel 重放）。

## 构建

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH=C:\Qt\6.11.2\msvc2022_64
cmake --build build --config Release --parallel
build\bin\Release\witchfinder_tests.exe
```

或 `powershell -ExecutionPolicy Bypass -File scripts\build.ps1`（自动查找 CMake/Qt；`-NoGui` 只编 core/tests）。

## 测试

```powershell
build\bin\Release\witchfinder_tests.exe
build\bin\Release\witchfinder_java263_probe.exe --selftest
powershell -ExecutionPolicy Bypass -File tests\test_ui_static.ps1
powershell -ExecutionPolicy Bypass -File tests\test_i18n.ps1
```

v0.4.0 基线：core tests ALL PASSED（动态 checks 约 2473–2481）；probe selftest PASS；UI 静态 95；i18n 25。

## 打包

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
```

- 输出：`dist\WitchFinder\`（便携目录）与 `dist\WitchFinder-v<version>-win64.zip`（版本从 `CMakeLists.txt` 解析）。
- 包含 Qt DLL / QML 元数据 / `i18n\*.qm` / VC CRT / `licenses\` / README / CHANGELOG / release notes /
  research v0.3.3 / USAGE / images。
- 脚本会打印 zip 与 exe 的 SHA256；发布时生成 `WitchFinder-v<version>-win64.zip.sha256`。

## 版本 bump

1. `CMakeLists.txt` (`project(WitchFinder VERSION x.y.z)`)、`src/core/model/types.h` (`kAppVersion`)、
   `tests/test_core.cpp` 的版本断言、`tests/test_ui_static.ps1` 的版本正则。
2. 更新 QML 里硬编码的 `vX.Y.Z` 字符串（About / Help / LowY / Settings），并在
   `scripts/i18n/translations.json` 同步键/值，然后 `python scripts\i18n_extract.py --build`
   → `i18n/{zh_CN,zh_TW,en}.ts`（由 build 生成 `.qm`）。
3. 更新 `README.md`、`docs/USAGE.md`、`CHANGELOG.md`、`docs/release-notes-vX.Y.Z.md`。
4. 全量 build → tests → package → commit → `git tag -a vX.Y.Z` → push main/tag。
5. 用 GitHub API 创建 Release 并上传 zip / `.sha256`（$GITHUB_TOKEN / git credential），核对 Latest 与资产大小。

## 发布 v0.4.0（2026-12-20）

- Tag：`v0.4.0` @ `4f6e065`（`release: v0.4.0 Java 26.3 native exact engine`）。
- Release：[v0.4.0](https://github.com/PillerBean/WitchFinder/releases/tag/v0.4.0)（Latest）。
- `WitchFinder-v0.4.0-win64.zip`：40,472,482 bytes；
  SHA256 `C604C16B781EDB79B2972496722D402BC2E0C7531F8589023BFE3B60F9E7FA04`。
