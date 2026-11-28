#pragma once
#include "assets/asset_directory.hpp"
#include <charconv>
#include <map>
#include <sstream>
#include <tuple>

namespace lifeline {
enum class VoiceLanguage { english, japanese };
inline constexpr const char* japanese_voice_catalog="media/audio/voices/japanese.tsv";
inline constexpr const char* japanese_voice_call_catalog="media/audio/voices/japanese-calls.tsv";
inline constexpr const char* japanese_voice_branches="media/audio/voices/japanese-branches.tsv";
using VoiceCallKey=std::tuple<std::string,std::uint32_t,std::string>;
using RegionalVoiceCallKey=std::tuple<std::string,std::uint32_t,std::string,std::string,unsigned>;
struct VoiceCallPaths {
    std::map<VoiceCallKey,std::string> japanese;
    std::map<RegionalVoiceCallKey,std::string> english;
};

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

inline VoiceCallPaths regional_voice_call_paths(const AssetDirectory& assets){
    if(!assets.file_exists(japanese_voice_call_catalog))return {};
    const auto bytes=assets.read(japanese_voice_call_catalog);
    std::istringstream input(std::string(bytes.begin(),bytes.end()));
    std::string line;
    if(!std::getline(input,line)||line!="LIFELINE_JAPANESE_VOICE_CALLS\t1")
        throw std::runtime_error("Unsupported Japanese voice call catalog");
    VoiceCallPaths paths;
    const auto number=[](const std::string& offset){
        std::uint32_t value=0;
        const auto parsed=std::from_chars(offset.data(),offset.data()+offset.size(),value);
        if(parsed.ec!=std::errc{}||parsed.ptr!=offset.data()+offset.size())
            throw std::runtime_error("Invalid regional voice call number");
        return value;
    };
    while(std::getline(input,line)){
        std::istringstream row(line);
        std::string program,offset,base,alternate;
        if(!std::getline(row,program,'\t')||!std::getline(row,offset,'\t')||
           !std::getline(row,base,'\t')||!std::getline(row,alternate,'\t'))
            throw std::runtime_error("Invalid Japanese voice call row");
        const auto voice_path=[](const auto& path){return path.starts_with("media/audio/voices/")&&path.ends_with(".wav");};
        const auto address=number(offset);
        if(address%4||!program.ends_with(".cb")||!voice_path(base)||!voice_path(alternate)||
           !paths.japanese.emplace(VoiceCallKey{program,address,base},alternate).second)
            throw std::runtime_error("Invalid or duplicate Japanese voice call");
        // Older installed catalogs record only the North American address.
        if(!row.eof()){
            std::string reverse,archive,member,cue;
            if(!std::getline(row,reverse,'\t')||!std::getline(row,archive,'\t')||
               !std::getline(row,member,'\t')||!std::getline(row,cue,'\t')||!row.eof())
                throw std::runtime_error("Invalid English voice call row");
            const auto position=number(reverse),id=number(cue);
            if(position%4||id>65535||!archive.starts_with("teru/v/")||!member.ends_with(".sv")||
               !paths.english.emplace(RegionalVoiceCallKey{program,position,archive,member,id},base).second)
                throw std::runtime_error("Invalid or duplicate English voice call");
        }
    }
    return paths;
}

inline std::map<std::string,std::map<std::uint32_t,std::uint32_t>> japanese_voice_continuations(const AssetDirectory& assets){
    if(!assets.file_exists(japanese_voice_branches))return {};
    const auto bytes=assets.read(japanese_voice_branches);
    std::istringstream input(std::string(bytes.begin(),bytes.end()));
    std::string line;
    if(!std::getline(input,line)||line!="LIFELINE_JAPANESE_VOICE_BRANCHES\t1")
        throw std::runtime_error("Unsupported Japanese voice branch catalog");
    std::map<std::string,std::map<std::uint32_t,std::uint32_t>> programs;
    const auto address=[](const std::string& text){
        std::uint32_t value=0;
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
        if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||value%4)
            throw std::runtime_error("Invalid Japanese voice branch address");
        return value/4;
    };
    while(std::getline(input,line)){
        std::istringstream row(line);
        std::string program,from,to;
        if(!std::getline(row,program,'\t')||!std::getline(row,from,'\t')||!std::getline(row,to,'\t')||!row.eof()||!program.ends_with(".cb"))
            throw std::runtime_error("Invalid Japanese voice branch row");
        const auto start=address(from),continuation=address(to);
        if(start>=continuation||!programs[program].emplace(start,continuation).second)
            throw std::runtime_error("Invalid or duplicate Japanese voice branch");
    }
    return programs;
}
}
