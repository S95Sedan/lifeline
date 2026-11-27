#pragma once
#include "assets/asset_directory.hpp"
#include <map>
#include <sstream>

namespace lifeline {
enum class VoiceLanguage { english, japanese };
inline constexpr const char* japanese_voice_catalog="media/audio/voices/japanese.tsv";

// Keys are the installed paths of the North American cues selected by scripts.
// Values may share one file, including a file owned by the base installation.
inline std::map<std::string,std::string> japanese_voice_paths(const AssetDirectory& assets){
    if(!assets.file_exists(japanese_voice_catalog))return {};
    const auto bytes=assets.read(japanese_voice_catalog);
    std::istringstream input(std::string(bytes.begin(),bytes.end()));
    std::string line;
    if(!std::getline(input,line)||line!="LIFELINE_JAPANESE_VOICES\t1")
        throw std::runtime_error("Unsupported Japanese voice catalog");
    std::map<std::string,std::string> paths;
    while(std::getline(input,line)){
        const auto tab=line.find('\t');
        if(tab==std::string::npos||line.find('\t',tab+1)!=std::string::npos)
            throw std::runtime_error("Invalid Japanese voice catalog row");
        auto base=line.substr(0,tab),alternate=line.substr(tab+1);
        const auto voice_path=[](const auto& path){return path.starts_with("media/audio/voices/")&&path.ends_with(".wav");};
        if(!voice_path(base)||!voice_path(alternate)||!paths.emplace(base,alternate).second)
            throw std::runtime_error("Invalid or duplicate Japanese voice entry");
    }
    return paths;
}
}
