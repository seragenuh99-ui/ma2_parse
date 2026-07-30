/* -*- mode: c++ -*- */
#ifndef ShellBuildPlanBuilder_h
#define ShellBuildPlanBuilder_h

//
// 从 SectionGeometry 生成 ShellBuildPlan。
// 纯 C++，不依赖 SAM API。
//
// 处理：
//   1. 只处理 GeomEdge::LINE 和 GeomEdge::ARC
//   2. 直线和圆弧均在 C++ 完成离散
//   3. 每条离散段 = 最终种子 BEAM（不依赖 breakBeam）
//   4. 节点去重（同一 YZ 坐标共享 SAM 节点）
//   5. 未知曲线/非法圆弧 → 计入 issues，不生成 segment
//

#include "SectionGeometryBuilder.h"
#include "Ma2SectionParser.h"
#include "ShellBuildPlan.h"
#include <map>

class ShellBuildPlanBuilder {
public:
    static constexpr double DEFAULT_CHORD_TOL_MM = 5.0;

    struct Config {
        double xStartMM;
        double extrudeLenMM;
        int    copyNumbers;
        double chordTolMM;
    };

    static ShellBuildPlan build(const SectionGeometry& geom,
                                const Config& cfg,
                                const std::vector<Ma2StrakeRec>& strakes);

    struct DiscPoint {
        double y, z;
        int    sourceLine;
    };

    /// 离散化后的单条边数据（D2 弧长计算需要）
    struct DiscEdgeData {
        std::vector<DiscPoint> pts;
        int  panelNum;
        char edgeType;
        int  edgeIdx;  // geom.edges 索引
    };

    /// Panel 弧长坐标计算结果
    struct PanelArcInfo {
        double totalArcLength;                                // Panel 总弧长 (m)
        std::map<int, double> edgeStartS;                     // edgeIdx → 起始弧长 (m)
        std::map<int, std::pair<double,double>> segSRange;    // 全局 segIdx → [s_start, s_end] (m)
    };

    /// 每个 Segment 的三个投影中点（D2-B 统一匹配）
    struct SegmentProjection {
        double midY;  // mm
        double midZ;  // mm
        double midS;  // m（弧长）
    };

    /// Panel 坐标轴范围（D2-B：Cot=1/2 累计起点）
    struct PanelAxisRange {
        double yMin, yMax;  // mm
        double zMin, zMax;  // mm
    };

    /// 圆弧离散化（首尾=原始行号，中间=0）
    static std::vector<DiscPoint>
        discretizeArc(double cy, double cz, double r,
                      double startAngle, double sweepAngle,
                      double chordTolMM,
                      std::vector<ParseIssue>& issues,
                      const std::string& filePath,
                      int edgeIdx,
                      int startLine, int endLine);

    /// 直线离散化（首=起点行号，尾=终点行号）
    static std::vector<DiscPoint>
        discretizeLine(double y1, double z1, double y2, double z2,
                       int startLine, int endLine);

    /// 计算所有 Panel 的弧长坐标系（D2：Cot=1/2/4 映射前调用）
    static std::map<int, PanelArcInfo> computePanelArcLengths(
        const SectionGeometry& geom,
        const std::vector<DiscEdgeData>& discEdges,
        const ShellBuildPlan& plan);

    /// 计算每个 Segment 的三个投影中点（D2-B：统一匹配前调用）
    static std::vector<SegmentProjection> computeSegmentProjections(
        const ShellBuildPlan& plan,
        const std::map<int, PanelArcInfo>& panelArcs);

    /// 计算每个 Panel 的 Y/Z 坐标范围（D2-B：Cot=1/2 累计起点）
    static std::map<int, PanelAxisRange> computePanelAxisRanges(
        const ShellBuildPlan& plan);

    /// 将 Cot=1/2/4 STRAKES 映射到 Segment，填入 StrakeGroup.segmentIndices（D2-B）
    static void mapStrakeToSegments(
        const std::vector<Ma2StrakeRec>& strakes,
        const std::map<int, PanelArcInfo>& panelArcs,
        const std::vector<SegmentProjection>& projections,
        const std::map<int, PanelAxisRange>& axisRanges,
        const SectionGeometry& geom,
        ShellBuildPlan& plan);

private:
    static double dist(double y1, double z1, double y2, double z2);
};

#endif  // ShellBuildPlanBuilder_h
