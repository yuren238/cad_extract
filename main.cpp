// cad_extract — 从 DXF/DWG 文件提取多边形，输出 GeoJSON
// 基于 libdxfrw 的 dx_iface 实现
// 用法: cad_extract <input.dxf|input.dwg> [output.geojson]

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <list>

#include "dx_iface.h"
#include "dx_data.h"

#ifdef _WIN32
#include <windows.h>
static std::string wideToShortPath(const wchar_t* wpath) {
    DWORD len = GetShortPathNameW(wpath, NULL, 0);
    if (len == 0) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wpath, -1, NULL, 0, NULL, NULL);
        std::string s(n - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wpath, -1, &s[0], n, NULL, NULL);
        return s;
    }
    std::wstring shortPath(len, L'\0');
    GetShortPathNameW(wpath, &shortPath[0], len);
    int n = WideCharToMultiByte(CP_UTF8, 0, shortPath.c_str(), -1, NULL, 0, NULL, NULL);
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, shortPath.c_str(), -1, &s[0], n, NULL, NULL);
    return s;
}
static std::string wideToUtf8(const wchar_t* wstr) {
    int n = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, NULL, 0, NULL, NULL);
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, &s[0], n, NULL, NULL);
    return s;
}
#endif

// JSON 转义
static std::string jsonEscape(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += (char)c;
                }
        }
    }
    return out;
}

// 计算面积（有符号）
static double signedArea(const std::vector<std::pair<double,double>>& pts) {
    double a = 0;
    size_t n = pts.size();
    for (size_t i = 0; i < n; ++i) {
        size_t j = (i + 1) % n;
        a += pts[i].first * pts[j].second;
        a -= pts[j].first * pts[i].second;
    }
    return a / 2.0;
}

// 射线法判断点是否在多边形内
static bool pointInPolygon(double px, double py,
                            const std::vector<std::pair<double,double>>& poly) {
    bool inside = false;
    size_t n = poly.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        double xi = poly[i].first, yi = poly[i].second;
        double xj = poly[j].first, yj = poly[j].second;
        if (((yi > py) != (yj > py)) &&
            (px < (xj - xi) * (py - yi) / (yj - yi) + xi))
            inside = !inside;
    }
    return inside;
}

// 环数据
struct Ring {
    std::vector<std::pair<double,double>> points;
    std::string layer;
    double area;
};

// 合并后的多边形
struct MergedPolygon {
    std::vector<std::vector<std::pair<double,double>>> rings;
    std::string layer;
    double area;
};

// 从实体列表提取多边形环
static void extractRings(const std::list<DRW_Entity*>& entities, std::vector<Ring>& rings) {
    for (std::list<DRW_Entity*>::const_iterator it = entities.begin(); it != entities.end(); ++it) {
        DRW_Entity* e = *it;
        if (e->eType == DRW::LWPOLYLINE) {
            DRW_LWPolyline* pl = static_cast<DRW_LWPolyline*>(e);
            if (pl->vertlist.size() < 3) continue;
            Ring ring;
            ring.layer = pl->layer;
            for (size_t i = 0; i < pl->vertlist.size(); ++i)
                ring.points.push_back({pl->vertlist[i]->x, pl->vertlist[i]->y});
            bool closed = (pl->flags & 1) != 0;
            if (closed && (ring.points.front().first != ring.points.back().first ||
                            ring.points.front().second != ring.points.back().second))
                ring.points.push_back(ring.points.front());
            if (ring.points.size() >= 4) {
                ring.area = std::abs(signedArea(ring.points));
                rings.push_back(ring);
            }
        } else if (e->eType == DRW::POLYLINE) {
            DRW_Polyline* pl = static_cast<DRW_Polyline*>(e);
            if (pl->vertlist.size() < 3) continue;
            Ring ring;
            ring.layer = pl->layer;
            for (size_t i = 0; i < pl->vertlist.size(); ++i)
                ring.points.push_back({pl->vertlist[i]->basePoint.x, pl->vertlist[i]->basePoint.y});
            bool closed = (pl->flags & 1) != 0;
            if (closed && (ring.points.front().first != ring.points.back().first ||
                            ring.points.front().second != ring.points.back().second))
                ring.points.push_back(ring.points.front());
            if (ring.points.size() >= 4) {
                ring.area = std::abs(signedArea(ring.points));
                rings.push_back(ring);
            }
        } else if (e->eType == DRW::HATCH) {
            DRW_Hatch* hatch = static_cast<DRW_Hatch*>(e);
            for (size_t li = 0; li < hatch->looplist.size(); ++li) {
                DRW_HatchLoop* loop = hatch->looplist[li];
                for (size_t ei = 0; ei < loop->objlist.size(); ++ei) {
                    DRW_Entity* he = loop->objlist[ei];
                    if (he->eType == DRW::LWPOLYLINE) {
                        DRW_LWPolyline* pl = static_cast<DRW_LWPolyline*>(he);
                        if (pl->vertlist.size() < 3) continue;
                        Ring ring;
                        ring.layer = hatch->layer;
                        for (size_t vi = 0; vi < pl->vertlist.size(); ++vi)
                            ring.points.push_back({pl->vertlist[vi]->x, pl->vertlist[vi]->y});
                        bool closed = (pl->flags & 1) != 0;
                        if (closed && (ring.points.front().first != ring.points.back().first ||
                                        ring.points.front().second != ring.points.back().second))
                            ring.points.push_back(ring.points.front());
                        if (ring.points.size() >= 4) {
                            ring.area = std::abs(signedArea(ring.points));
                            rings.push_back(ring);
                        }
                    }
                }
            }
        }
    }
}

