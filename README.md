# DXF → GDS II 版图转换器

Windows 原生图形界面的 DXF 转 GDSII 工具。纯 Win32 自绘界面，单个 3 MB 的 exe，
不依赖 Qt/MFC，也不需要安装运行库（除系统自带 UCRT）。

**[下载 v1.0.0](https://github.com/revesis/dxf2gds/releases/tag/v1.0.0)** —
`dxf2gds-1.0.0-win64.exe`，双击即用，或 `--batch in.dxf out.gds` 无界面转换。

![主界面](docs/screenshot-main.png)

## 功能

- 打开 `.dxf`（ASCII DXF，R12 及以后）或直接把文件拖进窗口，左侧参数、右侧实时预览
- 转换结果直接写成 GDSII stream version 6，KLayout / gdstk / Cadence 均可读取
- 图层自动映射：数字层名（如 `7`）保留原编号，其余按出现顺序编号，可逐层手动改 `LAYER / DATATYPE`
- 块引用（`INSERT`）输出为 `SREF`（保留旋转 / 缩放 / 镜像），阵列（行列）展开为多个 `SREF`；
  非等比缩放或镜像无法用 `SREF` 表达时，自动把几何烘焙（bake）到父单元
- 弧、圆、椭圆、样条按弦高精度离散成多边形，精度可调
- DXF `$INSUNITS` 自动识别单位（mm / inch / mil …），也可手动指定
- 界面内可调：数据库单位、开放线宽、弦高精度、单位、是否输出文字

## 支持的实体

| 实体 | 输出 |
| --- | --- |
| `LINE`、`ARC`、`LEADER`、开放 `LWPOLYLINE`/`POLYLINE` | `PATH`（宽度取实体宽度，没有则用「开放线宽」） |
| `CIRCLE`、`ELLIPSE`、闭合 `LWPOLYLINE`/`POLYLINE`、`SOLID`、`TRACE`、`3DFACE`、闭合 `SPLINE` | `BOUNDARY`（自动规整为逆时针） |
| `TEXT`、`MTEXT` | `TEXT`（仅 ASCII，见限制） |
| `INSERT`、`DIMENSION`（引用匿名块） | `SREF`，或烘焙成几何 |
| `POINT`、`HATCH`、`WIPEOUT` 等 | 跳过并在 LOG 中计数 |

`POLYLINE` 的凸度（bulge）、顶点宽度、`DIMENSION` 的标注块、嵌套块都能处理。

## 参数

| 参数 | 含义 | 默认 |
| --- | --- | --- |
| 数据库单位 | GDS 的 database unit，1 nm = 0.001 µm | 0.001 µm |
| 开放线宽 | 没有宽度的开放图元（线、弧）转换成的 `PATH` 宽度 | 0.10 µm |
| 弧线精度 | 圆弧/样条离散的最大弦高误差 | 0.05 µm |
| 图形单位 | 自动（读 `$INSUNITS`）/ µm / mm / mil / inch | 自动 |
| 输出文字 | 是否把文字写成 GDS `TEXT` | 开 |

单位无标注（`$INSUNITS = 0`）时按 1 个图形单位 = 1 mm 处理，并在 LOG 中提示。

## 构建

需要 podman。交叉编译、Wine 冒烟测试都在容器里做，宿主机不需要装 mingw：

```bash
podman run -d --name dxf2gds-build -v "$PWD":/work -w /work \
  docker.io/library/archlinux:latest sleep infinity
podman exec dxf2gds-build pacman -Sy --noconfirm mingw-w64-gcc wine \
  xorg-server-xvfb imagemagick

podman exec dxf2gds-build bash /work/build.sh      # -> dist/dxf2gds.exe
```

产物是静态链接的 64 位 exe（`-static -mwindows -municode`），
只导入 KERNEL32/USER32/GDI32/COMDLG32/SHELL32/DWMAPI 和 UCRT，可直接拷到 Windows 10/11 运行。

## 测试

```bash
python3 tests/run_tests.py        # 生成样例 → 转换 → 用 gdstk 独立校验几何/面积/层号/引用
podman exec dxf2gds-build bash /work/tests/gui_test.sh    # Wine + Xvfb 里点界面并截图
```

`tests/run_tests.py` 覆盖：mm/inch/无单位、镜像、镜像+旋转、负凸度、闭合样条、
旧式 `POLYLINE` 宽度、嵌套块、MTEXT 分块、25500 个实体的大图，共 40 项断言。

## 已知限制

- 文字只输出 ASCII：GDSII 的 `STRING` 没有字符集，中文/Unicode 会被丢弃并在 LOG 提示
- `HATCH`、块内属性（`ATTRIB`）、光栅图像不转换；标注请先在 CAD 里 `EXPLODE`
- 一个 `BOUNDARY` 最多 8000 点（超出按比例抽点，LOG 提示）
- 预览对超大图会抽稀显示（保证拖动流畅），写出的 GDS 不受影响
- 界面需要 Windows 10 及以上（UCRT）；不含 32 位版本

## 代码结构

```
src/dxf.cpp       ASCII DXF 解析（HEADER/TABLES/BLOCKS/ENTITIES）
src/geom.cpp      弧/椭圆/NURBS 离散，多边形工具
src/gds.cpp       GDSII stream writer（BOUNDARY/PATH/SREF/TEXT）
src/convert.cpp   单位、图层映射、块引用、统计与预览几何
src/ui.cpp        全自绘 Win32 界面（GDI、双缓冲、DPI 感知、拖放）
src/main.cpp      入口，附带 --batch 无界面模式（测试用）
```

## 许可证

MIT License — 见 [LICENSE](LICENSE)。可自由用于商业项目，保留版权声明即可。
