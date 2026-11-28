#pragma once
#include "assets/asset_directory.hpp"
#include "assets/installed_paths.hpp"
#include "media/voice_language.hpp"

namespace lifeline {
inline std::string movie_source_name(const AssetDirectory& assets,std::string_view name,VoiceLanguage language){
    if(language==VoiceLanguage::japanese){
        auto regional="japanese/"+std::string(name);
        if(assets.file_exists(installed::movie(regional,".mp4"))&&
           assets.file_exists(installed::movie(regional,".txt")))
            return regional;
    }
    return std::string(name);
}
}
