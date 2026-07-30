/* -*- mode: c++ -*- */
#ifndef Ma2SectionParser_h
#define Ma2SectionParser_h

//
// MA2 SECTION 字段解析器：将 SECTION 数据库内的六个关键块
// 解析为结构化记录，同时保留原始 token 数组和源文件行号。
//

#include "Ma2Reader.h"
#include "Ma2Database.h"
#include "Ma2ParseIssue.h"
#include <string>
#include <vector>
#include <set>
#include <map>

// ---------------------------------------------------------------------------
// 各块对应的记录结构体（均含源行号和原始 token）
// ---------------------------------------------------------------------------

// MAIN 块的结构化记录
struct Ma2MainRec {
    int         sourceLine;     // 源行号 (1-based)
    std::string name;           // section 名称（第一条数据行全文）
    double      sectX;          // X 坐标 (m)，取自第二条数据行首列
    int         symFlag;        // 对称标志：0=total, 1=quasi, 2=not sym（来自MA2注释头）
    std::vector<std::string> raw; // 第二条数据行的原始 token
};

// PANELS 块的一行
struct Ma2PanelRec {
    int         sourceLine;  // MA2 源文件行号 (1-based)
    std::string name;        // 面板名称
    std::string bending, spanS, spanL;
    int         nnode, nstigr, panelNum, nstrake, ntrans, nspan, ndeckL;
    std::vector<std::string> raw;  // 保留原始 token
};

// NODES 块的一行
struct Ma2NodeRec {
    int    sourceLine;  // MA2 源文件行号 (1-based)
    int    panel;
    double y, z;
    int    absN, inter, ipan, inod, shCur;
    double shYT, shZT, shR;
    int    pCod, knuc;
    std::vector<std::string> raw;  // 保留原始 token
};

// STRAKES 块的一行
struct Ma2StrakeRec {
    int    sourceLine;  // MA2 源文件行号 (1-based)
    int    panel;
    double wid, th;
    int    cot;
    double hLoc, hBr;   // 几何定位量，单位为 m（三份样本证实含小数）
    int    material;
    std::vector<std::string> raw;
};

// STIFF LOC 块的一行
struct Ma2StiffLocRec {
    int    sourceLine;  // MA2 源文件行号 (1-based)
    int    panel, ipan, inod, nstiff;
    double start;
    int    cot;         // 枚举: 1=y, 2=z, 4=s
    double spac;
    int    dir, side, flange;
    std::vector<std::string> raw;
};

// STIFF SCANT 块的一行
struct Ma2StiffScantRec {
    int    sourceLine;  // MA2 源文件行号 (1-based)
    int    ipan, type;
    double hweb, tweb, hflan, tflan;
    int    mater, igrp;
    double beff, spanR;
    int    bracket;
    double brLen;
    int    brType;
    std::vector<std::string> raw;
};

// ---------------------------------------------------------------------------
// ParsedSection：解析完成的 SECTION 数据库
// ---------------------------------------------------------------------------
struct ParsedSection {
    std::string                    dbName;        // 数据库名称
    std::string                    dbType;        // 数据库类型
    std::string                    fileName;      // 所属文件名
    int                            startLine;     // 起始行号

    // MAIN 结构化记录（同时保留原始行供审计）
    Ma2MainRec                     mainRec;
    std::vector<std::string>       mainRawLines;  // 原始行备份，供审计导出

    // 解析后的记录
    std::vector<Ma2PanelRec>       panels;        // PANELS 面板列表
    std::vector<Ma2NodeRec>        nodes;         // NODES 节点列表
    std::vector<Ma2StrakeRec>      strakes;       // STRAKES 板带列表
    std::vector<Ma2StiffLocRec>    stiffLoc;      // STIFF LOC 纵骨位置列表
    std::vector<Ma2StiffScantRec>  stiffScant;    // STIFF SCANT 纵骨尺寸列表

    // 实际计数
    int nNodes, nStrakes, nStiffLoc, nStiffScant;

    // 解析问题列表
    std::vector<ParseIssue>        issues;
};

// ---------------------------------------------------------------------------
// Ma2SectionParser
// ---------------------------------------------------------------------------
class Ma2SectionParser {
public:
    /// 解析一个数据库（必须为 SECTION 类型）。
    static ParsedSection parse(
        const Ma2Database& db, const std::string& filePath);

public:
    // 严格的数值解析（失败时写入 issues）—— 供外部辅助函数使用
    static double parseDouble(
        const std::string& filePath, const std::string& blockName,
        int lineNum, int colNum, const std::string& raw,
        std::vector<ParseIssue>& issues, bool* ok = nullptr);
    static int parseInt(
        const std::string& filePath, const std::string& blockName,
        int lineNum, int colNum, const std::string& raw,
        std::vector<ParseIssue>& issues, bool* ok = nullptr);

    /// 验证枚举值是否在合法集合中，失败时追加 ERROR 级别 ParseIssue。
    /// 返回 true 表示验证通过。
    static bool validateEnum(
        const std::string& filePath, const std::string& blockName,
        int lineNum, int colNum, const std::string& rawValue,
        int parsedValue, const std::set<int>& validValues,
        const std::string& fieldName,
        std::vector<ParseIssue>& issues);

    // 逐块解析（公开以便测试可直接调用）
    static void parseMain(
        const std::string& filePath,
        const std::vector<std::string>& lines, ParsedSection& out,
        int blockStartLine);

private:
    // 分词器
    static std::vector<std::string> tokenize(const std::string& line);
    static bool isDataLine(const std::string& line);

    // 逐块解析函数
    static void parsePanels(
        const std::string& filePath,
        const std::vector<std::string>& lines, ParsedSection& out,
        int blockStartLine);
    static void parseNodes(
        const std::string& filePath,
        const std::vector<std::string>& lines, ParsedSection& out,
        int blockStartLine);
    static void parseStrakes(
        const std::string& filePath,
        const std::vector<std::string>& lines, ParsedSection& out,
        int blockStartLine);
    static void parseStiffLoc(
        const std::string& filePath,
        const std::vector<std::string>& lines, ParsedSection& out,
        int blockStartLine);
    static void parseStiffScant(
        const std::string& filePath,
        const std::vector<std::string>& lines, ParsedSection& out,
        int blockStartLine);
};

#endif  // Ma2SectionParser_h
