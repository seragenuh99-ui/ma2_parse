/* -*- mode: c++ -*- */
#include "Ma2SectionParser.h"
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstring>

// ---------------------------------------------------------------------------
// 辅助函数
// ---------------------------------------------------------------------------
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// ---------------------------------------------------------------------------
// isDataLine：判断是否为数据行（非注释、非空、非分隔线）
// ---------------------------------------------------------------------------
bool Ma2SectionParser::isDataLine(const std::string& line) {
    std::string t = trim(line);
    if (t.empty()) return false;
    if (t[0] == '*') return false;
    if (t.size() >= 3 && t[0] == '-' && t[1] == '-') return false;
    return true;
}

// ---------------------------------------------------------------------------
// tokenize：按制表符分割并 trim
// ---------------------------------------------------------------------------
std::vector<std::string> Ma2SectionParser::tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    std::istringstream ss(line);
    std::string tok;
    while (std::getline(ss, tok, '\t')) {
        tokens.push_back(trim(tok));
    }
    return tokens;
}

// ---------------------------------------------------------------------------
// parseDouble：严格解析浮点数
//   使用 strtod() 并验证: 全部字符被转换、无残余、无溢出、非 nan/inf。
//   失败时追加 ParseIssue。
// ---------------------------------------------------------------------------
double Ma2SectionParser::parseDouble(
    const std::string& filePath, const std::string& blockName,
    int lineNum, int colNum, const std::string& raw,
    std::vector<ParseIssue>& issues, bool* ok)
{
    if (raw.empty()) {
        char msg[128];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: an empty string is not a valid number",
                 blockName.c_str(), lineNum, colNum);
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0.0;
    }

    errno = 0;
    char* endptr = nullptr;
    const char* start = raw.c_str();
    double val = std::strtod(start, &endptr);

    // 检查 1: 没有任何字符被转换
    if (endptr == start) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: \"%s\" is not a valid number (strtod converted no characters)",
                 blockName.c_str(), lineNum, colNum, raw.c_str());
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0.0;
    }

    // 检查 2: 有残余字符 (如 "123abc")
    // 跳过尾部空白
    while (*endptr && (*endptr == ' ' || *endptr == '\t' || *endptr == '\r' || *endptr == '\n'))
        endptr++;
    if (*endptr != '\0') {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: \"%s\" is not a valid number (trailing characters '%s')",
                 blockName.c_str(), lineNum, colNum, raw.c_str(), endptr);
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0.0;
    }

    // 检查 3: 溢出 (ERANGE)
    if (errno == ERANGE) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: numeric overflow in \"%s\"",
                 blockName.c_str(), lineNum, colNum, raw.c_str());
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return val;
    }

    // 检查 4: 拒绝 nan / inf (strtod 可解析但几何计算中不可用)
    if (!std::isfinite(val)) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: \"%s\" is not finite (nan/inf)",
                 blockName.c_str(), lineNum, colNum, raw.c_str());
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0.0;
    }

    if (ok) *ok = true;
    return val;
}

// ---------------------------------------------------------------------------
// parseInt：严格解析整数
//   拒绝单独的正负号 ("+", "-") 和非数字字符。
// ---------------------------------------------------------------------------
int Ma2SectionParser::parseInt(
    const std::string& filePath, const std::string& blockName,
    int lineNum, int colNum, const std::string& raw,
    std::vector<ParseIssue>& issues, bool* ok)
{
    if (raw.empty()) {
        char msg[128];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: an empty string is not a valid integer",
                 blockName.c_str(), lineNum, colNum);
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0;
    }
    bool valid = true;
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '-' || c == '+') {
            if (i != 0) { valid = false; break; }
        } else if (!std::isdigit(static_cast<unsigned char>(c))) {
            valid = false;
            break;
        }
    }
    if (!valid) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: \"%s\" is not a valid integer",
                 blockName.c_str(), lineNum, colNum, raw.c_str());
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0;
    }

    // 拒绝单独的正负号 (atoi 会返回 0，但这不是合法的整数值)
    if (raw == "+" || raw == "-") {
        char msg[128];
        snprintf(msg, sizeof(msg),
                 "%s block, line %d, column %d: \"%s\" is a sign without digits, not a valid integer",
                 blockName.c_str(), lineNum, colNum, raw.c_str());
        issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, raw, msg));
        if (ok) *ok = false;
        return 0;
    }

    if (ok) *ok = true;
    return std::atoi(raw.c_str());
}

