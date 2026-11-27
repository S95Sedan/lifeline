#pragma once
#include "disc.hpp"

namespace lifeline::setup {
void convert_movie(const fs::path &iso, const fs::path &output, const std::string &name,
                   const std::string &archive, const std::string &member,
                   DiscRegion region = DiscRegion::north_america);
}
