#pragma once
#include <array>
#include <charconv>
#include <compare>
#include <istream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lifeline {
inline constexpr auto dialogue_map_path="media/audio/voices/regional-map.tsv";
inline constexpr auto dialogue_map_header="LIFELINE_REGIONAL_DIALOGUE\t1";

struct DialogueCue {
    std::string archive,bank;
    unsigned id=0;
    auto operator<=>(const DialogueCue&)const=default;
};
struct DialogueSite {
    std::string program;
    unsigned address=0;
    DialogueCue cue;
    auto operator<=>(const DialogueSite&)const=default;
};

// A present record with an empty path is an authored request with no sample.
// An absent record is an unresolved correspondence.
class DialogueMap {
    std::array<std::map<DialogueCue,std::string>,2> banks_;
    std::array<std::map<DialogueSite,std::string>,2> calls_;
public:
    struct Endpoint {
        DialogueSite site;
        std::string path;
    };
    DialogueMap()=default;
    explicit DialogueMap(std::istream& input){
        read(input,[this](const auto& pair){
            for(unsigned edition=0;edition<2;++edition){
                const auto& source=pair[edition].site;
                const auto& target=pair[1-edition].path;
                const bool inserted=source.program.empty()
                    ?banks_[edition].emplace(source.cue,target).second
                    :calls_[edition].emplace(source,target).second;
                if(!inserted)throw std::runtime_error("Duplicate regional dialogue source");
            }
        });
    }
    template<class Row>
    static void read(std::istream& input,const Row& row){
        const auto number=[](std::string_view value){
            unsigned result=0;
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size())
                throw std::runtime_error("Invalid regional dialogue number");
            return result;
        };
        std::string line;
        if(!std::getline(input,line)||line!=dialogue_map_header)
            throw std::runtime_error("Invalid regional dialogue index header");
        while(std::getline(input,line)){
            std::array<std::string_view,12> fields;
            std::string_view rest=line;
            for(unsigned i=0;i<fields.size();++i){
                const auto tab=rest.find('\t');
                if((tab==std::string_view::npos)!=(i+1==fields.size())||rest.empty())
                    throw std::runtime_error("Invalid regional dialogue row");
                fields[i]=rest.substr(0,tab);
                if(fields[i].empty())throw std::runtime_error("Empty regional dialogue field");
                if(tab!=std::string_view::npos)rest.remove_prefix(tab+1);
            }
            std::array<Endpoint,2> pair;
            for(unsigned edition=0;edition<2;++edition){
                const auto i=edition*6;
                const bool bank=fields[i]=="-";
                auto& [site,path]=pair[edition];
                site.address=number(fields[i+1]);
                site.cue={std::string(fields[i+2]),std::string(fields[i+3]),number(fields[i+4])};
                if(site.cue.id>65535||!fields[i+2].starts_with("teru/v/")||
                   !fields[i+2].ends_with(".a")||!fields[i+3].ends_with(".sv")||
                   (bank?site.address!=0:!fields[i].ends_with(".cb")||site.address%4!=0)||
                   (fields[i+5]!="-"&&(!fields[i+5].starts_with("media/audio/voices/")||!fields[i+5].ends_with(".wav"))))
                    throw std::runtime_error("Invalid regional dialogue endpoint");
                if(!bank)site.program=fields[i];
                if(fields[i+5]!="-")path=fields[i+5];
            }
            if(pair[0].site.program.empty()!=pair[1].site.program.empty()||
               (pair[0].path.empty()&&pair[1].path.empty()))
                throw std::runtime_error("Invalid regional dialogue pairing");
            row(pair);
        }
        if(!input.eof())throw std::runtime_error("Cannot read regional dialogue index");
    }
    const std::string* alternate(bool source_japanese,const DialogueSite& site)const{
        if(!site.program.empty()){
            const auto call=calls_[source_japanese].find(site);
            if(call!=calls_[source_japanese].end())return &call->second;
        }
        const auto bank=banks_[source_japanese].find(site.cue);
        return bank==banks_[source_japanese].end()?nullptr:&bank->second;
    }
};
}