// ---------------------------------------------------------------------------
// validateEnum：通用枚举验证
//   验证 parsedValue 是否在 validValues 中。
//   失败时追加 ERROR 级别 ParseIssue，不静默改为 0。
//   返回 true 表示验证通过。
// ---------------------------------------------------------------------------
bool Ma2SectionParser::validateEnum(
    const std::string& filePath, const std::string& blockName,
    int lineNum, int colNum, const std::string& rawValue,
    int parsedValue, const std::set<int>& validValues,
    const std::string& fieldName,
    std::vector<ParseIssue>& issues)
{
    if (validValues.find(parsedValue) != validValues.end()) {
        return true;
    }

    // 构建合法值列表字符串
    std::ostringstream legalList;
    int count = 0;
    for (auto it = validValues.begin(); it != validValues.end(); ++it) {
        if (count > 0) legalList << "/";
        legalList << *it;
        count++;
    }

    char msg[256];
    snprintf(msg, sizeof(msg),
             "%s block, line %d, column %d: \"%s\" gives %s=%d, outside the valid set [%s]",
             blockName.c_str(), lineNum, colNum,
             rawValue.c_str(), fieldName.c_str(), parsedValue,
             legalList.str().c_str());
    issues.push_back(ParseIssue::error(filePath, blockName, lineNum, colNum, rawValue, msg));
    return false;
}

// ---------------------------------------------------------------------------
// parseMain：结构化解析 MAIN 块
//   第一条数据行 → name（section 名称）
//   第二条数据行首列 → sectX (double)
//   symFlag: 扫描注释头 "* Sym flag" 后的数据行首列（0/1/2），
//            找不到则设为 -1（未知）。
// ---------------------------------------------------------------------------
void Ma2SectionParser::parseMain(
    const std::string& filePath,
    const std::vector<std::string>& lines, ParsedSection& out,
    int blockStartLine)
{
    out.mainRawLines = lines;  // 保留原始行供审计
    out.mainRec.symFlag = -1;  // 默认未知

    // 收集所有数据行（同时记录原始行号）
    std::vector<std::pair<int, std::string>> dataLines;  // (lineNum, line)
    for (size_t li = 0; li < lines.size(); ++li) {
        if (!isDataLine(lines[li])) continue;
        int lineNum = blockStartLine + 1 + (int)li;
        dataLines.push_back({lineNum, lines[li]});
    }

    if (dataLines.empty()) {
        char msg[128];
        snprintf(msg, sizeof(msg), "MAIN block contains no data rows");
        out.issues.push_back(ParseIssue::warn(filePath, "MAIN", blockStartLine, 0, "", msg));
        return;
    }

    // 第一条数据行 → name
    out.mainRec.sourceLine = dataLines[0].first;
    out.mainRec.name       = trim(dataLines[0].second);

    // 需要至少 2 条数据行才有 sectX
    if (dataLines.size() < 2) {
        char msg[128];
        snprintf(msg, sizeof(msg), "MAIN block contains only %d data row(s); SectX cannot be extracted",
                 (int)dataLines.size());
        out.issues.push_back(ParseIssue::warn(filePath, "MAIN", dataLines[0].first, 0, "", msg));
        out.mainRec.sectX = 0.0;
        return;
    }

    // 第二条数据行首列 → sectX
    int lineNum2 = dataLines[1].first;
    auto toks = tokenize(dataLines[1].second);
    out.mainRec.raw = toks;

    if (toks.empty()) {
        char msg[128];
        snprintf(msg, sizeof(msg), "The second MAIN data row contains no tokens");
        out.issues.push_back(ParseIssue::warn(filePath, "MAIN", lineNum2, 0, "", msg));
        out.mainRec.sectX = 0.0;
        return;
    }

    // 第 0 个 token → sectX
    out.mainRec.sectX = parseDouble(filePath, "MAIN", lineNum2, 1, toks[0], out.issues);

    // ----- 扫描 SymFlag -----
    // 在所有行中查找包含 "Sym flag" 的注释头（大小写不敏感），
    // 然后取该注释头之后的第一条数据行的首列。
    for (size_t li = 0; li < lines.size(); ++li) {
        std::string trimmed = trim(lines[li]);
        // 必须是注释行且包含 "sym flag"（大小写不敏感）
        if (trimmed.empty() || trimmed[0] != '*') continue;

        // 转为小写做匹配
        std::string lower = trimmed;
        for (size_t ci = 0; ci < lower.size(); ++ci)
            lower[ci] = (char)std::tolower((unsigned char)lower[ci]);

        if (lower.find("sym flag") == std::string::npos) continue;

        // 解析注释头列数：按 \t 分割，统计非空 token
        //   "* Sym flag : … \tUseCalcMoments\tUseCalcWaveMoments\tShear Strength"
        //   实际为 4 列，数据行也应为 4 个 token。
        //   Hold data 只有 3 列，数据行为 3 token，不会被误匹配。
        int headerCols = 0;
        {
            auto headerToks = tokenize(trimmed);
            // 跳过首 token 中的 "*" 标记部分，只数数据列
            // tokenize 按 \t 分割：首 token 为 "* Sym flag : …"，后续为纯列名
            headerCols = (int)headerToks.size();
        }

        // 向后扫描，匹配 token 数等于 headerCols 的数据行
        // 优先精确匹配 headerCols；若无则降级为 headerCols-1
        for (int pass = 0; pass <= 1; ++pass) {
            int targetCols = headerCols - pass;  // 4, then 3
            if (targetCols < 3) continue;

            for (size_t di = li + 1; di < lines.size(); ++di) {
                if (!isDataLine(lines[di])) continue;
                auto symToks = tokenize(lines[di]);
                if ((int)symToks.size() != targetCols) continue;
                if (symToks[0] != "0" && symToks[0] != "1" && symToks[0] != "2")
                    continue;

                int candidate = parseInt(filePath, "MAIN",
                    blockStartLine + 1 + (int)di, 1,
                    symToks[0], out.issues);
                if (candidate == 0 || candidate == 1 || candidate == 2) {
                    out.mainRec.symFlag = candidate;
                    goto symFlagFound;
                }
            }
        }
        symFlagFound:
        break;  // 找到 Sym flag 注释头后不再继续扫描
    }
}

