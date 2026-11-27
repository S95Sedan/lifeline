#pragma once
#include "assets/asset_directory.hpp"
#include <array>
#include <map>
#include <sstream>

namespace lifeline {
enum class CommandLanguage { english, japanese };
inline constexpr const char* japanese_command_index="speech/japanese/catalog.tsv";
inline constexpr const char* japanese_command_acoustics="speech/japanese/acoustics.bin";

class JapaneseCommandCatalog {
public:
    using BaseKey=std::array<std::string,3>;
    struct Pair {std::string model,vocabulary;};
private:
    std::map<BaseKey,Pair> pairs_;
public:
    static bool installed(const AssetDirectory& assets){
        return assets.file_exists(japanese_command_index)&&assets.file_exists(japanese_command_acoustics);
    }
    explicit JapaneseCommandCatalog(const AssetDirectory& assets){
        if(!installed(assets))return;
        const auto source=assets.read(japanese_command_index);
        if(source.size()>512*1024)throw std::runtime_error("Japanese command catalog is too large");
        std::istringstream input(std::string(source.begin(),source.end()));
        std::string row;
        if(!std::getline(input,row)||row!="LIFELINE_JAPANESE_COMMANDS\t1")
            throw std::runtime_error("Unsupported Japanese command catalog");
        while(std::getline(input,row)){
            BaseKey key;
            Pair pair;
            std::istringstream fields(row);
            for(auto* field:{&key[0],&key[1],&key[2],&pair.model,&pair.vocabulary})
                if(!std::getline(fields,*field,'\t')||!field->starts_with("speech/"))
                    throw std::runtime_error("Invalid Japanese command asset reference");
            if(!fields.eof()||!pairs_.emplace(std::move(key),std::move(pair)).second)
                throw std::runtime_error("Duplicate or invalid Japanese command context");
        }
    }
    const Pair* find(const BaseKey& key) const {
        const auto found=pairs_.find(key);
        return found==pairs_.end()?nullptr:&found->second;
    }
    const auto& pairs()const{return pairs_;}
};
}
