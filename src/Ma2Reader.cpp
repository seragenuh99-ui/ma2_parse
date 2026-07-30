/* -*- mode: c++ -*- */
#include "Ma2Reader.h"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <regex>
#include <algorithm>
#include <cstring>
#include <cstdio>

// ---------------------------------------------------------------------------
// 内部辅助函数
// ---------------------------------------------------------------------------

// 匹配块分隔线：------------------ 块名 ------------------
static const std::regex BLOCK_MARKER_RE(
    "^\\-{10,}\\s+(.+?)\\s+\\-{10,}$"
);

static bool isBlockMarker(const std::string& line) {
    return std::regex_match(line, BLOCK_MARKER_RE);
}

static std::string extractBlockName(const std::string& line) {
    std::smatch m;
    if (std::regex_match(line, m, BLOCK_MARKER_RE)) {
        std::string name = m[1].str();
        // 去掉尾部空格
        while (!name.empty() && name.back() == ' ') name.pop_back();
        return name;
    }
    return "";
}

// ---------------------------------------------------------------------------
// computeFingerprint —— 文件身份标识占位
//   完整的 SHA-256 由外部 Python 3 回归工具计算。
//   C++ 插件返回基于文件大小的标识符供快速比对。
// ---------------------------------------------------------------------------
#include <sstream>
#include <iomanip>
std::string Ma2Reader::computeFingerprint(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary | std::ios::ate);
    std::ostringstream oss;
    oss << "size:" << std::hex << (in.is_open() ? in.tellg() : std::streampos(0));
    return oss.str();
}

// ---------------------------------------------------------------------------
// scan —— 扫描完整的 MA2 文件
// ---------------------------------------------------------------------------
Ma2RawFile Ma2Reader::scan(const std::string& path) {
    std::ifstream in(path.c_str());
    if (!in.is_open()) {
        throw std::runtime_error("Unable to open file: " + path);
    }

    Ma2RawFile result;
    result.path = path;
    result.totalLines = 0;
    result.sizeBytes = 0;

    // 获取文件大小
    in.seekg(0, std::ios::end);
    result.sizeBytes = static_cast<int64_t>(in.tellg());
    in.seekg(0, std::ios::beg);

    // 计算哈希
    result.fingerprint = computeFingerprint(path);

    std::vector<Ma2Block> blocks;
    Ma2Block currentBlock;
    bool inBlock = false;
    std::string line;
    int lineNum = 0;

    while (std::getline(in, line)) {
        lineNum++;
        // 去掉行尾 CR
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (isBlockMarker(line)) {
            // 关闭前一个块
            if (inBlock) {
                currentBlock.endLine = lineNum - 1;
                currentBlock.contentLines = currentBlock.endLine - currentBlock.startLine;
                blocks.push_back(currentBlock);
            }

            // 开始新块
            currentBlock.name = extractBlockName(line);
            currentBlock.startLine = lineNum;
            currentBlock.endLine = 0;
            currentBlock.contentLines = 0;
            inBlock = true;
        }
    }

    // 关闭最后一个块
    if (inBlock) {
        currentBlock.endLine = lineNum;
        currentBlock.contentLines = currentBlock.endLine - currentBlock.startLine;
        blocks.push_back(currentBlock);
    }

    result.totalLines = lineNum;
    result.blocks = blocks;
    return result;
}

// ---------------------------------------------------------------------------
// readBlockLines —— 读取块内容行（跳过分隔线本身）
// ---------------------------------------------------------------------------
std::vector<std::string> Ma2Reader::readBlockLines(
    const std::string& path, const Ma2Block& block)
{
    std::vector<std::string> lines;
    std::ifstream in(path.c_str());
    if (!in.is_open()) return lines;

    std::string line;
    int lineNum = 0;
    while (std::getline(in, line)) {
        lineNum++;
        if (lineNum <= block.startLine) continue;  // 跳过分隔线
        if (lineNum > block.endLine) break;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}