// ---------------------------------------------------------------------------
// parsePanels：面板名称 + 数值列
// ---------------------------------------------------------------------------
void Ma2SectionParser::parsePanels(
    const std::string& filePath,
    const std::vector<std::string>& lines, ParsedSection& out,
    int blockStartLine)
{
    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        if (!isDataLine(line)) continue;
        int lineNum = blockStartLine + 1 + (int)li;
        auto toks = tokenize(line);
        if (toks.empty()) continue;

        Ma2PanelRec r;
        r.sourceLine = lineNum;
        r.raw = toks;
        r.name = toks[0];

        int idx = 1;
        auto nextStr = [&]() -> std::string {
            return (idx < (int)toks.size()) ? toks[idx++] : "";
        };
        r.bending  = nextStr();
        r.spanS    = nextStr();
        r.spanL    = nextStr();
        r.nnode    = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);
        r.nstigr   = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);
        r.panelNum = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);
        r.nstrake  = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);
        r.ntrans   = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);
        r.nspan    = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);
        r.ndeckL   = parseInt(filePath, "PANELS", lineNum, idx, nextStr(), out.issues);

        out.panels.push_back(r);
    }
}

// ---------------------------------------------------------------------------
// parseNodes：解析 Panel、Y、Z、AbsN、Inter、Ipan、Inod、ShCur、ShYT、ShZT、ShR、PCod、Knuc 等列。
// ---------------------------------------------------------------------------
void Ma2SectionParser::parseNodes(
    const std::string& filePath,
    const std::vector<std::string>& lines, ParsedSection& out,
    int blockStartLine)
{
    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        if (!isDataLine(line)) continue;
        int lineNum = blockStartLine + 1 + (int)li;
        auto toks = tokenize(line);

        if (toks.size() < 13) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "NODES block, line %d has only %d columns (at least 13 required); coordinates are mandatory, row skipped",
                     lineNum, (int)toks.size());
            out.issues.push_back(ParseIssue::error(
                filePath, "NODES", lineNum, 0, "", msg));
            continue;
        }

        Ma2NodeRec r;
        r.sourceLine = lineNum;
        r.raw = toks;
        // 列索引从 0 开始
        r.panel = parseInt(filePath, "NODES", lineNum, 1, toks[0], out.issues);
        r.y     = parseDouble(filePath, "NODES", lineNum, 2, toks[1], out.issues);
        r.z     = parseDouble(filePath, "NODES", lineNum, 3, toks[2], out.issues);
        r.absN  = parseInt(filePath, "NODES", lineNum, 4, toks[3], out.issues);
        r.inter = parseInt(filePath, "NODES", lineNum, 5, toks[4], out.issues);
        r.ipan  = parseInt(filePath, "NODES", lineNum, 6, toks[5], out.issues);
        r.inod  = parseInt(filePath, "NODES", lineNum, 7, toks[6], out.issues);
        r.shCur = parseInt(filePath, "NODES", lineNum, 8, toks[7], out.issues);
        r.shYT  = parseDouble(filePath, "NODES", lineNum, 9, toks[8], out.issues);
        r.shZT  = parseDouble(filePath, "NODES", lineNum, 10, toks[9], out.issues);
        r.shR   = parseDouble(filePath, "NODES", lineNum, 11, toks[10], out.issues);
        r.pCod  = parseInt(filePath, "NODES", lineNum, 12, toks[11], out.issues);
        r.knuc  = parseInt(filePath, "NODES", lineNum, 13, toks[12], out.issues);

        // 枚举验证: Inter ∈ {0,1,2,3} (0=首节点/引用节点，无需插值)
        {
            static const int LEGAL[] = {0, 1, 2, 3};
            static const std::set<int> S(LEGAL, LEGAL + 4);
            validateEnum(filePath, "NODES", lineNum, 5, toks[4],
                         r.inter, S, "Inter", out.issues);
        }
        // 枚举验证: ShCur ∈ {0,1,3,4}
        {
            static const int LEGAL[] = {0, 1, 3, 4};
            static const std::set<int> S(LEGAL, LEGAL + 4);
            validateEnum(filePath, "NODES", lineNum, 8, toks[7],
                         r.shCur, S, "ShCur", out.issues);
        }

        out.nodes.push_back(r);
    }
    out.nNodes = (int)out.nodes.size();
}

