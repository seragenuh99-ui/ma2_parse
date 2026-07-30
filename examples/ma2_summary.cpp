#include "Ma2Database.h"
#include "Ma2Reader.h"
#include "Ma2SectionParser.h"
#include "Ma2Validator.h"
#include "SectionGeometryBuilder.h"
#include "ShellBuildPlanBuilder.h"

#include <exception>
#include <iostream>
#include <string>

namespace {

void printSectionSummary(const Ma2Database& db, const std::string& filePath)
{
    ParsedSection section = Ma2SectionParser::parse(db, filePath);
    SectionValidation validation = Ma2Validator::validate(section, filePath);
    SectionGeometry geometry = SectionGeometryBuilder::build(section);

    ShellBuildPlanBuilder::Config config;
    config.xStartMM = 0.0;
    config.extrudeLenMM = 10000.0;
    config.copyNumbers = 4;
    config.chordTolMM = ShellBuildPlanBuilder::DEFAULT_CHORD_TOL_MM;

    ShellBuildPlan plan = ShellBuildPlanBuilder::build(
        geometry, config, section.strakes);

    std::cout << "SECTION: " << section.dbName << "\n";
    std::cout << "  validation: " << validation.overall << "\n";
    std::cout << "  panels: " << section.panels.size() << "\n";
    std::cout << "  nodes: " << section.nodes.size() << "\n";
    std::cout << "  strakes: " << section.strakes.size() << "\n";
    std::cout << "  stiffener locations: " << section.stiffLoc.size() << "\n";
    std::cout << "  stiffener scantlings: " << section.stiffScant.size() << "\n";
    std::cout << "  geometry edges: " << geometry.edges.size() << "\n";
    std::cout << "  build nodes: " << plan.totalNodes() << "\n";
    std::cout << "  build segments: " << plan.totalSegments() << "\n";
    std::cout << "  expected quads: " << plan.expectedQuads() << "\n\n";
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "Usage: ma2_summary <path-to-ma2>\n";
        return 2;
    }

    const std::string filePath = argv[1];

    try {
        Ma2RawFile raw = Ma2Reader::scan(filePath);
        std::vector<Ma2Database> databases =
            DatabaseClassifier::buildFromRawFile(raw, filePath);

        std::cout << "File: " << filePath << "\n";
        std::cout << "Blocks: " << raw.blocks.size() << "\n";
        std::cout << "Databases: " << databases.size() << "\n\n";

        for (const Ma2Database& db : databases) {
            if (db.dbType == "SECTION") {
                printSectionSummary(db, filePath);
            } else {
                std::cout << db.dbType << ": " << db.name << "\n\n";
            }
        }
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
