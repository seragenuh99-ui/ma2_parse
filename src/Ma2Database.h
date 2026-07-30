/* -*- mode: c++ -*- */
#ifndef Ma2Database_h
#define Ma2Database_h

//
// MA2 数据库识别 —— 以 SECTION 分隔线为界将块归入数据库，
// 并将每个数据库分类为 SECTION、BHA 或 TORSION。
//

#include "Ma2Reader.h"
#include <string>
#include <vector>
#include <set>

// ---------------------------------------------------------------------------
// Ma2Database —— 一个逻辑数据库（SECTION、BHA 或 TORSION）
// ---------------------------------------------------------------------------
struct Ma2Database {
    std::string            dbType;        // "SECTION"、"BHA"、"TORSION"、"UNKNOWN"
    std::string            name;          // 取自 MAIN 块首条数据行
    int                    startLine;     // 1-based，SECTION 分隔线所在行
    std::vector<Ma2Block>  blocks;        // 属于本数据库的所有块
    std::vector<std::string> blockNames;  // 与 blocks[] 平行
    std::vector<std::string> mainLines;   // MAIN 块的内容行
};

// ---------------------------------------------------------------------------
// Ma2FileDatabases —— 处理一个 .ma2 文件的结果
// ---------------------------------------------------------------------------
struct Ma2FileDatabases {
    std::string               fileName;     // 文件名
    std::string               filePath;     // 完整路径
    int                       totalBlocks;  // 文件总块数
    std::vector<Ma2Database>  databases;    // 识别出的数据库列表
};

// ---------------------------------------------------------------------------
// DatabaseClassifier —— 静态方法
// ---------------------------------------------------------------------------
class DatabaseClassifier {
public:
    /// 将原始文件中的所有块分组为数据库并逐一分类。
    static std::vector<Ma2Database> buildFromRawFile(
        const Ma2RawFile& raw, const std::string& filePath);

    /// 根据块清单和 MAIN 块内容对单个数据库分类。
    static std::string classify(
        const std::vector<std::string>& blockNames,
        const std::vector<std::string>& mainLines);

    /// 从 MAIN 块行中提取人类可读的数据库名称。
    static std::string extractName(const std::vector<std::string>& mainLines);

private:
    // 各类型的块签名集合
    static const std::set<std::string> SECTION_SIG;
    static const std::set<std::string> BHA_SIG;
    static const std::set<std::string> TORSION_SIG;
};

#endif  // Ma2Database_h