// ---------------------------------------------------------------------------
// parseStrakes：解析 Panel、Wid、Th、Cot、HLoc、HBr、Material（至少 7 列）。
// ---------------------------------------------------------------------------
void Ma2SectionParser::parseStrakes(
    const std::string& filePath,
    const std::vector<std::string>& lines, ParsedSection& out,
    int blockStartLine)
{
    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        if (!isDataLine(line)) continue;
        int lineNum = blockStartLine + 1 + (int)li;
        auto toks = tokenize(line);

        if (toks.size() < 7) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "STRAKES block, line %d has only %d columns (at least 7 required); strake width/thickness are mandatory, row skipped",
                     lineNum, (int)toks.size());
            out.issues.push_back(ParseIssue::error(
                filePath, "STRAKES", lineNum, 0, "", msg));
            continue;
        }

        Ma2StrakeRec r;
        r.sourceLine = lineNum;
        r.raw = toks;
        r.panel    = parseInt(filePath, "STRAKES", lineNum, 1, toks[0], out.issues);
        r.wid      = parseDouble(filePath, "STRAKES", lineNum, 2, toks[1], out.issues);
        r.th       = parseDouble(filePath, "STRAKES", lineNum, 3, toks[2], out.issues);
        r.cot      = parseInt(filePath, "STRAKES", lineNum, 4, toks[3], out.issues);
        r.hLoc     = parseDouble(filePath, "STRAKES", lineNum, 5, toks[4], out.issues);
        r.hBr      = parseDouble(filePath, "STRAKES", lineNum, 6, toks[5], out.issues);
        r.material = parseInt(filePath, "STRAKES", lineNum, 7, toks[6], out.issues);

        // 枚举验证: Cot ∈ {1,2,4}
        {
            static const int LEGAL[] = {1, 2, 4};
            static const std::set<int> S(LEGAL, LEGAL + 3);
            validateEnum(filePath, "STRAKES", lineNum, 4, toks[3],
                         r.cot, S, "Cot", out.issues);
        }
        // 范围验证: 厚度必须为正
        if (r.th <= 0.0) {
            char msg[128];
            snprintf(msg, sizeof(msg),
                     "STRAKES block, line %d, column 3: thickness %.3f <= 0; plate thickness must be positive",
                     lineNum, r.th);
            out.issues.push_back(ParseIssue::error(
                filePath, "STRAKES", lineNum, 3, toks[2], msg));
        }

        out.strakes.push_back(r);
    }
    out.nStrakes = (int)out.strakes.size();
}

