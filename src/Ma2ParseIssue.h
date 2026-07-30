/* -*- mode: c++ -*- */
#ifndef Ma2ParseIssue_h
#define Ma2ParseIssue_h

//
// 统一的解析错误/警告结构。
// 所有解析器在遇到问题时向 ParsedSection 的 issues 列表追加记录。
//

#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// IssueLevel：问题级别
// ---------------------------------------------------------------------------
enum class IssueLevel {
    ERROR,   // 解析无法继续，该字段/行被跳过
    WARN,    // 值可疑但解析可继续
    INFO     // 仅提示（如未知块类型）
};

// ---------------------------------------------------------------------------
// ParseIssue：单条解析问题
// ---------------------------------------------------------------------------
struct ParseIssue {
    IssueLevel  level;         // 错误级别
    std::string filePath;      // 所属文件路径
    std::string blockName;     // 所在块名称，如 "NODES"、"STIFF SCANT"
    int         lineNumber;    // MA2 源文件行号 (1-based), 0 表示未知
    int         columnNumber;  // 列号 (1-based), 0 表示未知
    std::string rawValue;      // 原始字段值（截断至 80 字符）
    std::string message;       // 人类可读的错误说明

    // 工厂方法
    static ParseIssue error(const std::string& file,
                            const std::string& block,
                            int line, int col,
                            const std::string& raw,
                            const std::string& msg) {
        ParseIssue p;
        p.level = IssueLevel::ERROR;
        p.filePath = file;
        p.blockName = block;
        p.lineNumber = line;
        p.columnNumber = col;
        p.rawValue = raw.size() > 80 ? raw.substr(0, 80) + "..." : raw;
        p.message = msg;
        return p;
    }

    static ParseIssue warn(const std::string& file,
                           const std::string& block,
                           int line, int col,
                           const std::string& raw,
                           const std::string& msg) {
        ParseIssue p = error(file, block, line, col, raw, msg);
        p.level = IssueLevel::WARN;
        return p;
    }

    static ParseIssue info(const std::string& file,
                           const std::string& block,
                           const std::string& msg) {
        ParseIssue p;
        p.level = IssueLevel::INFO;
        p.filePath = file;
        p.blockName = block;
        p.lineNumber = 0;
        p.columnNumber = 0;
        p.message = msg;
        return p;
    }
};

#endif  // Ma2ParseIssue_h