// 合并嵌套环
static std::vector<MergedPolygon> mergeNestedRings(const std::vector<Ring>& rawRings) {
    std::vector<const Ring*> sorted;
    for (size_t i = 0; i < rawRings.size(); ++i) sorted.push_back(&rawRings[i]);
    std::sort(sorted.begin(), sorted.end(),
        [](const Ring* a, const Ring* b) { return a->area > b->area; });

    std::vector<MergedPolygon> result;
    std::vector<bool> consumed(sorted.size(), false);

    for (size_t i = 0; i < sorted.size(); ++i) {
        if (consumed[i]) continue;
        if (sorted[i]->points.size() < 4) continue;

        MergedPolygon mp;
        mp.rings.push_back(sorted[i]->points);
        mp.layer = sorted[i]->layer;
        mp.area = sorted[i]->area;

        for (size_t j = i + 1; j < sorted.size(); ++j) {
            if (consumed[j]) continue;
            if (sorted[j]->layer != sorted[i]->layer) continue;
            if (sorted[j]->points.size() < 4) continue;
            bool allInside = true;
            for (size_t k = 0; k < sorted[j]->points.size(); ++k) {
                if (!pointInPolygon(sorted[j]->points[k].first, sorted[j]->points[k].second, sorted[i]->points)) {
                    allInside = false;
                    break;
                }
            }
            if (allInside) {
                mp.rings.push_back(sorted[j]->points);
                mp.area -= sorted[j]->area;
                consumed[j] = true;
            }
        }
        result.push_back(mp);
    }
    return result;
}

// 分类
static std::string classifyLayer(const std::string& layer) {
    std::string upper = layer;
    std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
    if (upper.find("ZD") != std::string::npos) return "ZD";
    if (upper.find("FC") != std::string::npos) return "FC";
    return "FC";
}

// 输出 GeoJSON
static void writeGeoJSON(std::ostream& out, const std::vector<MergedPolygon>& polygons) {
    out << "{\"type\":\"FeatureCollection\",\"features\":[\n";
    for (size_t i = 0; i < polygons.size(); ++i) {
        const MergedPolygon& mp = polygons[i];
        std::string ptype = classifyLayer(mp.layer);
        out << "{\"type\":\"Feature\",\"properties\":{";
        out << "\"layer\":\"" << jsonEscape(mp.layer) << "\",";
        out << "\"type\":\"" << ptype << "\",";
        out << "\"area\":" << std::fixed << std::setprecision(2) << mp.area;
        out << "},\"geometry\":{\"type\":\"Polygon\",\"coordinates\":[";

        for (size_t r = 0; r < mp.rings.size(); ++r) {
            if (r > 0) out << ",";
            out << "[";
            const std::vector<std::pair<double,double>>& ring = mp.rings[r];
            bool needClose = (ring.front().first != ring.back().first ||
                              ring.front().second != ring.back().second);
            for (size_t j = 0; j < ring.size(); ++j) {
                if (j > 0) out << ",";
                out << std::fixed << std::setprecision(6)
                    << "[" << ring[j].first << "," << ring[j].second << "]";
            }
            if (needClose) {
                out << ",[" << std::fixed << std::setprecision(6)
                    << ring.front().first << "," << ring.front().second << "]";
            }
            out << "]";
        }
        out << "]}}";
        if (i < polygons.size() - 1) out << ",";
        out << "\n";
    }
    out << "]}\n";
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "用法: cad_extract <input.dxf|input.dwg> [output.geojson]" << std::endl;
        return 1;
    }

#ifdef _WIN32
    int wargc;
    wchar_t** wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv || wargc < 2) {
        std::cerr << "用法: cad_extract <input.dxf|input.dwg> [output.geojson]" << std::endl;
        return 1;
    }
    std::string inputPath = wideToShortPath(wargv[1]);
    std::string outputPath;
    if (wargc >= 3) outputPath = wideToUtf8(wargv[2]);
    LocalFree(wargv);
#else
    std::string inputPath = argv[1];
    std::string outputPath;
    if (argc >= 3) outputPath = argv[2];
#endif

    // 使用原版 dx_iface 读取文件
    dx_data fData;
    dx_iface iface;
    if (!iface.fileImport(inputPath, &fData)) {
        std::cerr << "错误: 无法读取文件 " << inputPath << std::endl;
        return 1;
    }

    // 从模型空间提取多边形
    std::vector<Ring> rawRings;
    extractRings(fData.mBlock->ent, rawRings);

    // 块定义中的多边形通常通过 INSERT 引用到模型空间，不需要单独扫描

    // 合并嵌套环
    std::vector<MergedPolygon> polygons = mergeNestedRings(rawRings);

    // 输出
    if (outputPath.empty()) {
        writeGeoJSON(std::cout, polygons);
    } else {
        std::ofstream ofs(outputPath, std::ios::binary);
        if (!ofs) {
            std::cerr << "错误: 无法写入文件 " << outputPath << std::endl;
            return 1;
        }
        writeGeoJSON(ofs, polygons);
    }

    return 0;
}
