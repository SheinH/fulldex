#pragma once
// Read complete text settings before a helper rewrites any part of the file.
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace ConfigLines
{
// Per-game settings inherit matching lines. The achievements account always
// belongs to the global settings file.
inline void WriteOverrides(std::ostream& out, const std::string& game, const std::string& global)
{
    std::istringstream defaults(global), values(game);
    std::unordered_set<std::string> inherited;
    std::string line;
    while (std::getline(defaults, line)) inherited.insert(line);
    while (std::getline(values, line))
    {
        if (!line.compare(0, 3, "ra=") || !line.compare(0, 8, "ra_user=") || !line.compare(0, 9, "ra_token=")) continue;
        if (!inherited.count(line)) out << line << '\n';
    }
}

template <class Visit>
inline bool ForEach(const std::string& path, Visit visit)
{
    const auto file = std::filesystem::u8path(path);
    std::ifstream input(file, std::ios::binary);
    if (!input.is_open())
    {
        std::error_code ec;
        const bool present = std::filesystem::exists(file, ec);
        if (ec || present) return false;
        return true; // (A genuinely missing settings file can be created.)
    }
    // (macOS can open a directory as a stream and report EOF without a read error.)
    std::error_code ec;
    if (std::filesystem::is_directory(file, ec) || ec) return false;
    std::string line;
    while (std::getline(input, line))
    {
        if (line.find('\0') != std::string::npos) return false;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        visit(line);
    }
    const bool read = input.eof() && !input.bad();
    input.clear(); // (Clean EOF sets failbit too; check close separately.)
    input.close();
    return read && !input.fail();
}
inline bool Read(const std::string& path, std::vector<std::string>& lines)
{
    std::vector<std::string> complete;
    if (!ForEach(path, [&](const std::string& line) { complete.push_back(line); })) return false;
    lines.swap(complete);
    return true;
}
}
