#include "ui/title_layout.hpp"
#include <string_view>

namespace lifeline {
namespace {
std::string_view japanese_label(TitleLabel label){
    // The authored CF character map uses Shift-JIS codes.
    constexpr std::string_view labels[]{
        "\x83\x7b\x83\x5e\x83\x93\x82\xf0\x89\x9f\x82\xb5\x82\xc4\x82\xad\x82\xbe\x82\xb3\x82\xa2", // ボタンを押してください
        "\x82\xcd\x82\xb6\x82\xdf\x82\xa9\x82\xe7", // はじめから
        "\x91\xb1\x82\xab\x82\xa9\x82\xe7", // 続きから
        "\x83\x49\x83\x76\x83\x56\x83\x87\x83\x93", // オプション
        "\x83\x7b\x81\x5b\x83\x69\x83\x58", // ボーナス
        "\x83\x51\x81\x5b\x83\x80\x8f\x49\x97\xb9", // ゲーム終了
        "\x8f\x49\x97\xb9\x82\xb5\x82\xdc\x82\xb7\x82\xa9", // 終了しますか
        "\x82\xcd\x82\xa2", // はい
        "\x82\xa2\x82\xa2\x82\xa6", // いいえ
    };
    return labels[unsigned(label)];
}
}

AssetImage japanese_title_text(const Font& font,TitleLabel label,unsigned width,unsigned height){
    return font.label(japanese_label(label),width,height);
}

void prepare_japanese_title_art(FlashMovie& title,const AssetDirectory& assets){
    if(!Font::installed(assets))return;
    const Font font(assets);
    const auto add=[&](unsigned id,TitleLabel label){
        const auto& original=title.textures.at(id);
        const auto next=title.textures.rbegin()->first+1;
        title.textures.emplace(next,japanese_title_text(font,label,original.width,original.height));
        title.japanese_title_art.emplace(id,next);
    };
    add(14,TitleLabel::start);
    add(20,TitleLabel::new_game);
    add(22,TitleLabel::load_game);
    add(24,TitleLabel::options);
    add(26,TitleLabel::bonus);
    if(title.title_exit_label)add(*title.title_exit_label,TitleLabel::quit);
}
}