// ---------------------------------------------------------------------------
// parseStiffLoc：解析 Panel、Ipan、Inod、Nstiff、Start、Cot、Spac、Dir、Side、Flange（至少 10 列）。
// ---------------------------------------------------------------------------
void Ma2SectionParser::parseStiffLoc(
    const std::string& filePath,
    const std::vector<std::string>& lines, ParsedSection& out,
    int blockStartLine)
{
    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        if (!isDataLine(line)) continue;
        int lineNum = blockStartLine + 1 + (int)li;
        auto toks = tokenize(line);

        if (toks.size() < 10) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "STIFF LOC block, line %d has only %d columns (at least 10 required); stiffener location is mandatory, row skipped",
                     lineNum, (int)toks.size());
            out.issues.push_back(ParseIssue::error(
                filePath, "STIFF LOC", lineNum, 0, "", msg));
            continue;
        }

        Ma2StiffLocRec r;
        r.sourceLine = lineNum;
        r.raw = toks;
        r.panel  = parseInt(filePath, "STIFF LOC", lineNum, 1, toks[0], out.issues);
        r.ipan   = parseInt(filePath, "STIFF LOC", lineNum, 2, toks[1], out.issues);
        r.inod   = parseInt(filePath, "STIFF LOC", lineNum, 3, toks[2], out.issues);
        r.nstiff = parseInt(filePath, "STIFF LOC", lineNum, 4, toks[3], out.issues);
        r.start  = parseDouble(filePath, "STIFF LOC", lineNum, 5, toks[4], out.issues);
        r.spac   = parseDouble(filePath, "STIFF LOC", lineNum, 7, toks[6], out.issues);
        r.dir    = parseInt(filePath, "STIFF LOC", lineNum, 8, toks[7], out.issues);
        r.side   = parseInt(filePath, "STIFF LOC", lineNum, 9, toks[8], out.issues);
        r.flange = parseInt(filePath, "STIFF LOC", lineNum, 10, toks[9], out.issues);

        // Cot: 整数枚举 (1=y, 2=z, 4=s)，先解析后验证
        r.cot = parseInt(filePath, "STIFF LOC", lineNum, 6, toks[5], out.issues);
        {
            static const int LEGAL_COT[] = {1, 2, 4};
            static const std::set<int> LEGAL_COT_SET(LEGAL_COT,
                LEGAL_COT + sizeof(LEGAL_COT)/sizeof(LEGAL_COT[0]));
            validateEnum(filePath, "STIFF LOC", lineNum, 6, toks[5],
                         r.cot, LEGAL_COT_SET, "Cot", out.issues);
        }
        // 枚举验证: Dir ∈ {0,1,2}
        {
            static const int LEGAL[] = {0, 1, 2};
            static const std::set<int> S(LEGAL, LEGAL + 3);
            validateEnum(filePath, "STIFF LOC", lineNum, 8, toks[7],
                         r.dir, S, "Dir", out.issues);
        }
        // 枚举验证: Side ∈ {1,2}
        {
            static const int LEGAL[] = {1, 2};
            static const std::set<int> S(LEGAL, LEGAL + 2);
            validateEnum(filePath, "STIFF LOC", lineNum, 9, toks[8],
                         r.side, S, "Side", out.issues);
        }
        // 枚举验证: Flange ∈ {-1, 1}
        {
            static const int LEGAL[] = {-1, 1};
            static const std::set<int> S(LEGAL, LEGAL + 2);
            validateEnum(filePath, "STIFF LOC", lineNum, 10, toks[9],
                         r.flange, S, "Flange", out.issues);
        }
        // 范围验证: Nstiff >= 0
        if (r.nstiff < 0) {
            char msg[128];
            snprintf(msg, sizeof(msg),
                     "STIFF LOC block, line %d, column 4: Nstiff=%d < 0; stiffener count cannot be negative",
                     lineNum, r.nstiff);
            out.issues.push_back(ParseIssue::error(
                filePath, "STIFF LOC", lineNum, 4, toks[3], msg));
        }

        out.stiffLoc.push_back(r);
    }
    out.nStiffLoc = (int)out.stiffLoc.size();
}

