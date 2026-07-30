# Mars2000ImportCore

Mars2000ImportCore 是一个独立的 C++ 核心库，用于读取 MARS 2000 `.ma2` 文件中的普通 `SECTION` 数据，并生成后续建模所需的截面几何和壳单元构建计划。

该仓库只包含与 MA2 解析、校验、二维截面几何和构建计划相关的通用代码，不绑定任何特定 CAE 软件的 SDK、插件界面或运行时接口。

## 功能范围

- 扫描 `.ma2` 文件中的命名块。
- 识别 `SECTION`、`BHA`、`TORSION` 等数据库边界。
- 解析普通 `SECTION` 的 `MAIN`、`PANELS`、`NODES`、`STRAKES`、`STIFF LOC`、`STIFF SCANT` 块。
- 校验计数闭合、引用关系和基础字段合法性。
- 构建二维 Y-Z 截面几何。
- 将直线和已支持圆弧离散为壳构建计划。

## 构建

```bash
cmake -S . -B build
cmake --build build --config Release
```

## 运行示例

```bash
./build/ma2_summary samples/demo\ section\ oil\ tanker.ma2
```

Windows 使用 Visual Studio 生成器时，可执行文件通常位于：

```text
build\Release\ma2_summary.exe
```

## 许可证

本项目采用 MIT License，详见 `LICENSE`。
