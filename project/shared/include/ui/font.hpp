#pragma once
#include "assets/asset_directory.hpp"
#include "rendering/image.hpp"
#include <array>
#include <map>
#include <string_view>

namespace lifeline {
class FlashMovie;
class Font {
    AssetImage atlas_;
    std::map<unsigned,std::array<unsigned,2>> glyphs_;
public:
    explicit Font(const AssetDirectory&);
    static bool installed(const AssetDirectory&);
    unsigned add_to(FlashMovie&)const;
    AssetImage label(std::string_view text,unsigned width,unsigned height,
                     std::array<unsigned char,3> color={248,248,248})const;
    void draw(AssetImage&,unsigned code,float x,float y,float size,
              const std::array<unsigned,4>& color,const std::array<int,4>& clip)const;
};
}
