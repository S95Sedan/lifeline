#pragma once
#include "assets/asset_directory.hpp"
#include "assets/installed_paths.hpp"
#include "media/voice_language.hpp"

namespace lifeline {
inline std::string movie_source_name(const AssetDirectory& assets,std::string_view name,VoiceLanguage language){
    if(language==VoiceLanguage::japanese&&name=="ts00"&&
       assets.file_exists(installed::movie("japanese/ts00",".mp4"))&&
       assets.file_exists(installed::movie("japanese/ts00",".txt")))
        return "japanese/ts00";
    return std::string(name);
}
}
