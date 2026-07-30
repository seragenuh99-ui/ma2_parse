/* -*- mode: c++ -*- */
#include "Ma2Database.h"
#include <algorithm>

// ---------------------------------------------------------------------------
// 各类数据库的块签名
// ---------------------------------------------------------------------------
const std::set<std::string> DatabaseClassifier::SECTION_SIG = {
    "STRAKES", "STIFF LOC", "STIFF SCANT"
};
const std::set<std::string> DatabaseClassifier::BHA_SIG = {
    "PRIMARY STIFF", "SECONDARY STIFF", "BRACK SCANT",
    "SPAN SCANT", "SPAN BRACK", "BH CORR", "BH STRAKE"
};
const std::set<std::string> DatabaseClassifier::TORSION_SIG = {
    "TOR RESULTS", "HOLDS", "BEAM MODELS", "TRANS BEAM", "LONG BEAM"
};

// ---------------------------------------------------------------------------
// 辅助：判断是否为注释行或空行
// ---------------------------------------------------------------------------
static bool isCommentOrBlank(const std::string& line) {
    const std::string& s = line;
    // 去掉左边空白
    size_t pos = s.find_first_not_of(" \t\r\n");
    if (pos == std::string::npos) return true;
    return s[pos] == '*';
}

// ---------------------------------------------------------------------------
// extractName —— 从 MAIN 块提取首条非注释数据行作为名称
// ---------------------------------------------------------------------------
std::string DatabaseClassifier::extractName(const std::vector<std::string>& mainLines) {
    for (const auto& line : mainLines) {
        if (!isCommentOrBlank(line)) {
            // 去首尾空白
            size_t a = line.find_first_not_of(" \t\r\n");
            size_t b = line.find_last_not_of(" \t\r\n");
            if (a != std::string::npos)
                return line.substr(a, b - a + 1);
        }
    }
    return "";
}

// ---------------------------------------------------------------------------
// classify —— 根据块签名和 MAIN 内容判断数据库类型
// ---------------------------------------------------------------------------
std::string DatabaseClassifier::classify(
    const std::vector<std::string>& blockNames,
    const std::vector<std::string>& mainLines)
{
    std::set<std::string> namesSet(blockNames.begin(), blockNames.end());

    // 按特征块优先级判断：TORSION > BHA > SECTION
    for (const auto& sig : TORSION_SIG) {
        if (namesSet.count(sig)) return "TORSION";
    }
    for (const auto& sig : BHA_SIG) {
        if (namesSet.count(sig)) return "BHA";
    }
    for (const auto& sig : SECTION_SIG) {
        if (namesSet.count(sig)) return "SECTION";
    }

    // 回退：检查 MAIN 中的人类可读名称
    std::string nm = extractName(mainLines);
    std::string lower;
    for (char c : nm) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lower.find("bulkhead") != std::string::npos ||
        lower.find("bhd") != std::string::npos)
        return "BHA";
    if (lower.find("torsion") != std::string::npos)
        return "TORSION";

    // 检查 MAIN 行中是否有 "Section ID" 或 "SectX" 表头
    for (const auto& line : mainLines) {
        if (line.find("Section ID") != std::string::npos ||
            line.find("SectX") != std::string::npos)
            return "SECTION";
    }

    return "UNKNOWN";
}

// ---------------------------------------------------------------------------
// buildFromRawFile —— 将原始文件的块按 SECTION 分组并分类
// ---------------------------------------------------------------------------
std::vector<Ma2Database> DatabaseClassifier::buildFromRawFile(
    const Ma2RawFile& raw, const std::string& filePath)
{
    std::vector<Ma2Database> result;
    Ma2Database currentDb;
    bool inDb = false;

    for (const auto& blk : raw.blocks) {
        if (blk.name == "SECTION") {
            // 关闭前一个数据库
            if (inDb) {
                result.push_back(currentDb);
                currentDb = Ma2Database();
                inDb = false;
            }

            currentDb.startLine = blk.startLine;
            currentDb.blocks.push_back(blk);
            currentDb.blockNames.push_back(blk.name);
            inDb = true;
            continue;
        }

        if (inDb) {
            currentDb.blocks.push_back(blk);
            currentDb.blockNames.push_back(blk.name);

            if (blk.name == "MAIN") {
                currentDb.mainLines = Ma2Reader::readBlockLines(filePath, blk);
            }
        }
    }

    // 关闭最后一个数据库
    if (inDb) {
        result.push_back(currentDb);
    }

    // 逐一分类并命名
    for (auto& db : result) {
        db.dbType = classify(db.blockNames, db.mainLines);
        db.name = extractName(db.mainLines);
    }

    return result;
}
