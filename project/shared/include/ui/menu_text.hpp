#pragma once
#include <string>
#include <string_view>

namespace lifeline {
struct FlashFont;
class FlashMovie;
class Font;
// Returns an empty string when the English text has no authored translation.
std::string japanese_menu_text(std::string_view english);
std::string wide_menu_text(std::string_view ascii);
std::string wrap_japanese_menu_text(std::string_view text,float width,float size,unsigned lines);
float menu_text_extent(std::string_view text,const FlashFont& font);
unsigned wide_menu_code(unsigned ascii);
std::string japanese_menu_content(std::string_view source);
void prepare_japanese_menu(FlashMovie&,const Font&);
bool has_japanese_menu(std::string_view movie);
}
