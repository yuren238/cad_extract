# cad_extract

从 DWG/DXF 文件中提取闭合多边形，输出 GeoJSON 格式。

基于 [libdxfrw](https://github.com/codelibs/libdxfrw) 库，支持读取 DWG（R14~R2018）和 DXF（R12~R2015）文件。

## 功能

- 读取 DWG 和 DXF 文件，自动识别格式
- 提取 LWPOLYLINE、POLYLINE 闭合多边形
- 提取 HATCH 填充边界中的多边形
- 自动合并嵌套环（外环 + 孔洞）
- 按图层名分类（含"ZD"→宗地，含"FC"→房屋）
- 输出标准 GeoJSON，可直接被 Python/JavaScript 等语言解析

## 支持的格式

| 格式 | 读取 | 写入 |
|------|------|------|
| DXF (ASCII/Binary) | R12 ~ R2015 | 不支持 |
| DWG (Binary) | R14 ~ R2018 | 不支持 |

## 支持的实体类型

| 实体 | 说明 |
|------|------|
| LWPOLYLINE | 轻量多段线（主要多边形来源） |
| POLYLINE | 传统多段线 |
| HATCH | 填充边界（仅提取 LWPOLYLINE 边界） |

## 编译

### 环境要求

- C++11 编译器（GCC、MinGW、MSVC、Clang）
- CMake 3.10+
- libiconv（仅链接，运行时不调用）

### Windows (MSYS2 MinGW) — 推荐

```bash
# 1. 安装 MSYS2
#    https://www.msys2.org/

# 2. 在 MSYS2 中安装工具链
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake

# 3. 克隆仓库（submodule 会自动拉取 libdxfrw）
git clone --recursive https://github.com/yuren238/cad_extract.git
cd cad_extract

# 4. 一键编译（自动编译 libdxfrw + cad_extract）
bash build.sh

# 产物：build/cad_extract.exe
```

### Windows (Visual Studio)

```bash
# 1. 先用 MinGW 编译 libdxfrw（见上方）
# 2. 用 CMake 生成 VS 项目
cmake -G "Visual Studio 17 2022" -A x64 -B build
cmake --build build --config Release
```

### Linux/macOS

```bash
# 1. 编译 libdxfrw
cd libdxfrw
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
cd ../..

# 2. 编译 cad_extract
# 注意：Linux/macOS 需要修改 CMakeLists.txt 中的 iconv 链接方式
cmake -B build
cmake --build build
```

## 使用

### 命令行

```bash
# 输出到 stdout
cad_extract input.dwg

# 输出到文件
cad_extract input.dwg output.geojson

# DXF 文件同样支持
cad_extract input.dxf output.geojson
```

### 输出格式

```json
{
  "type": "FeatureCollection",
  "features": [
    {
      "type": "Feature",
      "properties": {
        "layer": "ZD_宗地",
        "type": "ZD",
        "area": 1234.56
      },
      "geometry": {
        "type": "Polygon",
        "coordinates": [
          [[100.0, 0.0], [100.0, 100.0], [0.0, 100.0], [0.0, 0.0], [100.0, 0.0]]
        ]
      }
    }
  ]
}
```

### 属性字段

| 字段 | 说明 |
|------|------|
| `layer` | CAD 图层名 |
| `type` | 分类：`ZD`（宗地）或 `FC`（房屋） |
| `area` | 面积（平方单位） |

### 分类规则

- 图层名包含 `ZD`（不区分大小写）→ 类型为 `ZD`
- 图层名包含 `FC`（不区分大小写）→ 类型为 `FC`
- 其他 → 默认为 `FC`
- 如果一个多边形完全包含另一个多边形，被包含者分类为 `ZD`

### 嵌套环（孔洞）

GeoJSON Polygon 格式：第一个环是外环，后续环是孔洞。

```json
{
  "type": "Polygon",
  "coordinates": [
    [[0,0], [100,0], [100,100], [0,100], [0,0]],    // 外环
    [[20,20], [80,20], [80,80], [20,80], [20,20]]     // 孔洞
  ]
}
```

## Python 调用示例

```python
import subprocess
import json

def extract_polygons(cad_path):
    result = subprocess.run(
        ['cad_extract', cad_path],
        capture_output=True,
        text=True,
        timeout=120
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr)
    return json.loads(result.stdout)

# 使用
geojson = extract_polygons('input.dwg')
for feature in geojson['features']:
    props = feature['properties']
    geom = feature['geometry']
    print(f"图层: {props['layer']}, 类型: {props['type']}, 面积: {props['area']}")
```

## 项目结构

```
cad_extract/
├── main.cpp            # 主程序：读取文件、提取多边形、输出 GeoJSON
├── dx_iface.h          # DRW_Interface 实现（来自 libdxfrw 参考实现）
├── dx_iface.cpp        # 文件导入逻辑
├── dx_data.h           # 数据容器类
├── CMakeLists.txt      # CMake 构建配置
├── build.sh            # 一键编译脚本
├── .gitignore
├── README.md
├── patches/
│   └── iconv_fix.patch # libdxfrw 补丁：修复 iconv 崩溃问题
└── libdxfrw/           # git submodule - CAD 解析库
    ├── src/            # 库源码
    └── build_mingw.sh  # MinGW 构建脚本
```

## 补丁说明

`patches/iconv_fix.patch` 修复了 libdxfrw 在 MinGW GCC 15+ 上的 iconv 段错误问题。

将 `DRW_ExtConverter("SJIS")`（依赖系统 iconv）改为 `DRW_ConvTable(DRW_Table1252)`（使用内置转换表）。

**影响**：代码页未识别的 DXF 文件，非 ASCII 字符可能用西欧编码而非日文编码。中文 DXF（ANSI_936）不受影响。

编译时 `build.sh` 会自动应用此补丁。

## 编译踩坑记录

### 坑 1：用 CMake 直接编译 libdxfrw 会崩溃

**现象**：用 CMake 构建 libdxfrw 后，读取带 HEADER 段的 DXF 文件时程序崩溃（段错误 0xC0000005）。

**原因**：CMake 的构建配置和 libdxfrw 官方的 MinGW Makefile 不同：
- CMake 链接 iconv，但 MinGW GCC 15 上 iconv 有 bug
- CMake 缺少 `-DUNICODE` 编译选项
- CMake 缺少 `dwgreader32.cpp` 源文件

**正确做法**：先用官方 Makefile 编译 libdxfrw，再用 CMake 编译 cad_extract。

```bash
# 错误 ❌
cd libdxfrw && cmake -B build && cmake --build build

# 正确 ✓
cd libdxfrw && bash build_mingw.sh
```

### 坑 2：iconv 段错误

**现象**：程序崩溃在 `DRW_ExtConverter::convertByiconv` 函数。

**原因**：libdxfrw 的文本编解码器在代码页未识别时调用系统 iconv 库，但 MinGW GCC 15 自带的 libiconv-2.dll 存在兼容性问题。

**解决**：应用 `patches/iconv_fix.patch`，将 fallback 编码器从 iconv 改为内置转换表。

```bash
cd libdxfrw
git apply ../patches/iconv_fix.patch
```

### 坑 3：中文路径文件无法读取

**现象**：路径含中文的 DWG/DXF 文件报错"无法读取文件"。

**原因**：libdxfrw 内部用 `std::ifstream` 打开文件，不支持 Windows Unicode 路径。

**解决**：调用方先将文件复制到 ASCII 临时路径，再传给 cad_extract.exe。Python 示例见下方。

```python
import tempfile, shutil, os, subprocess

def run_cad_extract(cad_path):
    # 中文路径需复制到临时 ASCII 路径
    if not all(ord(c) < 128 for c in cad_path):
        fd, tmp = tempfile.mkstemp(suffix=os.path.splitext(cad_path)[1])
        os.close(fd)
        shutil.copy2(cad_path, tmp)
        cad_path = tmp
    else:
        tmp = None

    result = subprocess.run(['cad_extract.exe', cad_path], capture_output=True)

    if tmp:
        os.remove(tmp)  # 清理临时文件

    return result.stdout
```

### 坑 4：GDB 调试时程序不崩溃

**现象**：直接运行 exe 崩溃，但用 GDB 调试时不崩溃或行为不同。

**原因**：GDB 传递参数的方式和直接运行不同，中文路径在 GDB 中会变成 MSYS2 路径格式。

**解决**：用 Python subprocess 调用来复现问题，而不是直接用 GDB。

### 坑 5：编译时报 undefined reference to `vtable for dwgReader32`

**原因**：libdxfrw 的官方 MinGW Makefile 没有包含 `dwgreader32.cpp`，但代码中引用了它。

**解决**：`build_mingw.sh` 中已手动添加此文件。

## 更新 libdxfrw

当原仓库 [codelibs/libdxfrw](https://github.com/codelibs/libdxfrw) 有新版本时，按以下步骤更新：

### 步骤 1：拉取最新代码

```bash
cd libdxfrw
git pull origin master
cd ..
```

### 步骤 2：检查补丁是否还能应用

```bash
cd libdxfrw
git apply --check ../patches/iconv_fix.patch
```

- **没有报错** → 补丁可以继续使用，跳到步骤 4
- **报错** → 原仓库已修改了同一文件，需要手动处理（见步骤 3）

### 步骤 3：补丁冲突处理（如果步骤 2 报错）

```bash
# 查看补丁内容
cat patches/iconv_fix.patch

# 手动编辑 libdxfrw/src/intern/drw_textcodec.cpp
# 找到 setCodePage 函数中这 3 行：
#   conv = new DRW_ExtConverter("SJIS");
# 全部改为：
#   conv = new DRW_ConvTable(DRW_Table1252, CPLENGHTCOMMON);

# 然后更新补丁文件
cd libdxfrw
git diff src/intern/drw_textcodec.cpp > ../patches/iconv_fix.patch
cd ..
```

### 步骤 4：重新编译

```bash
bash build.sh
```

### 步骤 5：测试

```bash
# 用测试文件验证
./build/cad_extract.exe test.dwg
```

### 步骤 6：提交更新

```bash
git add libdxfrw
git commit -m "更新 libdxfrw 到最新版"
git push
```

### 快速命令汇总

```bash
# 一键更新（无冲突时）
cd libdxfrw && git pull origin master && cd ..
git apply --check patches/iconv_fix.patch && git apply patches/iconv_fix.patch
bash build.sh
git add libdxfrw && git commit -m "更新 libdxfrw" && git push
```

## 已知限制

1. **DWG 版本**：支持 R14~R2018，更新版本可能无法读取
2. **HATCH 边界**：只提取 LWPOLYLINE 边界，LINE/ARC/SPLINE 边界暂不支持
3. **编码**：代码页未识别的文件，非 ASCII 字符（中文/日文）可能乱码
4. **中文路径**：libdxfrw 的 std::ifstream 不支持 Unicode 路径，需调用方复制到 ASCII 路径

## 依赖

- [libdxfrw](https://github.com/codelibs/libdxfrw) — DWG/DXF 读取库（GPL v2+）

## 许可证

本项目基于 libdxfrw（GPL v2+），因此同样采用 GPL v2+ 许可证。

## 相关项目

- [libdxfrw](https://github.com/codelibs/libdxfrw) — 底层 CAD 解析库
- [ezdxf](https://github.com/mozman/ezdxf) — Python DXF 库（仅支持 DXF）
- [ODA File Converter](https://www.opendesign.com/guestfiles/oda_file_converter) — 商业 DWG/DXF 转换工具