// ---------------------------------------------------------------------------
// parseStiffScant：解析 Ipan、Type、hweb、tweb、hflan、tflan、Mater、Igrp、Beff 等列。
//   前 8 列为必填，后续为可选列
// ---------------------------------------------------------------------------
void Ma2SectionParser::parseStiffScant(
    const std::string& filePath,
    const std::vector<std::string>& lines, ParsedSection& out,
    int blockStartLine)
{
    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        if (!isDataLine(line)) continue;
        int lineNum = blockStartLine + 1 + (int)li;
        auto toks = tokenize(line);

        if (toks.size() < 8) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "STIFF SCANT block, line %d has only %d columns (at least 8 required); profile dimensions are mandatory, row skipped",
                     lineNum, (int)toks.size());
            out.issues.push_back(ParseIssue::error(
                filePath, "STIFF SCANT", lineNum, 0, "", msg));
            continue;
        }

        Ma2StiffScantRec r;
        r.sourceLine = lineNum;
        r.raw = toks;
        r.ipan  = parseInt(filePath, "STIFF SCANT", lineNum, 1, toks[0], out.issues);
        r.type  = parseInt(filePath, "STIFF SCANT", lineNum, 2, toks[1], out.issues);
        // 枚举验证: Type ∈ {1,2,3,4,5}
        {
            static const int LEGAL[] = {1, 2, 3, 4, 5};
            static const std::set<int> S(LEGAL, LEGAL + 5);
            validateEnum(filePath, "STIFF SCANT", lineNum, 2, toks[1],
                         r.type, S, "Type", out.issues);
        }
        r.hweb  = parseDouble(filePath, "STIFF SCANT", lineNum, 3, toks[2], out.issues);
        r.tweb  = parseDouble(filePath, "STIFF SCANT", lineNum, 4, toks[3], out.issues);
        r.hflan = parseDouble(filePath, "STIFF SCANT", lineNum, 5, toks[4], out.issues);
        r.tflan = parseDouble(filePath, "STIFF SCANT", lineNum, 6, toks[5], out.issues);
        r.mater = parseInt(filePath, "STIFF SCANT", lineNum, 7, toks[6], out.issues);
        r.igrp  = parseInt(filePath, "STIFF SCANT", lineNum, 8, toks[7], out.issues);

        // 后续可选列
        if (toks.size() > 8)
            r.beff = parseDouble(filePath, "STIFF SCANT", lineNum, 9, toks[8], out.issues);
        else r.beff = -1.0;

        if (toks.size() > 9)
            r.spanR = parseDouble(filePath, "STIFF SCANT", lineNum, 10, toks[9], out.issues);
        else r.spanR = 0.0;

        if (toks.size() > 10)
            r.bracket = parseInt(filePath, "STIFF SCANT", lineNum, 11, toks[10], out.issues);
        else r.bracket = 0;

        if (toks.size() > 11)
            r.brLen = parseDouble(filePath, "STIFF SCANT", lineNum, 12, toks[11], out.issues);
        else r.brLen = 0.0;

        if (toks.size() > 12)
            r.brType = parseInt(filePath, "STIFF SCANT", lineNum, 13, toks[12], out.issues);
        else r.brType = 0;

        out.stiffScant.push_back(r);
    }
    out.nStiffScant = (int)out.stiffScant.size();
}

// ---------------------------------------------------------------------------
// parse：解析整个 SECTION 数据库
// ---------------------------------------------------------------------------
ParsedSection Ma2SectionParser::parse(
    const Ma2Database& db, const std::string& filePath)
{
    ParsedSection out;
    out.dbName    = db.name;
    out.dbType    = db.dbType;
    out.startLine = db.startLine;
    out.fileName  = filePath;
    out.nNodes = out.nStrakes = out.nStiffLoc = out.nStiffScant = 0;

    for (const auto& blk : db.blocks) {
        auto lines  = Ma2Reader::readBlockLines(filePath, blk);
        const std::string& nm = blk.name;
        int blockStartLine = blk.startLine;

        if (nm == "MAIN") {
            parseMain(filePath, lines, out, blockStartLine);
        } else if (nm == "PANELS") {
            parsePanels(filePath, lines, out, blockStartLine);
        } else if (nm == "NODES") {
            parseNodes(filePath, lines, out, blockStartLine);
        } else if (nm == "STRAKES") {
            parseStrakes(filePath, lines, out, blockStartLine);
        } else if (nm == "STIFF LOC") {
            parseStiffLoc(filePath, lines, out, blockStartLine);
        } else if (nm == "STIFF SCANT") {
            parseStiffScant(filePath, lines, out, blockStartLine);
        }
    }

    return out;
}
