#pragma once
#include "assets/flash.hpp"
#include "ui/text_language.hpp"
#include <array>
#include <functional>

namespace lifeline {
// Target-label portion of service 809A. CF playback remains owned by the HUD.
class CombatTargets {
public:
    using Labels=std::array<std::optional<std::string>,9>;
    using Source=std::function<Labels()>;
    using Translation=std::function<Labels(const Labels&)>;
    struct Marker {std::array<float,3> position{};int enemy=-1;};
    struct Group {
        Source source;
        Translation translate;
        bool japanese=false;
        std::array<int,8> states{};
        Marker marker{};
        int health=0;
    };
private:
    std::array<Group,3> groups_;
    std::array<std::array<std::string,9>,2> displayed_{};
    TextLanguage language_=TextLanguage::english;
    int enemy_=-1,part_=-1;
    std::array<Marker,3> numbers_{};
    Marker selected_{};
    float health_=1,displayed_health_=1;
public:
    void reset();
    void text_language(TextLanguage language){language_=language;}
    void install(unsigned enemy,Source,Translation={},bool japanese=false);
    void install(unsigned enemy,Labels);
    void states(unsigned enemy,std::array<int,8>);
    void select(int enemy,int part);
    void refresh(unsigned enemy);
    // Message 32772: position, reserved, HP, reserved, eight part states.
    void update(int enemy,const std::array<float,14>&);
    float draw_health();
    void apply_health(FlashPlayer&)const;
    const auto& markers()const{return numbers_;}
    const auto& selected_marker()const{return selected_;}
    float health()const{return health_;}
    void apply(FlashPlayer&,FlashTextAlignment alignment=FlashTextAlignment::left,
               std::optional<unsigned> japanese_font={})const;
    std::array<float,2> selection_position()const;
    const auto& displayed()const{return displayed_[language_==TextLanguage::japanese];}
    const auto& groups()const{return groups_;}
    int enemy()const{return enemy_;}
    int part()const{return part_;}
};
}
