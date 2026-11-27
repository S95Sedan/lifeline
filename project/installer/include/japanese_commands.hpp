#pragma once
#include "disc.hpp"

namespace lifeline::setup {
using InstalledFiles = std::map<std::string, Json>;
inline constexpr auto command_catalog = "speech/japanese/catalog.tsv";
inline constexpr auto command_acoustics = "speech/japanese/acoustics.bin";
inline constexpr auto command_catalog_header = "LIFELINE_JAPANESE_COMMANDS\t1";
using SaveCommandAsset = std::function<void(Json, const Bytes &)>;
bool japanese_command_asset(const Json &record);
void install_japanese_commands(Disc &disc, const fs::path &data, const InstalledFiles &base,
                               const SaveCommandAsset &save, const Report &report);
std::size_t verify_japanese_commands(const fs::path &data, const InstalledFiles &files);
}
