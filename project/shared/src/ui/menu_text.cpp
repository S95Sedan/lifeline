#include "ui/menu_text.hpp"
#include "assets/flash.hpp"
#include "ui/font.hpp"
#include "menu_translations.hpp"
#include <SDL3/SDL_stdinc.h>
#include <cstring>

namespace lifeline {
namespace {
std::string_view lookup(std::string_view text){
    for(const auto& [english,japanese]:menu_translations::entries)
        if(english==text)return japanese;
    return {};
}
bool lead(unsigned c){return (c>=0x81&&c<=0x9f)||(c>=0xe0&&c<=0xfc);}
}

unsigned wide_menu_code(unsigned ascii){
    return ascii>=33&&ascii<127?menu_translations::fullwidth[ascii-33]:0x8148;
}
std::string wide_menu_text(std::string_view ascii){
    std::string result;
    auto* input=ascii.data();
    auto remaining=ascii.size();
    while(remaining){
        const auto character=SDL_StepUTF8(&input,&remaining);
        if(!character)break;
        if(character<=32){result+=character=='\n'?'\n':' ';continue;}
        const auto code=wide_menu_code(character);
        result+=char(code>>8);
        result+=char(code);
    }
    return result;
}
std::string japanese_menu_content(std::string_view source){
    // Retain authored size and color directives at the start of a menu label.
    std::size_t begin=0;
    while(begin<source.size()){
        if(source[begin]==' '||source[begin]=='\n'){++begin;continue;}
        if(source.substr(begin).starts_with("@ph")||source.substr(begin).starts_with("@pv")){begin+=5;continue;}
        if(source.substr(begin).starts_with("@c")){begin+=10;continue;}
        break;
    }
    if(begin>=source.size())return {};
    const auto label=source.substr(begin,source.find_last_not_of(" \n\r")+1-begin);
    if(auto translated=japanese_menu_text(label);!translated.empty())
        return std::string(source.substr(0,begin))+translated;
    for(const auto prefix:{"DATA ","The number of chips "})
        if(label.starts_with(prefix)){
            auto translated=japanese_menu_text(std::string_view(prefix).substr(0,std::strlen(prefix)-1));
            return std::string(source.substr(0,begin))+translated+' '+std::string(label.substr(std::strlen(prefix)));
        }
    for(const auto prefix:{"Checking memory card","Loading data.","Saving data.","No save data present",
                           "The BONUS mode cannot be played without","Save failed!","Load failed!",
                           "Filename already exists"})
        if(label.starts_with(prefix))return std::string(source.substr(0,begin))+japanese_menu_text(prefix);
    if(label.ends_with("PTS")||label.ends_with("LOSE")){
        auto translated=std::string(source);
        if(const auto points=translated.rfind("PTS");points!=std::string::npos)translated.replace(points,3,japanese_menu_text("PTS"));
        if(const auto win=translated.rfind("WIN");win!=std::string::npos)translated.replace(win,3,japanese_menu_text("WIN"));
        if(const auto lose=translated.rfind("LOSE");lose!=std::string::npos)translated.replace(lose,4,japanese_menu_text("LOSE"));
        return translated;
    }
    return {};
}

bool has_japanese_menu(std::string_view name){
    constexpr std::string_view movies[]{"loadtitle.cf","savetitle.cf","systemwindow.cf","inputinfo.cf",
        "fileselecter.cf","bg00.cf","sel00.cf"};
    return std::find(std::begin(movies),std::end(movies),name)!=std::end(movies);
}
void prepare_japanese_menu(FlashMovie& movie,const Font& font){
    movie.japanese_menu_font=font.add_to(movie);
    constexpr std::array<unsigned char,3> teal{8,230,207};
    const auto label=[&](unsigned id,const char* text){
        const auto found=movie.textures.find(id);
        if(found==movie.textures.end())return;
        const auto next=movie.textures.rbegin()->first+1;
        movie.textures.emplace(next,font.label(japanese_menu_text(text),found->second.width,found->second.height,teal));
        movie.japanese_menu_art.emplace(id,next);
    };
    if(movie.name=="loadtitle.cf")label(4,"LOAD");
    else if(movie.name=="savetitle.cf")label(4,"SAVE");
    else if(movie.name=="systemwindow.cf"){
        label(5,"SYSTEM MESSAGE");
        label(20,"YES");
        label(24,"NO");
        if(const auto found=movie.textures.find(12);found!=movie.textures.end()&&found->second.width==216&&found->second.height==96){
            auto panel=found->second;
            const auto caption=font.label(japanese_menu_text("Select"),112,14,teal);
            for(unsigned y=0;y<caption.height;++y)for(unsigned x=0;x<caption.width;++x){
                auto* pixel=panel.rgba.data()+(std::size_t(y+2)*panel.width+x+2)*4;
                const auto* glyph=caption.rgba.data()+(std::size_t(y)*caption.width+x)*4;
                const auto* background=found->second.rgba.data()+(std::size_t(y+2)*panel.width+112)*4;
                std::copy_n(glyph[3]?glyph:background,4,pixel);
            }
            const auto next=movie.textures.rbegin()->first+1;
            movie.textures.emplace(next,std::move(panel));
            movie.japanese_menu_art.emplace(12,next);
        }
    }else if(movie.name=="fileselecter.cf")label(11,"DATA FILES");
    else if(movie.name=="bg00.cf"){
        label(1,"BONUS");
        label(12,"START BONUS");
        label(14,"BACK TO TITLE");
    }else if(movie.name=="item_cs.cf"){
        label(7,"ITEMS"); label(9,"ITEM B"); label(11,"ITEM A");
        label(15,"BATTLE ITEMS & ETC"); label(20,"SCENARIO ITEMS");
    }else if(movie.name=="kw_sel.cf"){
        label(1,"BATT"); label(8,"KEYWORDS"); label(10,"SPEC"); label(12,"SCEN"); label(14,"NORM");
        label(19,"NORMAL WORD"); label(23,"SCENARIO WORD"); label(27,"SPECIAL WORD"); label(31,"BATTLE WORD");
    }else if(movie.name=="cp01.cf"){
        label(16,"CONTROL TYPE"); label(22,"On"); label(24,"Off");
    }else if(movie.name=="cp02.cf"){
        label(16,"CONTROL TYPE"); label(22,"OPEN"); label(24,"CLOSE");
    }else if(movie.name=="cp03.cf"){
        label(12,"CONTROL TYPE"); label(80,"DELETE");
    }else if(movie.name=="cp05.cf"){
        label(10,"CONTROL TYPE"); label(20,"VOLUME"); label(26,"ENTER");
    }
}

std::string japanese_menu_text(std::string_view text){
    if(const auto translated=lookup(text);!translated.empty())return std::string(translated);
    if(text.starts_with("< ")&&text.ends_with(" >")){
        const auto translated=lookup(text.substr(2,text.size()-4));
        if(!translated.empty())return wide_menu_text("< ")+std::string(translated)+wide_menu_text(" >");
    }
    if(text.find(" cues have Japanese audio.")!=std::string_view::npos)
        return std::string(lookup("Voice language help"));
    if(const auto colon=text.find(':');colon!=std::string_view::npos)
        for(auto prefix:{"Preview unavailable","Microphone unavailable","Audio device unavailable"})
            if(text.substr(0,colon)==prefix)return std::string(lookup(prefix));
    return {};
}

float menu_text_extent(std::string_view text,const FlashFont& font){
    float width=0,largest=0;
    for(std::size_t i=0;i<text.size();++i){
        unsigned code=static_cast<unsigned char>(text[i]);
        if(code=='\n'){largest=std::max(largest,width);width=0;continue;}
        if(code==' '){width+=.25f;continue;}
        if(lead(code)&&i+1<text.size())code=(code<<8)|static_cast<unsigned char>(text[++i]);
        else if(font.wide_ascii&&code<128)code=wide_menu_code(code);
        if(const auto glyph=std::find(font.characters.begin(),font.characters.end(),code);glyph!=font.characters.end())
            width+=font.advances[glyph-font.characters.begin()];
    }
    return std::max(largest,width);
}

std::string wrap_japanese_menu_text(std::string_view text,float width,float size,unsigned lines){
    const auto limit=std::max(1u,unsigned(width/size)-1);
    std::string result;
    unsigned line=1,columns=0;
    std::size_t last=0;
    for(std::size_t i=0;i<text.size();){
        const auto c=static_cast<unsigned char>(text[i]);
        if(c=='\n'||columns==limit){
            if(line==lines){
                if(columns==limit)result.resize(last);
                result+="\x81\x63"; // Ellipsis.
                break;
            }
            result+='\n';
            ++line;
            columns=0;
            if(c=='\n'){++i;continue;}
        }
        last=result.size();
        const auto bytes=lead(c)&&i+1<text.size()?2u:1u;
        result+=text.substr(i,bytes);
        i+=bytes;
        ++columns;
    }
    return result;
}
}
