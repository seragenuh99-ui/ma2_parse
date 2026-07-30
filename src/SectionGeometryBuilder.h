/* -*- mode: c++ -*- */
#ifndef SectionGeometryBuilder_h
#define SectionGeometryBuilder_h

//
// 独立二维截面几何构建器 —— 纯 C++，不依赖 Qt 和 SAM。
//
// 从 ParsedSection 的 Panel/Node 记录重建 Y-Z 平面几何：
//   - 节点按文件顺序组成 Panel 有向路径
//   - Panel 不自动闭合
//   - ShCur 控制曲线类型（0=断点, 1=直线, 3=圆弧, 4=相切圆弧）
//   - 坐标保持 MARS 原始单位 m
//
// SectionGeometry 自包含所有显示所需数据，不持有外部指针。
//

#include "Ma2SectionParser.h"
#include "Ma2ParseIssue.h"
#include <string>
#include <vector>
#include <cmath>

// ---------------------------------------------------------------------------
// GeomPanelInfo —— Panel 显示信息（复制自 Ma2PanelRec）
// ---------------------------------------------------------------------------
struct GeomPanelInfo {
    std::string name;
    int         panelNum;
    int         sourceLine;
};

// ---------------------------------------------------------------------------
// GeomNodeInfo —— 节点显示信息（复制自 Ma2NodeRec）
// ---------------------------------------------------------------------------
struct GeomNodeInfo {
    int    sourceLine;
    int    panel;       // 所属 panelNum
    int    inod;        // 原始 Inod 字段
    int    panelOrder;  // Panel 内 1-based 顺序
    int    shCur;
    double shYT, shZT, shR;
    int    inter, ipan;
    std::string rawTokensStr;  // "|" 连接
};

// ---------------------------------------------------------------------------
// GeomPoint —— 二维几何点
// ---------------------------------------------------------------------------
struct GeomPoint {
    double y, z;
    int    nodeInfoIdx;  // 在 SectionGeometry::nodeInfo 中的索引
    int    panelIdx;     // 在 SectionGeometry::panels 中的索引
};

// ---------------------------------------------------------------------------
// GeomEdge —— 二维几何边（直线或圆弧）
// ---------------------------------------------------------------------------
struct GeomEdge {
    enum Type { LINE, ARC };

    Type type;
    int  panelIdx;
    int  startPointIdx;  // 在 SectionGeometry::points 中的索引
    int  endPointIdx;    // 在 SectionGeometry::points 中的索引

    // ---- 线段 ----
    double startY, startZ;
    double endY,   endZ;

    // ---- 圆弧 ----
    double centerY, centerZ;   // 圆心
    double radius;             // 半径（始终为正）
    double startAngle;         // 起始角（弧度，从圆心到起点）
    double sweepAngle;         // 扫掠角（弧度，正=CCW, 负=CW）
    bool   clockwise;          // 扫掠方向

    static GeomEdge makeLine(int pi, int sIdx, int eIdx,
                             double sy, double sz, double ey, double ez) {
        GeomEdge e;
        e.type = LINE; e.panelIdx = pi;
        e.startPointIdx = sIdx; e.endPointIdx = eIdx;
        e.startY = sy; e.startZ = sz;
        e.endY   = ey; e.endZ   = ez;
        e.centerY = e.centerZ = e.radius = e.startAngle = e.sweepAngle = 0.0;
        e.clockwise = false;
        return e;
    }

    static GeomEdge makeArc(int pi, int sIdx, int eIdx,
                            double sy, double sz, double ey, double ez,
                            double cy, double cz, double r,
                            double sAngle, double swAngle, bool cw) {
        GeomEdge e;
        e.type = ARC; e.panelIdx = pi;
        e.startPointIdx = sIdx; e.endPointIdx = eIdx;
        e.startY = sy; e.startZ = sz;
        e.endY   = ey; e.endZ   = ez;
        e.centerY = cy; e.centerZ = cz;
        e.radius = r; e.startAngle = sAngle;
        e.sweepAngle = swAngle; e.clockwise = cw;
        return e;
    }
};

// ---------------------------------------------------------------------------
// SectionGeometry —— 完整截面几何（自包含，无外部指针）
// ---------------------------------------------------------------------------
struct SectionGeometry {
    std::string sectionName;
    std::string filePath;      // 源文件路径，供 geometryIssues 引用
    double      sectX;
    int         symFlag;       // 原始值，不做镜像

    std::vector<GeomPanelInfo> panels;       // 复制自 ParsedSection::panels
    std::vector<GeomNodeInfo>  nodeInfo;     // 复制自 ParsedSection::nodes
    std::vector<GeomPoint>     points;
    std::vector<GeomEdge>      edges;
    std::vector<ParseIssue>    geometryIssues;
};

// ---------------------------------------------------------------------------
// SectionGeometryBuilder
// ---------------------------------------------------------------------------
class SectionGeometryBuilder {
public:
    /// 从解析结果构建截面几何。
    /// 所有几何问题写入 geometryIssues，不抛异常。
    /// 结果自包含所有显示数据，无外部指针依赖。
    static SectionGeometry build(const ParsedSection& section);

private:
    static bool buildArcFromEndpoints(
        double y1, double z1, double y2, double z2, double signedR,
        GeomEdge& outEdge,
        SectionGeometry& geom, int panelIdx, int sIdx, int eIdx,
        int nodeLineNum);

    static bool buildTangentArc(
        double y1, double z1, double y2, double z2,
        double tanY, double tanZ, double signedR,
        GeomEdge& outEdge,
        SectionGeometry& geom, int panelIdx, int sIdx, int eIdx,
        int nodeLineNum);

    static double dist(double y1, double z1, double y2, double z2) {
        double dy = y2 - y1, dz = z2 - z1;
        return std::sqrt(dy*dy + dz*dz);
    }

    static double normalizeAngle(double a);
};

#endif  // SectionGeometryBuilder_h
