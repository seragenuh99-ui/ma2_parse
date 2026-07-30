/* -*- mode: c++ -*- */
#ifndef Ma2Reader_h
#define Ma2Reader_h

//
// MA2 块扫描器：将 MARS for Windows 文本数据库读入命名块列表。
// 纯 C++; 不依赖 SAM 或 Qt。
//

#include <string>
#include <vector>
#include <cstdint>

// ---------------------------------------------------------------------------
// Ma2Block —— MA2 文件中的一个命名块
// ---------------------------------------------------------------------------
struct Ma2Block {
    std::string name;          // 块名称，例如 "MARSWIN"、"SECTION"、"NODES"
    int         startLine;     // 1-based，分隔线所在行
    int         endLine;       // 1-based，最后一行内容（或下一块分隔线减 1）
    int         contentLines;  // endLine - startLine
};

// ---------------------------------------------------------------------------
// Ma2RawFile —— 扫描一个 .ma2 文件的结果
// ---------------------------------------------------------------------------
struct Ma2RawFile {
    std::string            path;        // 文件路径
    std::string            fingerprint; // 文件指纹（大小十六进制）
    int64_t                sizeBytes;   // 文件大小（字节）
    int                    totalLines;  // 文件总行数
    std::vector<Ma2Block>  blocks;      // 块列表
};

// ---------------------------------------------------------------------------
// Ma2Reader —— 静态文件扫描器
// ---------------------------------------------------------------------------
class Ma2Reader {
public:
    /// 扫描 path 指向的文件，返回原始文件结构。
    /// 遇到 I/O 错误时抛出 std::runtime_error。
    static Ma2RawFile scan(const std::string& path);

    /// 读取单个块的文本行（不含分隔线本身）。
    /// 返回字符串向量。
    static std::vector<std::string> readBlockLines(
        const std::string& path, const Ma2Block& block);

private:
    static std::string computeFingerprint(const std::string& path);
};

#endif  // Ma2Reader_h
