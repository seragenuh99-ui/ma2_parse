/* -*- mode: c++ -*- */
#include "SectionGeometryBuilder.h"
#include <sstream>
#include <cstdio>
#include <algorithm>
#include <map>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ---------------------------------------------------------------------------
// normalizeAngle：角度归一化
// ---------------------------------------------------------------------------
double SectionGeometryBuilder::normalizeAngle(double a) {
    while (a >  M_PI) a -= 2.0 * M_PI;
    while (a <= -M_PI) a += 2.0 * M_PI;
    return a;
}

// ---------------------------------------------------------------------------
// buildArcFromEndpoints：构造 ShCur=3 圆弧
// ---------------------------------------------------------------------------
bool SectionGeometryBuilder::buildArcFromEndpoints(
    double y1, double z1, double y2, double z2, double signedR,
    GeomEdge& outEdge,
    SectionGeometry& geom, int panelIdx, int sIdx, int eIdx,
    int nodeLineNum)
{
    double d = dist(y1, z1, y2, z2);
    double absR = std::abs(signedR);

    if (d < 1e-12) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=3 endpoints coincide (d=%.6g m); arc skipped", nodeLineNum, d);
        geom.geometryIssues.push_back(ParseIssue::error(
            geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    double halfChord = d * 0.5;
    if (absR < halfChord - 1e-9) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=3 |R|=%.6g < half-chord %.6g m; arc cannot be constructed",
                 nodeLineNum, absR, halfChord);
        geom.geometryIssues.push_back(ParseIssue::error(
            geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    double a;
    if (absR - halfChord < 1e-9) {
        a = 0.0;
    } else {
        a = std::sqrt(absR * absR - halfChord * halfChord);
    }

    double my = (y1 + y2) * 0.5;
    double mz = (z1 + z2) * 0.5;

    double dy = y2 - y1;
    double dz = z2 - z1;
    double ny = -dz / d;   // 左侧法向 (CCW)
    double nz =  dy / d;

    double sign = (signedR > 0.0) ? 1.0 : -1.0;
    double cy = my + sign * a * ny;
    double cz = mz + sign * a * nz;

    double startAngle = std::atan2(z1 - cz, y1 - cy);
    double endAngle   = std::atan2(z2 - cz, y2 - cy);
    double sweep = endAngle - startAngle;

    if (signedR > 0.0) {
        if (sweep < -1e-12) sweep += 2.0 * M_PI;
    } else {
        if (sweep > 1e-12) sweep -= 2.0 * M_PI;
    }

    if (std::abs(sweep) < 1e-6) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=3 arc sweep is too small (%.3g rad); arc skipped",
                 nodeLineNum, sweep);
        geom.geometryIssues.push_back(ParseIssue::error(
geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    bool cw = (sweep < 0.0);
    outEdge = GeomEdge::makeArc(panelIdx, sIdx, eIdx,
                                y1, z1, y2, z2,
                                cy, cz, absR,
                                startAngle, sweep, cw);
    return true;
}

// ---------------------------------------------------------------------------
// buildTangentArc：构造 ShCur=4 相切圆弧
// ---------------------------------------------------------------------------
bool SectionGeometryBuilder::buildTangentArc(
    double y1, double z1, double y2, double z2,
    double tanY, double tanZ, double signedR,
    GeomEdge& outEdge,
    SectionGeometry& geom, int panelIdx, int sIdx, int eIdx,
    int nodeLineNum)
{
    double absR = std::abs(signedR);

    double dty = tanY - y1;
    double dtz = tanZ - z1;
    double dtLen = std::sqrt(dty*dty + dtz*dtz);

    if (dtLen < 1e-12) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=4 tangent point coincides with the previous node; tangent direction is undefined",
                 nodeLineNum);
        geom.geometryIssues.push_back(ParseIssue::error(
geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    double tux = dty / dtLen;
    double tuz = dtz / dtLen;

    double sign = (signedR > 0.0) ? 1.0 : -1.0;
    double cy = y1 + sign * absR * (-tuz);
    double cz = z1 + sign * absR * ( tux);

    double distCtoP2 = dist(cy, cz, y2, z2);
    double tol = std::max(1e-6 * absR, 1e-9);
    if (std::abs(distCtoP2 - absR) > tol) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=4 tangent arc does not close: |C-P2|=%.6g |R|=%.6g (difference %.3g m)",
                 nodeLineNum, distCtoP2, absR, std::abs(distCtoP2 - absR));
        geom.geometryIssues.push_back(ParseIssue::error(
geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    double d12 = dist(y1, z1, y2, z2);
    if (d12 < 1e-12) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=4 endpoints coincide", nodeLineNum);
        geom.geometryIssues.push_back(ParseIssue::error(
geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    double startAngle = std::atan2(z1 - cz, y1 - cy);
    double endAngle   = std::atan2(z2 - cz, y2 - cy);
    double sweep = normalizeAngle(endAngle - startAngle);

    double chordDy = y2 - y1, chordDz = z2 - z1;
    double chordLen = std::sqrt(chordDy*chordDy + chordDz*chordDz);
    double dot = (tux * chordDy + tuz * chordDz) / chordLen;

    if (dot < 0.0 && std::abs(sweep) < M_PI - 1e-6) {
        if (sweep > 0.0) sweep -= 2.0 * M_PI;
        else sweep += 2.0 * M_PI;
    }

    if (signedR > 0.0 && sweep < -1e-12) sweep += 2.0 * M_PI;
    else if (signedR < 0.0 && sweep > 1e-12) sweep -= 2.0 * M_PI;

    if (std::abs(sweep) < 1e-6) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Line %d: ShCur=4 tangent-arc sweep is too small (%.3g rad)", nodeLineNum, sweep);
        geom.geometryIssues.push_back(ParseIssue::error(
geom.filePath, "NODES", nodeLineNum, 0, "", msg));
        return false;
    }

    bool cw = (sweep < 0.0);
    outEdge = GeomEdge::makeArc(panelIdx, sIdx, eIdx,
                                y1, z1, y2, z2,
                                cy, cz, absR,
                                startAngle, sweep, cw);
    return true;
}

// ---------------------------------------------------------------------------
// build：构建二维截面几何
// ---------------------------------------------------------------------------
SectionGeometry SectionGeometryBuilder::build(const ParsedSection& section)
{
    SectionGeometry geom;
    geom.sectionName = section.dbName;
    geom.filePath    = section.fileName;
    geom.sectX       = section.mainRec.sectX;
    geom.symFlag     = section.mainRec.symFlag;

    // ---- 复制 Panel 显示信息 ----
    for (const auto& p : section.panels) {
        GeomPanelInfo pi;
        pi.name       = p.name;
        pi.panelNum   = p.panelNum;
        pi.sourceLine = p.sourceLine;
        geom.panels.push_back(pi);
    }

    // ---- 复制 Node 显示信息并计算 panelOrder ----
    // panelOrder：1-based 顺序号，按 panel 分组并在组内递增
    std::map<int, int> panelOrderCounter;  // panelNum → next order
    for (const auto& n : section.nodes) {
        int order = ++panelOrderCounter[n.panel];  // 1-based

        GeomNodeInfo ni;
        ni.sourceLine = n.sourceLine;
        ni.panel      = n.panel;
        ni.inod       = n.inod;
        ni.panelOrder = order;
        ni.shCur      = n.shCur;
        ni.shYT       = n.shYT;
        ni.shZT       = n.shZT;
        ni.shR        = n.shR;
        ni.inter      = n.inter;
        ni.ipan       = n.ipan;

        std::ostringstream rawStr;
        for (size_t ti = 0; ti < n.raw.size(); ++ti) {
            if (ti > 0) rawStr << "|";
            rawStr << n.raw[ti];
        }
        ni.rawTokensStr = rawStr.str();

        geom.nodeInfo.push_back(ni);
    }

    // ---- 检查 ----
    if (section.panels.empty()) {
        geom.geometryIssues.push_back(ParseIssue::warn(
geom.filePath, "PANELS", section.startLine, 0, "", "No PANELS records"));
        return geom;
    }
    if (section.nodes.empty()) {
        geom.geometryIssues.push_back(ParseIssue::warn(
geom.filePath, "NODES", section.startLine, 0, "", "No NODES records"));
        return geom;
    }

    // ---- 按 panel 分组节点 ----
    std::map<int, std::vector<int>> panelNodeIndices;
    for (int ni = 0; ni < (int)section.nodes.size(); ++ni) {
        int pn = section.nodes[ni].panel;
        panelNodeIndices[pn].push_back(ni);
    }

    // ---- 逐 panel 构建几何 ----
    for (int pi = 0; pi < (int)section.panels.size(); ++pi) {
        const auto& panel = section.panels[pi];
        int pn = panel.panelNum;

        auto it = panelNodeIndices.find(pn);
        if (it == panelNodeIndices.end() || it->second.empty()) {
            char msg[128];
            snprintf(msg, sizeof(msg),
                     "PANEL \"%s\" (panelNum=%d, line %d) has no associated nodes",
                     panel.name.c_str(), pn, panel.sourceLine);
            geom.geometryIssues.push_back(ParseIssue::warn(
    geom.filePath, "PANELS", panel.sourceLine, 0, "", msg));
            continue;
        }

        const auto& nodeIndices = it->second;
        int nodesInPanel = (int)nodeIndices.size();

        // 只有一个节点：只创建点
        if (nodesInPanel == 1) {
            int ni = nodeIndices[0];
            const auto& node = section.nodes[ni];
            GeomPoint gp;
            gp.y = node.y; gp.z = node.z;
            gp.nodeInfoIdx = ni;
            gp.panelIdx = pi;
            geom.points.push_back(gp);
            continue;
        }

        int  prevPointIdx = -1;
        double prevY = 0.0, prevZ = 0.0;

        for (int li = 0; li < nodesInPanel; ++li) {
            int ni = nodeIndices[li];
            const auto& node = section.nodes[ni];

            // 坐标异常检查
            if (std::abs(node.y) > 1e6 || std::abs(node.z) > 1e6) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Line %d: coordinates (%.3g, %.3g) are unusually large",
                         node.sourceLine, node.y, node.z);
                geom.geometryIssues.push_back(ParseIssue::warn(
        geom.filePath, "NODES", node.sourceLine, 0, "", msg));
            }

            // 创建当前点
            GeomPoint gp;
            gp.y = node.y; gp.z = node.z;
            gp.nodeInfoIdx = ni;
            gp.panelIdx = pi;
            int curPointIdx = (int)geom.points.size();
            geom.points.push_back(gp);

            // 首节点：不创建前驱边
            if (li == 0) {
                if (node.shCur != 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Line %d: first Panel node has ShCur=%d (expected 0); curve type ignored",
                             node.sourceLine, node.shCur);
                    geom.geometryIssues.push_back(ParseIssue::error(
            geom.filePath, "NODES", node.sourceLine, 0, "", msg));
                }
                prevPointIdx = curPointIdx;
                prevY = node.y; prevZ = node.z;
                continue;
            }

            // 重合点检查
            double edgeLen = dist(prevY, prevZ, node.y, node.z);
            if (edgeLen < 1e-9) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Line %d: coordinates coincide with the previous node (Y=%.6g, Z=%.6g); skipped",
                         node.sourceLine, node.y, node.z);
                geom.geometryIssues.push_back(ParseIssue::error(
        geom.filePath, "NODES", node.sourceLine, 0, "", msg));
                prevPointIdx = curPointIdx;
                prevY = node.y; prevZ = node.z;
                continue;
            }

            // 根据 ShCur 创建边
            GeomEdge edge;
            bool edgeCreated = false;

            switch (node.shCur) {
            case 1:  // 直线
                edge = GeomEdge::makeLine(pi, prevPointIdx, curPointIdx,
                                          prevY, prevZ, node.y, node.z);
                edgeCreated = true;
                break;

            case 3:  // 普通圆弧 — 失败不创建边
                edgeCreated = buildArcFromEndpoints(
                    prevY, prevZ, node.y, node.z, node.shR,
                    edge, geom, pi, prevPointIdx, curPointIdx,
                    node.sourceLine);
                break;

            case 4:  // 相切圆弧 — 失败不创建边
                edgeCreated = buildTangentArc(
                    prevY, prevZ, node.y, node.z,
                    node.shYT, node.shZT, node.shR,
                    edge, geom, pi, prevPointIdx, curPointIdx,
                    node.sourceLine);
                break;

            case 0:  // 断点 — 不创建边
                {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Line %d: ShCur=0 (break point) appears at a non-first node; path split",
                             node.sourceLine);
                    geom.geometryIssues.push_back(ParseIssue::error(
            geom.filePath, "NODES", node.sourceLine, 0, "", msg));
                }
                break;

            default:  // 未知 ShCur — 不创建边
                {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Line %d: unknown ShCur=%d (valid: 0,1,3,4); edge skipped",
                             node.sourceLine, node.shCur);
                    geom.geometryIssues.push_back(ParseIssue::error(
            geom.filePath, "NODES", node.sourceLine, 0, "", msg));
                }
                break;
            }

            if (edgeCreated) {
                geom.edges.push_back(edge);
            }

            prevPointIdx = curPointIdx;
            prevY = node.y; prevZ = node.z;
        }
    }

    return geom;
}
