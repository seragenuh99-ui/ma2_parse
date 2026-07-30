/* -*- mode: c++ -*- */
#ifndef Ma2Validator_h
#define Ma2Validator_h

//
// MA2 SECTION 校验器 —— 计数闭合与引用有效性检查。
//

#include "Ma2SectionParser.h"
#include <string>
#include <vector>
#include <set>
#include <map>
#include <sstream>

// ---------------------------------------------------------------------------
// StiffGroupKey —— STIFF LOC/SCANT 关联的复合键
// ---------------------------------------------------------------------------
struct StiffGroupKey {
    int panel;  // 目标 Panel 编号
    int igrp;   // Panel 内部的纵骨布置组号 (1-based)
    bool operator<(const StiffGroupKey& o) const {
        if (panel != o.panel) return panel < o.panel;
        return igrp < o.igrp;
    }
};

// ---------------------------------------------------------------------------
// ValidationCheck —— 单条校验结果
// ---------------------------------------------------------------------------
struct ValidationCheck {
    std::string id;        // 校验编号，如 "V1_NNODE"、"V2_NSTIGR" 等
    std::string status;    // "PASS"、"FAIL"、"WARN"
    int         declared;  // PANELS 中声明的数量
    int         actual;    // 实际解析到的行数
    std::string message;   // 失败或警告时的人类可读说明
};

// ---------------------------------------------------------------------------
// SectionValidation —— 单个 SECTION 的校验结果
// ---------------------------------------------------------------------------
struct SectionValidation {
    std::string                database;         // "文件名 / 截面名"
    std::string                overall;          // "PASS" 或 "FAIL"
    // 汇总数值
    int sumNnode, sumNstigr, sumNstrake;
    int actualNodes, actualStiffLoc, actualStrakes, actualStiffScant;
    int sumNstiff;   // STIFF LOC 各行的 Nstiff 之和
    std::vector<ValidationCheck> checks;
};

// ---------------------------------------------------------------------------
// Ma2Validator
// ---------------------------------------------------------------------------
class Ma2Validator {
public:
    /// 对单个已解析 SECTION 执行全部校验。
    static SectionValidation validate(const ParsedSection& sec,
                                       const std::string& fileName);

private:
    /// 解析问题检查：存在 ERROR 级别 ParseIssue 则 overall=FAIL
    static void checkParseIssues(const ParsedSection& sec, SectionValidation& v);
    /// V1-V4：PANELS 声明计数与实际块行数的闭合校验
    static void checkV1_V4(const ParsedSection& sec, SectionValidation& v);
    /// V5-V7：引用有效性与逐组 Nstiff 闭合
    static void checkV5_V6(const ParsedSection& sec, SectionValidation& v);
};

#endif  // Ma2Validator_h
