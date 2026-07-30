/* -*- mode: c++ -*- */
#include "Ma2Validator.h"

// ---------------------------------------------------------------------------
// checkParseIssues：解析错误传播到总体结果
//   存在任何 ERROR 级别 ParseIssue 则 overall=FAIL。
// ---------------------------------------------------------------------------
void Ma2Validator::checkParseIssues(const ParsedSection& sec, SectionValidation& v) {
    int errCount = 0, warnCount = 0;
    for (const auto& iss : sec.issues) {
        if (iss.level == IssueLevel::ERROR) errCount++;
        else if (iss.level == IssueLevel::WARN) warnCount++;
    }

    ValidationCheck c;
    c.id       = "V0_PARSE_ISSUES";
    c.declared = 0;
    c.actual   = errCount;
    if (errCount == 0) {
        c.status = "PASS";
    } else {
        c.status = "FAIL";
        v.overall = "FAIL";
        char buf[128];
        snprintf(buf, sizeof(buf), "Parsing produced %d ERROR issue(s) and %d WARN issue(s); data is not reliable",
                 errCount, warnCount);
        c.message = buf;
    }
    v.checks.push_back(c);
}

// ---------------------------------------------------------------------------
// checkV1_V4：四项计数闭合校验
//   V1：PANELS.Nnode  总和 == NODES    实际行数
//   V2：PANELS.Nstigr 总和 == STIFF LOC 实际行数
//   V3：PANELS.NStrake 总和 == STRAKES  实际行数
//   V4：STIFF LOC.Nstiff 总和 == STIFF SCANT 实际行数
// ---------------------------------------------------------------------------
void Ma2Validator::checkV1_V4(const ParsedSection& sec, SectionValidation& v) {
    // 汇总 PANELS 声明的计数
    v.sumNnode   = 0;
    v.sumNstigr  = 0;
    v.sumNstrake = 0;
    for (const auto& p : sec.panels) {
        v.sumNnode   += p.nnode;
        v.sumNstigr  += p.nstigr;
        v.sumNstrake += p.nstrake;
    }

    v.actualNodes      = sec.nNodes;
    v.actualStiffLoc   = sec.nStiffLoc;
    v.actualStrakes    = sec.nStrakes;
    v.actualStiffScant = sec.nStiffScant;

    // 汇总 STIFF LOC 各行 Nstiff
    v.sumNstiff = 0;
    for (const auto& sl : sec.stiffLoc) {
        v.sumNstiff += sl.nstiff;
    }

    ValidationCheck c;

    // V1：Nnode → NODES
    c.id = "V1_NNODE"; c.declared = v.sumNnode; c.actual = v.actualNodes;
    if (v.sumNnode == v.actualNodes) {
        c.status = "PASS";
    } else {
        c.status = "FAIL";
        char buf[128];
        snprintf(buf, sizeof(buf), "PANELS Nnode total %d != NODES row count %d",
                 v.sumNnode, v.actualNodes);
        c.message = buf;
        v.overall = "FAIL";
    }
    v.checks.push_back(c);

    // V2：Nstigr → STIFF LOC
    c = ValidationCheck();
    c.id = "V2_NSTIGR"; c.declared = v.sumNstigr; c.actual = v.actualStiffLoc;
    if (v.sumNstigr == v.actualStiffLoc) {
        c.status = "PASS";
    } else {
        c.status = "FAIL";
        char buf[128];
        snprintf(buf, sizeof(buf), "PANELS Nstigr total %d != STIFF LOC row count %d",
                 v.sumNstigr, v.actualStiffLoc);
        c.message = buf;
        v.overall = "FAIL";
    }
    v.checks.push_back(c);

    // V3：NStrake → STRAKES
    c = ValidationCheck();
    c.id = "V3_NSTRAKE"; c.declared = v.sumNstrake; c.actual = v.actualStrakes;
    if (v.sumNstrake == v.actualStrakes) {
        c.status = "PASS";
    } else {
        c.status = "FAIL";
        char buf[128];
        snprintf(buf, sizeof(buf), "PANELS NStrake total %d != STRAKES row count %d",
                 v.sumNstrake, v.actualStrakes);
        c.message = buf;
        v.overall = "FAIL";
    }
    v.checks.push_back(c);

    // V4：STIFF LOC Nstiff 总和 → STIFF SCANT
    c = ValidationCheck();
    c.id = "V4_NSTIFF"; c.declared = v.sumNstiff; c.actual = v.actualStiffScant;
    if (v.sumNstiff == v.actualStiffScant) {
        c.status = "PASS";
    } else {
        c.status = "FAIL";
        char buf[128];
        snprintf(buf, sizeof(buf), "STIFF LOC Nstiff total %d != STIFF SCANT row count %d",
                 v.sumNstiff, v.actualStiffScant);
        c.message = buf;
        v.overall = "FAIL";
    }
    v.checks.push_back(c);
}

