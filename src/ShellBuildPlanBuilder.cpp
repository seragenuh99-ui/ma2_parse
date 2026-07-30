/* -*- mode: c++ -*- */
#include "ShellBuildPlanBuilder.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <cstdio>
#include <cinttypes>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

double ShellBuildPlanBuilder::dist(double y1, double z1, double y2, double z2) {
    double dy = y2 - y1, dz = z2 - z1;
    return std::sqrt(dy*dy + dz*dz);
}

// ---------------------------------------------------------------------------
std::vector<ShellBuildPlanBuilder::DiscPoint>
ShellBuildPlanBuilder::discretizeLine(double y1, double z1, double y2, double z2,
                                       int startLine, int endLine) {
    return {{y1, z1, startLine}, {y2, z2, endLine}};
}

// ---------------------------------------------------------------------------
std::vector<ShellBuildPlanBuilder::DiscPoint>
ShellBuildPlanBuilder::discretizeArc(
    double cy, double cz, double r,
    double startAngle, double sweepAngle,
    double chordTolMM,
    std::vector<ParseIssue>& issues,
    const std::string& filePath,
    int edgeIdx,
    int startLine, int endLine)
{
    std::vector<DiscPoint> pts;
    double absSweep = std::abs(sweepAngle);
    if (absSweep < 1e-9) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Edge %d: arc sweep angle is zero", edgeIdx);
        issues.push_back(ParseIssue::error(filePath, "EDGE", 0, 0, "", msg));
        return pts;
    }
    double tolM = chordTolMM / 1000.0;
    double maxDAngle = std::sqrt(8.0 * tolM / r);
    int nSegs = std::max(2, (int)std::ceil(absSweep / maxDAngle));
    if (nSegs > 500) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Edge %d: arc requires %d segments (>500); chord tolerance cannot be guaranteed", edgeIdx, nSegs);
        issues.push_back(ParseIssue::error(filePath, "EDGE", 0, 0, "", msg));
        return pts;
    }
    for (int k = 0; k <= nSegs; ++k) {
        double a = startAngle + (double)k / nSegs * sweepAngle;
        int sl = 0;
        if (k == 0) sl = startLine;
        else if (k == nSegs) sl = endLine;
        pts.push_back({cy + r * std::cos(a), cz + r * std::sin(a), sl});
    }
    return pts;
}

// ===========================================================================
// D2-A: Panel 弧长坐标计算
// ===========================================================================
std::map<int, ShellBuildPlanBuilder::PanelArcInfo>
ShellBuildPlanBuilder::computePanelArcLengths(
    const SectionGeometry& geom,
    const std::vector<DiscEdgeData>& discEdges,
    const ShellBuildPlan& plan)
{
    std::map<int, PanelArcInfo> result;

    // 按 panelNum 收集 edge 列表（保持 geom.edges 原始顺序）
    std::map<int, std::vector<int>> panelEdges;
    for (size_t ei = 0; ei < geom.edges.size(); ++ei) {
        const GeomEdge& edge = geom.edges[ei];
        if (edge.panelIdx >= 0 && edge.panelIdx < (int)geom.panels.size()) {
            int pn = geom.panels[edge.panelIdx].panelNum;
            panelEdges[pn].push_back((int)ei);
        }
    }

    // 第一遍：计算每条 edge 的弧长和 Panel 累计
    for (auto& kv : panelEdges) {
        int panelNum = kv.first;
        PanelArcInfo info;
        double cumulative = 0.0;

        for (int ei : kv.second) {
            const GeomEdge& edge = geom.edges[ei];
            double edgeLen = 0.0;
            if (edge.type == GeomEdge::LINE) {
                double dy = edge.endY - edge.startY;
                double dz = edge.endZ - edge.startZ;
                edgeLen = std::sqrt(dy*dy + dz*dz);
            } else {  // ARC
                edgeLen = std::abs(edge.radius * edge.sweepAngle);
            }
            info.edgeStartS[ei] = cumulative;
            cumulative += edgeLen;
        }
        info.totalArcLength = cumulative;
        result[panelNum] = info;
    }

    // 第二遍：计算每个 segment 的弧长区间
    // 从 plan.segments 统计每条 edge 的实际 segment 数（因去重可能少于离散点数-1）
    std::map<int, int> edgeTotalSegs;  // edgeIdx → 实际 segment 总数
    for (int si = 0; si < plan.totalSegments(); ++si)
        edgeTotalSegs[plan.segments[si].sourceEdge]++;

    std::map<int, int> edgeSegCount;  // edgeIdx → 已处理 segment 数
    for (int si = 0; si < plan.totalSegments(); ++si) {
        const auto& seg = plan.segments[si];
        int ei = seg.sourceEdge;
        int pn = seg.panelNum;

        auto it = result.find(pn);
        if (it == result.end()) continue;

        PanelArcInfo& info = it->second;
        auto esIt = info.edgeStartS.find(ei);
        if (esIt == info.edgeStartS.end()) continue;

        double edgeStart = esIt->second;
        int totalSegs = edgeTotalSegs[ei];
        if (totalSegs <= 0) continue;

        // 计算此 edge 的弧长
        const GeomEdge& edge = geom.edges[ei];
        double edgeLen;
        if (edge.type == GeomEdge::LINE) {
            double dy = edge.endY - edge.startY;
            double dz = edge.endZ - edge.startZ;
            edgeLen = std::sqrt(dy*dy + dz*dz);
        } else {
            edgeLen = std::abs(edge.radius * edge.sweepAngle);
        }

        int k = edgeSegCount[ei];  // 此 edge 内的第 k 个 segment（0-based）
        edgeSegCount[ei]++;

        double segStart = edgeStart + (double)k / totalSegs * edgeLen;
        double segEnd   = edgeStart + (double)(k + 1) / totalSegs * edgeLen;
        info.segSRange[si] = {segStart, segEnd};
    }

    return result;
}

