/* -*- mode: c++ -*- */
#ifndef ShellBuildPlan_h
#define ShellBuildPlan_h

//
// 壳建模计划 —— 独立于 SAM API 的纯数据结构。
//

#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include "Ma2ParseIssue.h"

// ---------------------------------------------------------------------------
// StrakeGroup —— 壳板厚分组（D1 新增）
// ---------------------------------------------------------------------------
struct StrakeGroup {
    int    panelNum;                  // 所属 Panel 编号
    double thicknessMM;               // 板厚 (mm)，来源: STRAKES.Th
    int    materialIdx;               // MARS 材料索引，0=默认/继承
    std::vector<int> segmentIndices;  // 属于此板带的 Segment 索引（plan.segments 下标）
};

struct ShellBuildPlan {
    static const int CURRENT_VERSION = 4;
    static constexpr int64_t MAX_EXPECTED_QUADS = 100000000;  // 1亿壳单元门禁

    struct Node {
        double x, y, z;
        int    id;
        int    sourcePanel;    // panelNum
        int    sourceLine;     // MA2 行号 (0=离散产生)
    };
    struct Segment {
        int    n1, n2;
        int    sourceEdge;     // geom.edges 中的索引
        int    panelNum;        // 所属 Panel
        char   edgeType;        // 'L'=LINE, 'A'=ARC
    };

    // ---- 元数据 ----
    int         version;
    std::string sectionName;
    std::string sourceFile;
    std::string status;
    double      xStart;
    double      extrudeLen;
    int         copyNumbers;
    double      chordTolMM;

    // ---- 几何 ----
    std::vector<Node>    nodes;
    std::vector<Segment> segments;
    std::vector<ParseIssue> issues;

    // ---- 板厚分组（D1 新增） ----
    std::vector<StrakeGroup> strakeGroups;

    double xMin() const { return xStart; }
    double xMax() const { return xStart + extrudeLen; }

    int      totalNodes()    const { return (int)nodes.size(); }
    int      totalSegments() const { return (int)segments.size(); }
    int64_t  expectedQuads() const { return (int64_t)totalSegments() * copyNumbers; }
    bool     empty()         const { return nodes.empty(); }
    bool     failed()        const { return status == "FAIL"; }
    bool     exceedsLimit()  const { return expectedQuads() > MAX_EXPECTED_QUADS; }

    void computeYZRange(double& yMin, double& yMax, double& zMin, double& zMax) const {
        yMin = 1e30; yMax = -1e30; zMin = 1e30; zMax = -1e30;
        for (const auto& n : nodes) {
            if (n.y < yMin) yMin = n.y;
            if (n.y > yMax) yMax = n.y;
            if (n.z < zMin) zMin = n.z;
            if (n.z > zMax) zMax = n.z;
        }
    }
};

#endif
