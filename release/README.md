# cad_extract Windows 预编译版

## 版本信息

- 构建日期：2026-05-31
- 平台：Windows x64
- 编译器：MinGW GCC 15.2.0 (MSYS2)
- 依赖库：libdxfrw (codelibs/libdxfrw)
- 文件大小：约 3.2MB
- 链接方式：静态链接（无需额外 DLL）

## 使用方法

```bash
# 输出到屏幕
cad_extract.exe input.dwg

# 输出到文件
cad_extract.exe input.dwg output.geojson

# DXF 文件同样支持
cad_extract.exe input.dxf output.geojson
```

## 支持的文件格式

| 格式 | 版本 | 说明 |
|------|------|------|
| DWG | R14 | AutoCAD 14 |
| DWG | R2000 | AutoCAD 2000 |
| DWG | R2004 | AutoCAD 2004 |
| DWG | R2007 | AutoCAD 2007 |
| DWG | R2010 | AutoCAD 2010 |
| DWG | R2013 | AutoCAD 2013 |
| DWG | R2015 | AutoCAD 2015 |
| DWG | R2018 | AutoCAD 2018 |
| DXF | R12 | Release 12 |
| DXF | R14 | Release 14 |
| DXF | R2000 | Version 2000 |
| DXF | R2004 | Version 2004 |
| DXF | R2007 | Version 2007 |
| DXF | R2010 | Version 2010 |
| DXF | R2013 | Version 2013 |
| DXF | R2015 | Version 2015 |

## 支持提取的实体类型

| 实体 | DXF 名称 | 说明 |
|------|---------|------|
| 轻量多段线 | LWPOLYLINE | 主要多边形来源，提取闭合多边形 |
| 传统多段线 | POLYLINE | 2D/3D 多段线，提取闭合多边形 |
| 填充边界 | HATCH | 提取边界中的 LWPOLYLINE |

## 输出格式 (GeoJSON)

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

### 属性字段说明

| 字段 | 类型 | 说明 |
|------|------|------|
| `layer` | string | CAD 图层名 |
| `type` | string | 分类：`ZD`（宗地）或 `FC`（房屋） |
| `area` | number | 面积（平方单位，与 CAD 中的单位一致） |

### 分类规则

- 图层名包含 `ZD`（不区分大小写）→ `type` 为 `ZD`
- 图层名包含 `FC`（不区分大小写）→ `type` 为 `FC`
- 其他图层 → `type` 默认为 `FC`
- 如果多边形 A 完全包含多边形 B，则 A 的 `type` 改为 `ZD`

### 嵌套环（孔洞）

GeoJSON Polygon 中第一个环是外环，后续环是孔洞：

```json
{
  "type": "Polygon",
  "coordinates": [
    [[0,0], [100,0], [100,100], [0,100], [0,0]],
    [[20,20], [80,20], [80,80], [20,80], [20,20]]
  ]
}
```

## 不支持的功能

1. AutoCAD 2019 及更新版本的 DWG 文件
2. HATCH 中的 LINE、ARC、SPLINE 边界（仅支持 LWPOLYLINE）
3. 写入 DWG 或 DXF 文件
4. Unicode 文件路径（中文路径需调用方复制到 ASCII 路径）

## Python 调用示例

```python
import subprocess
import json

result = subprocess.run(
    ['cad_extract.exe', 'input.dwg'],
    capture_output=True, text=True, timeout=120
)
geojson = json.loads(result.stdout)

for feature in geojson['features']:
    p = feature['properties']
    print(f"图层: {p['layer']}, 类型: {p['type']}, 面积: {p['area']}")
```

## 许可证

本程序基于 libdxfrw（GPL v2+），详见 https://github.com/yuren238/cad_extract