// ===========================================================================
// D2-B: Panel 坐标轴范围计算（Cot=1/2 累计起点）
// ===========================================================================
std::map<int, ShellBuildPlanBuilder::PanelAxisRange>
ShellBuildPlanBuilder::computePanelAxisRanges(const ShellBuildPlan& plan)
{
    std::map<int, PanelAxisRange> result;
    for (const auto& seg : plan.segments) {
        int pn = seg.panelNum;
        double y1 = plan.nodes[seg.n1].y;
        double z1 = plan.nodes[seg.n1].z;
        double y2 = plan.nodes[seg.n2].y;
        double z2 = plan.nodes[seg.n2].z;
        auto it = result.find(pn);
        if (it == result.end()) {
            result[pn] = {y1, y1, z1, z1};
            it = result.find(pn);
        }
        if (y1 < it->second.yMin) it->second.yMin = y1;
        if (y2 < it->second.yMin) it->second.yMin = y2;
        if (y1 > it->second.yMax) it->second.yMax = y1;
        if (y2 > it->second.yMax) it->second.yMax = y2;
        if (z1 < it->second.zMin) it->second.zMin = z1;
        if (z2 < it->second.zMin) it->second.zMin = z2;
        if (z1 > it->second.zMax) it->second.zMax = z1;
        if (z2 > it->second.zMax) it->second.zMax = z2;
    }
    return result;
}

// ===========================================================================
// D2-B: Segment 三轴投影中点计算
// ===========================================================================
std::vector<ShellBuildPlanBuilder::SegmentProjection>
ShellBuildPlanBuilder::computeSegmentProjections(
    const ShellBuildPlan& plan,
    const std::map<int, PanelArcInfo>& panelArcs)
{
    std::vector<SegmentProjection> result(plan.totalSegments());
    for (int si = 0; si < plan.totalSegments(); ++si) {
        const auto& seg = plan.segments[si];
        SegmentProjection& p = result[si];
        // midY、midZ 来自节点端点（mm）
        p.midY = (plan.nodes[seg.n1].y + plan.nodes[seg.n2].y) * 0.5;
        p.midZ = (plan.nodes[seg.n1].z + plan.nodes[seg.n2].z) * 0.5;
        // midS 来自弧长范围（m）
        p.midS = 0.0;
        int pn = seg.panelNum;
        auto arcIt = panelArcs.find(pn);
        if (arcIt != panelArcs.end()) {
            auto srIt = arcIt->second.segSRange.find(si);
            if (srIt != arcIt->second.segSRange.end())
                p.midS = (srIt->second.first + srIt->second.second) * 0.5;
        }
    }
    return result;
}