// ---------------------------------------------------------------------------
// checkV5_V6：引用有效性
//   V5：STIFF SCANT (ipan, igrp) 复合键 ↔ STIFF LOC (panel, 组序号) 关联
//   V6：STIFF LOC.Panel 引用的面板编号是否在 PANELS.PanelNum 中存在
// ---------------------------------------------------------------------------
void Ma2Validator::checkV5_V6(const ParsedSection& sec, SectionValidation& v) {
    // =========================================================================
    // V5：(Panel, Igrp) 复合键关联
    //
    // STIFF LOC 中同一 panel 下每条记录为一个布置组，组序号为 1-based 出现顺序。
    // STIFF SCANT 通过 (ipan, igrp) 引用这些组。
    // =========================================================================
    {
        // 构建 STIFF LOC 组索引: (panel, 1-based 序号) → LOC 行在 stiffLoc 中的索引
        std::map<StiffGroupKey, int> locGroupMap;  // key → stiffLoc index
        std::map<int, int> panelGroupCount;         // panel → number of LOC groups

        for (size_t i = 0; i < sec.stiffLoc.size(); ++i) {
            int p = sec.stiffLoc[i].panel;
            panelGroupCount[p]++;
            StiffGroupKey key;
            key.panel = p;
            key.igrp  = panelGroupCount[p];  // 1-based sequential
            locGroupMap[key] = (int)i;
        }

        // 反过来: 统计每个 STIFF LOC 组匹配到的 STIFF SCANT 行
        std::map<StiffGroupKey, int> matchedScantCount;
        std::vector<std::string> orphanScantMsgs;   // STIFF SCANT 找不到 LOC 组
        int totalScant = 0;
        int matchedScant = 0;

        for (const auto& ss : sec.stiffScant) {
            if (ss.igrp == 0) continue;  // igrp=0 表示无组关联，跳过
            totalScant++;

            StiffGroupKey key;
            key.panel = ss.ipan;
            key.igrp  = ss.igrp;

            auto it = locGroupMap.find(key);
            if (it != locGroupMap.end()) {
                matchedScant++;
                matchedScantCount[key]++;
            } else {
                char buf[128];
                snprintf(buf, sizeof(buf),
                         "STIFF SCANT line %d: (ipan=%d, igrp=%d) has no matching STIFF LOC group",
                         ss.sourceLine, ss.ipan, ss.igrp);
                orphanScantMsgs.push_back(buf);
            }
        }

        // 统计孤儿 LOC 组（无 STIFF SCANT 的组）
        std::vector<std::string> orphanGroupMsgs;
        int orphanGroupCount = 0;
        for (const auto& kv : locGroupMap) {
            if (matchedScantCount.find(kv.first) == matchedScantCount.end()) {
                orphanGroupCount++;
                char buf[128];
                snprintf(buf, sizeof(buf),
                         "STIFF LOC line %d: (panel=%d, igrp=%d) has no matching STIFF SCANT profile record",
                         sec.stiffLoc[kv.second].sourceLine, kv.first.panel, kv.first.igrp);
                orphanGroupMsgs.push_back(buf);
            }
        }

        // 输出 V5 结果
        {
            ValidationCheck c;
            c.id = "V5_STIFF_GROUP_ASSOC";
            c.declared = (int)locGroupMap.size();   // STIFF LOC 组总数
            c.actual   = totalScant;                 // 有 igrp 的 STIFF SCANT 行数

            std::ostringstream oss;
            oss << "LOC groups=" << locGroupMap.size()
                << " SCANT(with igrp)=" << totalScant
                << " matched=" << matchedScant;

            if (orphanGroupCount > 0 || !orphanScantMsgs.empty()) {
                oss << " orphan groups(no profile)=" << orphanGroupCount
                    << " orphan profiles(no group)=" << orphanScantMsgs.size();
                c.status = "WARN";

                if (!orphanScantMsgs.empty()) {
                    oss << " | orphan profiles:";
                    for (size_t i = 0; i < orphanScantMsgs.size() && i < 3; ++i) {
                        oss << " [" << orphanScantMsgs[i] << "]";
                    }
                    if (orphanScantMsgs.size() > 3) oss << " ...total " << orphanScantMsgs.size();
                }
                if (orphanGroupCount > 0) {
                    oss << " | orphan groups:";
                    for (size_t i = 0; i < orphanGroupMsgs.size() && i < 3; ++i) {
                        oss << " [" << orphanGroupMsgs[i] << "]";
                    }
                    if (orphanGroupMsgs.size() > 3) oss << " ...total " << orphanGroupMsgs.size();
                }
            } else {
                c.status = "PASS";
            }
            c.message = oss.str();
            v.checks.push_back(c);
        }
    }

    // =========================================================================
    // V7：逐组 Nstiff 闭合校验
    //   每组 STIFF LOC 的 Nstiff 应等于该组匹配到的 STIFF SCANT 行数
    // =========================================================================
    {
        // 复用 V5 中构建的组索引
        std::map<StiffGroupKey, int> locGroupMap;
        std::map<int, int> panelGroupCount;
        for (size_t i = 0; i < sec.stiffLoc.size(); ++i) {
            int p = sec.stiffLoc[i].panel;
            panelGroupCount[p]++;
            StiffGroupKey key;
            key.panel = p;
            key.igrp  = panelGroupCount[p];
            locGroupMap[key] = (int)i;
        }

        // 统计每组匹配到的 SCANT 行数
        std::map<StiffGroupKey, int> scantPerGroup;
        for (const auto& ss : sec.stiffScant) {
            if (ss.igrp == 0) continue;
            StiffGroupKey key;
            key.panel = ss.ipan;
            key.igrp  = ss.igrp;
            scantPerGroup[key]++;
        }

        int mismatchCount = 0;
        int orphanGroupNstiff = 0;  // 有 LOC 但无 SCANT 的组
        std::vector<std::string> mismatchMsgs;
        for (const auto& kv : locGroupMap) {
            int locIdx = kv.second;
            int declaredNstiff = sec.stiffLoc[locIdx].nstiff;
            int actualCount = scantPerGroup[kv.first];  // 0 if not found

            if (declaredNstiff != actualCount) {
                mismatchCount++;
                if (actualCount == 0) orphanGroupNstiff++;

                char buf[200];
                snprintf(buf, sizeof(buf),
                         "STIFF LOC line %d (panel=%d, igrp=%d): Nstiff=%d "
                         "but STIFF SCANT contains %d record(s)",
                         sec.stiffLoc[locIdx].sourceLine,
                         kv.first.panel, kv.first.igrp,
                         declaredNstiff, actualCount);
                mismatchMsgs.push_back(buf);
            }
        }

        ValidationCheck c;
        c.id = "V7_NSTIFF_PER_GROUP";
        c.declared = (int)locGroupMap.size();  // 组总数
        c.actual   = (int)locGroupMap.size() - mismatchCount;  // 匹配的组数
        if (mismatchCount == 0) {
            c.status = "PASS";
        } else {
            c.status = "FAIL";
            v.overall = "FAIL";

            std::ostringstream oss;
            oss << "Nstiff mismatch: " << mismatchCount << " group(s)"
                << " (" << orphanGroupNstiff << " group(s) have no profile records)";
            for (size_t i = 0; i < mismatchMsgs.size() && i < 3; ++i) {
                oss << " | " << mismatchMsgs[i];
            }
            if (mismatchMsgs.size() > 3)
                oss << " ...total " << mismatchMsgs.size() << " groups";
            c.message = oss.str();
        }
        v.checks.push_back(c);
    }

    // =========================================================================
    // V6：STIFF LOC 中 Panel 引用检查
    // =========================================================================
    {
        std::set<int> panelNums;
        for (const auto& p : sec.panels) panelNums.insert(p.panelNum);

        std::set<int> unknownPanels;
        for (const auto& sl : sec.stiffLoc) {
            if (sl.panel != 0 && panelNums.find(sl.panel) == panelNums.end()) {
                unknownPanels.insert(sl.panel);
            }
        }

        ValidationCheck c;
        c.id       = "V6_SLOC_PANEL_REF";
        c.declared = (int)sec.stiffLoc.size();  // STIFF LOC 总行数
        c.actual   = (int)sec.stiffLoc.size() - (int)unknownPanels.size();
        if (unknownPanels.empty()) {
            c.status = "PASS";
        } else {
            c.status = "WARN";
            c.message = "A STIFF LOC Panel value was not found in PANELS PanelNum";
        }
        v.checks.push_back(c);
    }
}

// ---------------------------------------------------------------------------
// validate：入口，执行全部检查
// ---------------------------------------------------------------------------
SectionValidation Ma2Validator::validate(
    const ParsedSection& sec, const std::string& fileName)
{
    SectionValidation v;
    v.database = fileName + " / " + sec.dbName;
    v.overall  = "PASS";

    checkParseIssues(sec, v);  // V0: 解析错误检查（最先，可单独 FAIL）
    checkV1_V4(sec, v);
    checkV5_V6(sec, v);        // V5-V7

    return v;
}