// ===========================================================================
// D2-B: Cot=1/2/4 STRAKES → Segment 统一中点投影映射
// ===========================================================================
void ShellBuildPlanBuilder::mapStrakeToSegments(
    const std::vector<Ma2StrakeRec>& strakes,
    const std::map<int, PanelArcInfo>& panelArcs,
    const std::vector<SegmentProjection>& projections,
    const std::map<int, PanelAxisRange>& axisRanges,
    const SectionGeometry& geom,
    ShellBuildPlan& plan)
{
    // 辅助：获取 Panel 的显示名称
    auto panelName = [&](int pn) -> std::string {
        for (const auto& p : geom.panels)
            if (p.panelNum == pn) return p.name;
        return std::to_string(pn);
    };

    // 获取 Panel 坐标范围或默认值
    auto getAxisRange = [&](int pn) -> PanelAxisRange {
        auto it = axisRanges.find(pn);
        if (it != axisRanges.end()) return it->second;
        return {0.0, 0.0, 0.0, 0.0};
    };

    // 收集有 Segment 的 Panel（用于覆盖检查）
    std::set<int> panelsWithSegments;
    for (int si = 0; si < plan.totalSegments(); ++si)
        panelsWithSegments.insert(plan.segments[si].panelNum);

    // ---- D5-B：按 Panel 内原始 STRAKES 顺序连续推进（混合 Cot） ----
    // 不再按 (panelNum, cot) 分组；同一 Panel 内所有 Cot 按 MA2 文件顺序
    // 连续处理，每种 Cot 独立累计但不因 Cot 切换而重置。

    struct StrakeInterval {
        int panelNum, cot, strakeGroupIdx;
        double intervalStart, intervalEnd;  // Cot=1/2: mm, Cot=4: m
    };
    std::vector<StrakeInterval> allIntervals;
    std::map<int, int> groupCot;  // strakeGroupIdx → cot

    // 第一步：按 Panel 收集 STRAKES（保持 MA2 原始顺序）
    std::map<int, std::vector<int>> panelStrakeOrder;  // panelNum → [strakeIndex...]
    std::set<int> validCotPanels;
    for (int si = 0; si < (int)strakes.size(); ++si) {
        int c = strakes[si].cot;
        if (c == 1 || c == 2 || c == 4) {
            panelStrakeOrder[strakes[si].panel].push_back(si);
            validCotPanels.insert(strakes[si].panel);
        }
    }

    // 第二步：逐 Panel 按原始顺序处理，Cot 间不重置累计
    for (auto& pkv : panelStrakeOrder) {
        int panelNum = pkv.first;
        const std::vector<int>& strakeIdxs = pkv.second;

        PanelAxisRange range = getAxisRange(panelNum);
        bool hasArcInfo = (panelArcs.find(panelNum) != panelArcs.end());

        // 预计算该 Panel 是否有混合 Cot（Cot=1/2 + Cot=4）
        bool hasCot12 = false, hasCot4 = false;
        double totalCot4Wid = 0.0;
        for (int sidx : strakeIdxs) {
            int c = strakes[sidx].cot;
            if (c == 1 || c == 2) hasCot12 = true;
            if (c == 4) { hasCot4 = true; totalCot4Wid += strakes[sidx].wid; }
        }
        bool mixedCot = (hasCot12 && hasCot4);

        double panelArcLen = 0.0;
        if (hasArcInfo) {
            auto arcIt = panelArcs.find(panelNum);
            if (arcIt != panelArcs.end())
                panelArcLen = arcIt->second.totalArcLength;
        }

        // Cot=4 累计起点：
        //   纯 Cot=4 Panel → 从 0 开始（覆盖全弧长）。
        //   混合 Cot Panel → Cot=4 覆盖弧长尾段，从 panelArcLen - |totalCot4Wid| 开始。
        double cumY = range.yMin;
        double cumZ = range.zMin;
        double cumS = mixedCot ? (panelArcLen - std::abs(totalCot4Wid)) : 0.0;
        double sumWidS = 0.0;       // Cot=4 wid 累计 (m)，用于弧长闭合检查

        for (int sidx : strakeIdxs) {
            const Ma2StrakeRec& sr = strakes[sidx];
            if (sidx >= (int)plan.strakeGroups.size()) continue;
            StrakeGroup& sg = plan.strakeGroups[sidx];
            int cot = sr.cot;
            groupCot[sidx] = cot;

            double widScaled, intervalStart, intervalEnd;
            const char* axisLabel;
            bool isYZ;

            if (cot == 1) {
                widScaled = sr.wid * 1000.0;  // m → mm
                intervalStart = cumY;
                intervalEnd   = cumY + widScaled;
                if (intervalStart > intervalEnd)
                    std::swap(intervalStart, intervalEnd);
                cumY += widScaled;
                axisLabel = "Y";
                isYZ = true;
            } else if (cot == 2) {
                widScaled = sr.wid * 1000.0;  // m → mm
                intervalStart = cumZ;
                intervalEnd   = cumZ + widScaled;
                if (intervalStart > intervalEnd)
                    std::swap(intervalStart, intervalEnd);
                cumZ += widScaled;
                axisLabel = "Z";
                isYZ = true;
            } else {  // cot == 4
                widScaled = sr.wid;  // m
                intervalStart = cumS;
                intervalEnd   = cumS + widScaled;
                if (intervalStart > intervalEnd)
                    std::swap(intervalStart, intervalEnd);
                cumS += widScaled;
                sumWidS += sr.wid;
                axisLabel = "s";
                isYZ = false;
            }

            allIntervals.push_back({panelNum, cot, sidx, intervalStart, intervalEnd});

            // ---- 半开区间中点匹配 ----
            std::vector<int> foundSegs;
            if (intervalEnd - intervalStart > 1e-9) {
                for (int gi = 0; gi < plan.totalSegments(); ++gi) {
                    if (plan.segments[gi].panelNum != panelNum) continue;
                    if (gi >= (int)projections.size()) continue;

                    double coord;
                    if (cot == 1)
                        coord = projections[gi].midY;
                    else if (cot == 2)
                        coord = projections[gi].midZ;
                    else
                        coord = projections[gi].midS;

                    if (coord >= intervalStart && coord < intervalEnd)
                        foundSegs.push_back(gi);
                }
            }

            sg.segmentIndices = foundSegs;

            if (foundSegs.empty()) {
                char msg[200];
                snprintf(msg, sizeof(msg),
                    "Panel %d (%s) STRAKE line %d: Cot=%d %s-range [%.4f, %.4f) %s "
                    "covers zero segments; wid=%.4f m",
                    sr.panel, panelName(sr.panel).c_str(), sr.sourceLine,
                    cot, axisLabel, intervalStart, intervalEnd,
                    isYZ ? "mm" : "m", sr.wid);
                plan.issues.push_back(ParseIssue::warn(
                    geom.filePath, "STRAKE", sr.sourceLine, 0, "", msg));
            }
        }

        // Panel 级 Cot=4 弧长闭合检查（仅全 Cot=4 Panel 有效）
        if (hasArcInfo && sumWidS > 1e-9) {
            // 检查该 Panel 是否有 Cot=1/2 strake（混合 Cot 不要求弧长闭合）
            bool hasYZ = false;
            for (int sidx : strakeIdxs) {
                if (strakes[sidx].cot == 1 || strakes[sidx].cot == 2)
                    { hasYZ = true; break; }
            }
            if (!hasYZ) {
                auto arcIt = panelArcs.find(panelNum);
                double totalArc = arcIt->second.totalArcLength;
                double diff = std::abs(std::abs(sumWidS) - totalArc);
                double epsM = plan.chordTolMM / 1000.0;
                if (diff > epsM) {
                    char msg[200];
                    snprintf(msg, sizeof(msg),
                        "Panel %d (%s): sum of Cot=4 STRAKES |Wid|=%.4f m "
                        "differs from panel arc length %.4f m (diff=%.4f m)",
                        panelNum, panelName(panelNum).c_str(),
                        std::abs(sumWidS), totalArc, diff);
                    plan.issues.push_back(ParseIssue::warn(
                        geom.filePath, "STRAKE", 0, 0, "", msg));
                }
            }
        }
    }

    // ---- D2-B 门禁验证 ----

    // 1) Segment 几何重叠覆盖检查
    //    使用 segment 几何 span 与 STRAKE 区间的重叠判断（而非中点匹配），
    //    避免粗离散 segment 导致的假阳性覆盖缺口。
    {
        // 辅助：判断两个区间 [a1,a2) 和 [b1,b2) 是否重叠
        auto intervalsOverlap = [](double a1, double a2, double b1, double b2) -> bool {
            return a1 < b2 && b1 < a2;
        };

        for (int pn : validCotPanels) {
            if (!panelsWithSegments.count(pn)) continue;

            // 收集此 Panel 所有被中点匹配覆盖的 segment
            std::set<int> midpointCovered;
            for (const auto& sg : plan.strakeGroups) {
                if (sg.panelNum != pn) continue;
                for (int si : sg.segmentIndices)
                    midpointCovered.insert(si);
            }

            for (int si = 0; si < plan.totalSegments(); ++si) {
                if (plan.segments[si].panelNum != pn) continue;
                if (midpointCovered.count(si)) continue;  // 已被中点匹配覆盖

                const auto& seg = plan.segments[si];
                // Segment Y/Z 跨度（mm）：从节点端点直接计算
                double segY1 = plan.nodes[seg.n1].y;
                double segY2 = plan.nodes[seg.n2].y;
                double segZ1 = plan.nodes[seg.n1].z;
                double segZ2 = plan.nodes[seg.n2].z;
                double segYMin = segY1 < segY2 ? segY1 : segY2;
                double segYMax = segY1 > segY2 ? segY1 : segY2;
                double segZMin = segZ1 < segZ2 ? segZ1 : segZ2;
                double segZMax = segZ1 > segZ2 ? segZ1 : segZ2;

                // Segment S 跨度（m）：从 panelArcs 获取
                double segSMin = 0.0, segSMax = 0.0;
                bool hasSRange = false;
                auto arcIt = panelArcs.find(pn);
                if (arcIt != panelArcs.end()) {
                    auto srIt = arcIt->second.segSRange.find(si);
                    if (srIt != arcIt->second.segSRange.end()) {
                        segSMin = srIt->second.first;
                        segSMax = srIt->second.second;
                        hasSRange = true;
                    }
                }

                // 检查是否与任何 STRAKE 区间几何重叠
                bool geometricallyCovered = false;
                for (const auto& ival : allIntervals) {
                    if (ival.panelNum != pn) continue;
                    if (ival.cot == 1) {
                        if (intervalsOverlap(segYMin, segYMax, ival.intervalStart, ival.intervalEnd))
                            { geometricallyCovered = true; break; }
                    } else if (ival.cot == 2) {
                        if (intervalsOverlap(segZMin, segZMax, ival.intervalStart, ival.intervalEnd))
                            { geometricallyCovered = true; break; }
                    } else {  // cot == 4
                        if (hasSRange && intervalsOverlap(segSMin, segSMax, ival.intervalStart, ival.intervalEnd))
                            { geometricallyCovered = true; break; }
                    }
                }

                if (!geometricallyCovered) {
                    // 真实覆盖缺口 → FAIL
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                        "Panel %d (%s): segment %d (nodes %d-%d) geometric span "
                        "[Y=%.1f..%.1f mm, Z=%.1f..%.1f mm%s] is not covered "
                        "by any STRAKE interval; check STRAKES coverage completeness",
                        pn, panelName(pn).c_str(), si,
                        seg.n1, seg.n2,
                        segYMin, segYMax, segZMin, segZMax,
                        hasSRange ? "" : ", s=N/A");
                    plan.issues.push_back(ParseIssue::error(
                        geom.filePath, "STRAKE", 0, 0, "", msg));
                    plan.status = "FAIL";
                } else {
                    // 几何上有覆盖但中点未命中 → WARN（粗离散，D3 segment 分割后解除）
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                        "Panel %d (%s): segment %d (nodes %d-%d) geometrically overlaps "
                        "with STRAKE interval(s) but its midpoint is not captured; "
                        "coarse segment discretization — D3 segment splitting will resolve",
                        pn, panelName(pn).c_str(), si,
                        seg.n1, seg.n2);
                    plan.issues.push_back(ParseIssue::warn(
                        geom.filePath, "STRAKE", 0, 0, "", msg));
                }
            }
        }
    }

    // 2) 厚度冲突检查：同一 segment 被同 Cot 组多条 STRAKES 以不同厚度覆盖 → FAIL
    //    跨 Cot 组（Cot=1/2 vs Cot=4）厚度不同是正常的：不同结构件类型可共位
    {
        // segOwner：segmentIdx → {strakeGroupIdx, thicknessMM, cot}
        std::map<int, std::tuple<int, double, int>> segOwner;
        bool hasConflictError = false;
        for (int gi = 0; gi < (int)plan.strakeGroups.size(); ++gi) {
            const StrakeGroup& sg = plan.strakeGroups[gi];
            int cotGi = 0;
            auto cotIt = groupCot.find(gi);
            if (cotIt != groupCot.end()) cotGi = cotIt->second;

            for (int si : sg.segmentIndices) {
                auto it = segOwner.find(si);
                if (it == segOwner.end()) {
                    segOwner[si] = {gi, sg.thicknessMM, cotGi};
                } else {
                    int prevGi = std::get<0>(it->second);
                    double prevTh = std::get<1>(it->second);
                    int prevCot = std::get<2>(it->second);
                    double diff = std::abs(prevTh - sg.thicknessMM);

                    if (diff > 0.001 && cotGi == prevCot) {
                        // 同 Cot 组不同厚度 → ERROR（真正的厚度冲突）
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                            "Segment %d (nodes %d-%d, panel %d): Cot=%d StrakeGroup[%d] "
                            "thickness %.4f mm conflicts with StrakeGroup[%d] thickness "
                            "%.4f mm (diff=%.4f mm); same Cot group must have uniform thickness",
                            si, plan.segments[si].n1, plan.segments[si].n2,
                            plan.segments[si].panelNum, cotGi,
                            gi, sg.thicknessMM,
                            prevGi, prevTh, diff);
                        plan.issues.push_back(ParseIssue::error(
                            geom.filePath, "STRAKE", 0, 0, "", msg));
                        plan.status = "FAIL";
                        hasConflictError = true;
                    } else if (diff > 0.001 && cotGi != prevCot) {
                        // 跨 Cot 组不同厚度 → WARN（不同结构件类型，D3 分 SAM 后解除）
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                            "Segment %d (nodes %d-%d, panel %d): Cot=%d StrakeGroup[%d] "
                            "thickness %.4f mm vs Cot=%d StrakeGroup[%d] thickness %.4f mm; "
                            "cross-Cot thickness difference — D3 SAM assignment will resolve",
                            si, plan.segments[si].n1, plan.segments[si].n2,
                            plan.segments[si].panelNum,
                            cotGi, gi, sg.thicknessMM,
                            prevCot, prevGi, prevTh);
                        plan.issues.push_back(ParseIssue::warn(
                            geom.filePath, "STRAKE", 0, 0, "", msg));
                    } else {
                        // 同厚度重叠：仅 WARN（D3 segment 分割后应消除）
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                            "Segment %d (nodes %d-%d, panel %d): covered by "
                            "StrakeGroup[%d] and StrakeGroup[%d] with same thickness "
                            "%.4f mm; overlap may resolve after segment splitting",
                            si, plan.segments[si].n1, plan.segments[si].n2,
                            plan.segments[si].panelNum, gi,
                            prevGi, sg.thicknessMM);
                        plan.issues.push_back(ParseIssue::warn(
                            geom.filePath, "STRAKE", 0, 0, "", msg));
                    }
                }
            }
        }
        (void)hasConflictError;
    }
}

// ---------------------------------------------------------------------------
ShellBuildPlan ShellBuildPlanBuilder::build(
    const SectionGeometry& geom, const Config& cfg,
    const std::vector<Ma2StrakeRec>& strakes)
{
    ShellBuildPlan plan;
    plan.version      = ShellBuildPlan::CURRENT_VERSION;
    plan.sectionName  = geom.sectionName;
    plan.sourceFile   = geom.filePath;
    plan.status       = "PASS";
    plan.xStart       = cfg.xStartMM;
    plan.extrudeLen   = cfg.extrudeLenMM;
    plan.copyNumbers  = cfg.copyNumbers;
    plan.chordTolMM   = cfg.chordTolMM;

    auto failPlan = [&](const char* msg) {
        plan.issues.push_back(ParseIssue::error(geom.filePath, "PLAN", 0, 0, "", msg));
        plan.status = "FAIL";
    };

    // 传播 geometryIssues
    for (const auto& iss : geom.geometryIssues) {
        plan.issues.push_back(iss);
        if (iss.level == IssueLevel::ERROR) plan.status = "FAIL";
    }

    // 参数校验
    if (!std::isfinite(cfg.xStartMM)) failPlan("X start is not finite");
    if (!std::isfinite(cfg.extrudeLenMM) || cfg.extrudeLenMM <= 0.0)
        failPlan("Extrusion length must be positive and finite");
    if (cfg.copyNumbers < 1) failPlan("Number of divisions must be at least 1");
    if (!std::isfinite(cfg.chordTolMM) || cfg.chordTolMM <= 0.0)
        failPlan("Chord tolerance must be positive and finite");
    if (cfg.xStartMM > 1e9 || cfg.extrudeLenMM > 1e9 || cfg.copyNumbers > 10000)
        failPlan("Modeling parameters are outside the reasonable range");

    if (plan.failed() && geom.edges.empty()) return plan;
    if (geom.edges.empty()) { failPlan("No geometry edges"); return plan; }

    // 辅助：从 point 索引获取 sourceLine
    auto getPointSourceLine = [&](int ptIdx) -> int {
        if (ptIdx >= 0 && ptIdx < (int)geom.points.size()) {
            int nii = geom.points[ptIdx].nodeInfoIdx;
            if (nii >= 0 && nii < (int)geom.nodeInfo.size())
                return geom.nodeInfo[nii].sourceLine;
        }
        return 0;
    };

    // 离散化每条边
    std::vector<DiscEdgeData> discEdges;
    bool hasFatalEdge = false;

    for (size_t ei = 0; ei < geom.edges.size(); ++ei) {
        const GeomEdge& edge = geom.edges[ei];
        DiscEdgeData de;
        de.panelNum = (edge.panelIdx >= 0 && edge.panelIdx < (int)geom.panels.size())
                       ? geom.panels[edge.panelIdx].panelNum : 0;
        de.edgeType = (edge.type == GeomEdge::LINE) ? 'L' : 'A';
        de.edgeIdx  = (int)ei;

        int startLine = getPointSourceLine(edge.startPointIdx);
        int endLine   = getPointSourceLine(edge.endPointIdx);

        if (edge.type == GeomEdge::LINE) {
            double len = dist(edge.startY, edge.startZ, edge.endY, edge.endZ);
            if (len < 1e-9) {
                char msg[128]; snprintf(msg, sizeof(msg), "Edge %zu: zero-length line", ei);
                plan.issues.push_back(ParseIssue::error(geom.filePath, "EDGE", 0, 0, "", msg));
                hasFatalEdge = true; continue;
            }
            de.pts = discretizeLine(edge.startY, edge.startZ, edge.endY, edge.endZ,
                                    startLine, endLine);
        } else if (edge.type == GeomEdge::ARC) {
            if (!std::isfinite(edge.radius) || edge.radius < 1e-9) {
                char msg[128]; snprintf(msg, sizeof(msg), "Edge %zu: invalid arc radius", ei);
                plan.issues.push_back(ParseIssue::error(geom.filePath, "EDGE", 0, 0, "", msg));
                hasFatalEdge = true; continue;
            }
            de.pts = discretizeArc(edge.centerY, edge.centerZ, edge.radius,
                                   edge.startAngle, edge.sweepAngle,
                                   cfg.chordTolMM, plan.issues, geom.filePath, (int)ei,
                                   startLine, endLine);
            if (de.pts.empty()) { hasFatalEdge = true; continue; }
        } else {
            char msg[128]; snprintf(msg, sizeof(msg), "Edge %zu: unknown type %d", ei, (int)edge.type);
            plan.issues.push_back(ParseIssue::error(geom.filePath, "EDGE", 0, 0, "", msg));
            hasFatalEdge = true; continue;
        }
        discEdges.push_back(de);
    }

    if (hasFatalEdge) plan.status = "FAIL";
    if (discEdges.empty()) { if (plan.status != "FAIL") plan.status = "FAIL"; return plan; }

    // 节点去重
    const double TOL_M = 1e-6;
    std::map<std::pair<int,int>, int> coordToNode;
    struct UniqueCoord { double y, z; int sourceLine; };
    std::vector<UniqueCoord> uniqueCoords;

    auto getOrCreateNode = [&](double y, double z, int sl) -> int {
        if (!std::isfinite(y) || !std::isfinite(z)) return -1;
        int by = (int)std::floor(y / TOL_M + 0.5);
        int bz = (int)std::floor(z / TOL_M + 0.5);
        auto it = coordToNode.find({by, bz});
        if (it != coordToNode.end()) {
            // 保留非零 sourceLine
            if (sl != 0 && uniqueCoords[it->second].sourceLine == 0)
                uniqueCoords[it->second].sourceLine = sl;
            return it->second;
        }
        int id = (int)uniqueCoords.size();
        coordToNode[{by, bz}] = id;
        uniqueCoords.push_back({y, z, sl});
        return id;
    };

    // 第一遍：收集坐标
    for (const auto& de : discEdges) {
        for (const auto& pt : de.pts) {
            if (!std::isfinite(pt.y) || !std::isfinite(pt.z)) {
                failPlan("Node coordinates contain NaN/Inf"); return plan;
            }
            getOrCreateNode(pt.y, pt.z, pt.sourceLine);
        }
    }

    // 生成 Segments + 重复检测
    std::set<std::pair<int,int>> segSet;
    for (const auto& de : discEdges) {
        for (size_t i = 0; i + 1 < de.pts.size(); ++i) {
            int n1 = getOrCreateNode(de.pts[i].y, de.pts[i].z, de.pts[i].sourceLine);
            int n2 = getOrCreateNode(de.pts[i+1].y, de.pts[i+1].z, de.pts[i+1].sourceLine);
            if (n1 < 0 || n2 < 0 || n1 == n2) continue;
            auto key = std::make_pair(std::min(n1, n2), std::max(n1, n2));
            if (segSet.count(key)) {
                char msg[128]; snprintf(msg, sizeof(msg), "Duplicate segment (%d,%d)", n1, n2);
                plan.issues.push_back(ParseIssue::error(geom.filePath, "SEGMENT", 0, 0, "", msg));
                plan.status = "FAIL"; continue;
            }
            segSet.insert(key);
            plan.segments.push_back({n1, n2, de.edgeIdx, de.panelNum, de.edgeType});
        }
    }

    if (plan.segments.empty() && plan.status != "FAIL") plan.status = "FAIL";

    // 填充节点 (m→mm), 来源字段
    for (size_t i = 0; i < uniqueCoords.size(); ++i) {
        ShellBuildPlan::Node n;
        n.x = cfg.xStartMM;
        n.y = uniqueCoords[i].y * 1000.0;
        n.z = uniqueCoords[i].z * 1000.0;
        n.id = (int)i;
        n.sourcePanel = 0;
        n.sourceLine  = uniqueCoords[i].sourceLine;
        for (const auto& de : discEdges) {
            for (const auto& pt : de.pts) {
                if (std::abs(pt.y - uniqueCoords[i].y) < 1e-9 &&
                    std::abs(pt.z - uniqueCoords[i].z) < 1e-9) {
                    n.sourcePanel = de.panelNum;
                    break;
                }
            }
            if (n.sourcePanel != 0) break;
        }
        plan.nodes.push_back(n);
    }

    // ---- 构建板厚分组（D1 新增） ----
    // 一把 STRAKES 记录即一个 StrakeGroup；segmentIndices 由 D2 映射填入。
    {
        // 先收集有 Segment 的 Panel 集合
        std::set<int> panelsWithSegments;
        for (int si = 0; si < plan.totalSegments(); ++si)
            panelsWithSegments.insert(plan.segments[si].panelNum);

        // 按 STRAKES 记录逐条生成 StrakeGroup（非按 Panel 合并）
        for (const auto& sr : strakes) {
            StrakeGroup sg;
            sg.panelNum      = sr.panel;
            sg.thicknessMM   = sr.th;
            sg.materialIdx   = sr.material;
            sg.segmentIndices.clear();  // 由 D2 映射填入

            // 厚度必须为正有限值
            if (!std::isfinite(sg.thicknessMM) || sg.thicknessMM <= 0.0) {
                char msg[160];
                snprintf(msg, sizeof(msg),
                    "Panel %d STRAKE line %d: thickness is invalid (%.4f mm); "
                    "a positive, finite value is required",
                    sr.panel, sr.sourceLine, sg.thicknessMM);
                plan.issues.push_back(ParseIssue::error(
                    geom.filePath, "STRAKE", sr.sourceLine, 0, "", msg));
                plan.status = "FAIL";
            }
            plan.strakeGroups.push_back(sg);
        }

        // ---- D2-B: 弧长计算 + 投影 + Cot=1/2/4 映射 ----
        auto panelArcs = computePanelArcLengths(geom, discEdges, plan);
        auto axisRanges = computePanelAxisRanges(plan);
        auto projections = computeSegmentProjections(plan, panelArcs);
        mapStrakeToSegments(strakes, panelArcs, projections, axisRanges, geom, plan);

        // 有 Segment 的 Panel 必须至少有一条 STRAKES
        for (int pn : panelsWithSegments) {
            bool found = false;
            for (const auto& sr : strakes) {
                if (sr.panel == pn) { found = true; break; }
            }
            if (!found) {
                char msg[128];
                snprintf(msg, sizeof(msg),
                    "Panel %d has segments but no STRAKES record; "
                    "cannot assign plate thickness", pn);
                plan.issues.push_back(ParseIssue::error(
                    geom.filePath, "STRAKE", 0, 0, "", msg));
                plan.status = "FAIL";
            }
        }
    }

    // 规模门禁
    if (plan.expectedQuads() > ShellBuildPlan::MAX_EXPECTED_QUADS) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Expected shell element count %" PRId64 " exceeds limit %" PRId64,
                 plan.expectedQuads(), ShellBuildPlan::MAX_EXPECTED_QUADS);
        plan.issues.push_back(ParseIssue::error(geom.filePath, "PLAN", 0, 0, "", msg));
        plan.status = "FAIL";
    }

    // NaN/Inf 检查
    for (const auto& n : plan.nodes) {
        if (!std::isfinite(n.x) || !std::isfinite(n.y) || !std::isfinite(n.z)) {
            plan.issues.push_back(ParseIssue::error(geom.filePath, "NODE", 0, 0, "", "NaN/Inf"));
            plan.status = "FAIL"; break;
        }
    }

    return plan;
}
