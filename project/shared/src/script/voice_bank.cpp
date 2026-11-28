#include "script/voice_bank.hpp"
#include <charconv>
#include <cmath>
#include <bit>
#include <algorithm>

namespace lifeline::script {
VoiceBank::VoiceBank(Resources& resources,bool silent):resources_(resources),silent_(silent){
    const auto& assets=resources.asset_directory();
    if(assets.file_exists(dialogue_map_path)){
        const auto bytes=assets.read(dialogue_map_path);
        std::istringstream input(std::string(bytes.begin(),bytes.end()));
        dialogue_map_=DialogueMap(input);
    }else{
        japanese_=japanese_voice_paths(assets);
        regional_calls_=regional_voice_call_paths(assets);
    }
}
bool VoiceBank::select_face(std::span<const std::uint8_t> wav){
    const auto word=[&](std::size_t p){if(p+4>wav.size())throw std::runtime_error("Truncated voice facial track");return unsigned(wav[p])|unsigned(wav[p+1])<<8|unsigned(wav[p+2])<<16|unsigned(wav[p+3])<<24;};
    for(std::size_t p=12;p+8<=wav.size();){
        const auto tag=word(p),size=word(p+4);p+=8;
        if(size>wav.size()-p)throw std::runtime_error("Truncated installed voice chunk");
        if(tag==0x6361666c){ // lfac: installed pose pairs, durations and weights.
            if(size<12 || word(p)!=1)throw std::runtime_error("Invalid voice facial version");
            const auto count=word(p+4),blend=word(p+8);
            if(count<2 || count>65536 || !blend || size!=12+count*16)throw std::runtime_error("Invalid voice facial extent");
            std::vector<FaceKey> keys;keys.reserve(count);
            for(unsigned i=0;i<count;++i){const auto q=p+12+i*16;FaceKey k{word(q),word(q+4),word(q+8),std::bit_cast<float>(word(q+12))};
                if(!k.ticks || !std::isfinite(k.weight))throw std::runtime_error("Invalid voice facial key");keys.push_back(k);}
            face_keys_=std::move(keys);face_blend_=blend;face_key_=face_tick_=0;face_end_=face_keys_[0].ticks;face_.reset();return true;
        }p+=size+(size&1);
    }
    // A cue without metadata does not replace service 8009's current track.
    return false;
}
void VoiceBank::advance_face(){
    if(face_keys_.empty())return;
    while(face_tick_>=face_end_ && face_key_+2<face_keys_.size()){
        ++face_key_;face_end_+=face_keys_[face_key_].ticks;
    }
    const auto& a=face_keys_[face_key_];const auto& b=face_keys_[face_key_+1];
    FacialExpression result;result.poses={a.base,a.pose,b.base,b.pose};
    result.first_weight=a.weight;result.second_weight=b.weight;
    if(face_tick_>=face_end_){
        // A consumed-audio tick can skip the entire final pair, including on
        // the first sample. Materialize it before holding the terminal pose.
        result.mix_weight=1;face_=result;return;
    }
    // 1ccd7c divides elapsed ticks by the shorter blend/key duration;
    // 1ccd80 is SQRT.S (0x460c0004), then the result is capped at one.
    result.mix_weight=std::min(1.f,std::sqrt(float(a.ticks-(face_end_-face_tick_))/float(std::min(face_blend_,a.ticks))));
    face_=result;++face_tick_;
}
void VoiceBank::pause(bool paused){for(auto& channel:channels_)if(channel.stream){const bool ok=paused?SDL_PauseAudioStreamDevice(channel.stream.get()):SDL_ResumeAudioStreamDevice(channel.stream.get());if(!ok)throw std::runtime_error(SDL_GetError());}}
bool VoiceBank::playing(const Playback& channel)const{
    if(!channel.active)return false;
    if(silent_)return channel.silent_samples!=0;
    if(!channel.stream)return false;const int queued=SDL_GetAudioStreamQueued(channel.stream.get());
    if(queued<0)throw std::runtime_error(SDL_GetError());return queued!=0;
}
bool VoiceBank::speaking()const{return current_ && playing(channels_[*current_]);}
unsigned VoiceBank::active_channels()const{unsigned count=0;for(const auto& channel:channels_)count+=playing(channel);return count;}
void VoiceBank::release(Playback& channel){
    // Reuse the four device streams between cues. Closing the last stream
    // can block the game thread while the audio device shuts down.
    if(channel.stream&&!SDL_ClearAudioStream(channel.stream.get()))throw std::runtime_error(SDL_GetError());
    channel.silent_samples=0;channel.source_bytes=0;channel.active=false;
}
void VoiceBank::stop(){
    face_channel_.reset();for(auto& channel:channels_)release(channel);
    if(face_){face_->poses[1]=face_->poses[0];face_->poses[3]=face_->poses[2];face_->first_weight=face_->second_weight=0;}
}
void VoiceBank::reset(){stop();for(auto& channel:channels_)channel=Playback{};current_.reset();recordings_.clear();name_.clear();archive_.clear();}
void VoiceBank::advance(){
    // A render stall can cause several simulation updates in one burst. The
    // authored 60 Hz facial keys must follow consumed voice samples, not those
    // catch-up updates. Keep silent replays on their deterministic tick clock.
    if(!silent_ && face_channel_){
        const auto& channel=channels_[*face_channel_];
        if(channel.stream){
            const int queued=SDL_GetAudioStreamQueued(channel.stream.get());
            if(queued<0)throw std::runtime_error(SDL_GetError());
            const auto consumed=channel.source_bytes-std::min(channel.source_bytes,unsigned(queued));
            if(channel.rate)face_tick_=unsigned(std::uint64_t(consumed)*60/(channel.rate*2));
        }
    }
    if(face_channel_&&playing(channels_[*face_channel_]))advance_face();
    else if(face_){
        // Stop advancing expired facial data. Facial metadata is not speaker
        // identity: the actor's authored enable/disable state decides whether
        // it applies, and cinematic clips retain their own facial animation.
        face_->poses[1]=face_->poses[0];face_->poses[3]=face_->poses[2];face_->first_weight=face_->second_weight=0;
    }
    for(unsigned slot=0;slot<channels_.size();++slot){auto& channel=channels_[slot];
        if(channel.silent_samples)channel.silent_samples=channel.silent_samples>channel.rate?channel.silent_samples-channel.rate:0;
        if(channel.active && !playing(channel)){if(face_channel_==slot)face_channel_.reset();release(channel);}
    }
}
void VoiceBank::play(unsigned id,const Invocation* call){
    // 162e80 searches four inactive slots. Saturation leaves the current cue
    // intact; a new cue does not implicitly stop the preceding one.
    unsigned slot=0;while(slot<channels_.size() && channels_[slot].active)++slot;
    if(slot==channels_.size())return;
    // 1630bc..1630d0 skips zero-length directory entries; 1632b4..1632c8
    // returns without starting playback when the cue search is exhausted.
    const auto bytes=recording(id,call);
    if(!bytes)return;
    SDL_AudioSpec spec{};Uint8* raw=nullptr;Uint32 size=0;
    auto* input=SDL_IOFromConstMem(bytes->data(),bytes->size());
    if(!input || !SDL_LoadWAV_IO(input,true,&spec,&raw,&size))throw std::runtime_error(SDL_GetError());
    std::unique_ptr<Uint8,decltype(&SDL_free)> data(raw,SDL_free);
    if((spec.freq!=13230 && spec.freq!=48000) || spec.channels!=1 || spec.format!=SDL_AUDIO_S16 || !size || size%2)
        throw std::runtime_error("Invalid installed voice format");
    auto& channel=channels_[slot];
    auto& stream=channel.stream;
    if(stream && channel.rate!=unsigned(spec.freq) && !SDL_SetAudioStreamFormat(stream.get(),&spec,nullptr))
        throw std::runtime_error(SDL_GetError());
    channel.rate=unsigned(spec.freq);
    if(select_face(*bytes))face_channel_=slot;
    channel.source_bytes=size;
    if(silent_){channel.silent_samples=std::uint64_t(size/2)*60;channel.active=true;current_=slot;voice_=id;return;}
    if(!stream)stream=open_audio_stream(AudioBus::dialogue,spec);
    if(!stream || !SDL_PutAudioStreamData(stream.get(),raw,int(size)) || !SDL_FlushAudioStream(stream.get()) || !SDL_ResumeAudioStreamDevice(stream.get())){
        const std::string error=SDL_GetError();if(stream)SDL_ClearAudioStream(stream.get());throw std::runtime_error(error);
    }
    channel.active=true;current_=slot;voice_=id;
}
void VoiceBank::select(const std::string& member){
    // Original 162be0..162c04 stores the nullable resource lookup and returns
    // on a miss. It neither reloads the archive nor stops queued playback.
    // entry_021 deliberately selects its unloaded bank during battle teardown.
    std::string archive;
    const auto* files=resources_.first_loaded_files(member,&archive);
    if(!files){recordings_.clear();name_.clear();archive_.clear();return;}
    std::map<unsigned,ResourceFile> selected;
    for(const auto& file:*files){
        constexpr std::string_view regional="voice-wav-v1:";
        const bool authored=file.conversion.starts_with(regional);
        if((!authored&&file.conversion!="voice-wav-v1")||!file.bytes)throw std::runtime_error("Voice bank needs installed WAV conversion");
        const auto path=std::filesystem::path(file.path);
        const auto stem=authored?file.conversion.substr(regional.size()):path.stem().string();
        unsigned id=0;
        const auto parsed=std::from_chars(stem.data(),stem.data()+stem.size(),id);
        if(path.extension()!=".wav" || parsed.ec!=std::errc{} || parsed.ptr!=stem.data()+stem.size() || stem.empty() || !selected.emplace(id,file).second)throw std::runtime_error("Invalid installed voice identifier");
        const auto& data=*file.bytes;
        if(data.size()<44 || std::string(data.begin(),data.begin()+4)!="RIFF" || std::string(data.begin()+8,data.begin()+12)!="WAVE")throw std::runtime_error("Invalid installed voice recording");
    }
    if(selected.empty())throw std::runtime_error("Empty installed voice bank");
    name_=member;archive_=std::move(archive);recordings_=std::move(selected);
}
const ResourceFile* VoiceBank::english_cue(unsigned id)const{
    const auto loaded=recordings_.find(id);
    if(loaded!=recordings_.end()&&loaded->second.conversion=="voice-wav-v1")return &loaded->second;
    const auto* base=resources_.regional_files(archive_,name_,false);
    if(!base)return nullptr;
    // The installer emits bank mappings for verified corresponding cues in
    // the same archive and member. A deduplicated WAV can belong to many
    // different cues, so the WAV path alone cannot identify the English cue.
    const auto filename="/"+std::to_string(id)+".wav";
    const auto cue=std::find_if(base->begin(),base->end(),[&](const auto& file){
        return file.conversion=="voice-wav-v1"&&file.path.ends_with(filename);
    });
    return cue==base->end()?nullptr:&*cue;
}
std::shared_ptr<const Bytes> VoiceBank::installed_recording(const std::string& path)const{
    if(path.empty())return {};
    const auto& assets=resources_.asset_directory();
    return assets.file_exists(path)?std::make_shared<const Bytes>(assets.read(path)):nullptr;
}
std::shared_ptr<const Bytes> VoiceBank::recording(unsigned id,const Invocation* call)const{
    if(archive_.empty())return {};
    const auto language=call?call->voice_language.value_or(language_):language_;
    const bool want_japanese=language==VoiceLanguage::japanese;
    const auto loaded=recordings_.find(id);
    const bool authored_japanese=call
        ?call->program.voice_dialect(call->address)==ScriptDialect::japanese
        :loaded!=recordings_.end()&&loaded->second.conversion.starts_with("voice-wav-v1:");
    const bool regional_bank=resources_.has_japanese_recordings();
    // The PC title uses the cue formulas shared by both originals.
    const bool shared_title=call&&call->program.name()=="entry_1004.cb"&&archive_=="teru/v/v998.a"&&name_=="998.sv";
    if(want_japanese&&regional_bank&&(authored_japanese||shared_title)){
        return resources_.japanese_recording(archive_,name_,id);
    }
    const auto* english=english_cue(id);
    const auto original=[&]{
        return !english?nullptr:english->bytes?english->bytes:installed_recording(english->path);
    };
    if(want_japanese!=authored_japanese&&regional_bank){
        const DialogueSite site{call?call->program.name():std::string{},call?call->address*4:0,{archive_,name_,id}};
        if(const auto* alternate=dialogue_map_.alternate(authored_japanese,site))
            return english&&*alternate==english->path?original():installed_recording(*alternate);
    }
    if(authored_japanese&&regional_bank){
        const auto* japanese=resources_.japanese_recording_path(archive_,name_,id);
        if(!japanese)return {};
        if(call){
            const auto exact=regional_calls_.english.find({call->program.name(),call->address*4,archive_,name_,id});
            if(exact!=regional_calls_.english.end())return installed_recording(exact->second);
        }
        // Resolve the original bank and numeric cue before comparing paths.
        // Many distinct cue IDs and banks share a deduplicated Japanese WAV.
        if(!english)return {};
        const auto match=japanese_.find(english->path);
        return match!=japanese_.end()&&match->second==*japanese?original():nullptr;
    }
    if(!want_japanese||(!regional_bank&&japanese_.empty()))return original();
    if(!english)return {};
    if(call){
        const auto exact=regional_calls_.japanese.find({call->program.name(),call->address*4,english->path});
        if(exact!=regional_calls_.japanese.end())
            return exact->second==english->path?original():installed_recording(exact->second);
    }
    const auto match=japanese_.find(english->path);
    if(match==japanese_.end())return {};
    return match->second==english->path?original():installed_recording(match->second);
}
Bindings VoiceBank::bindings(){
    Bindings result;
    result.emplace(714,Binding{0,0,[this](const Invocation&){reset();return Reply{false,0.f};}});
    result.emplace(757,Binding{0,0,[this](const Invocation&){return Reply{false,speaking()?1.f:0.f};}});
    result.emplace(715,Binding{1,0,[this](const Invocation& c){
        const auto id=c.arguments[0];if(!std::isfinite(id) || id<0 || id>65535 || id!=std::floor(id))throw std::runtime_error("Invalid voice cue");
        play(unsigned(id),&c);return Reply{false,0.f};
    }});
    result.emplace(716,Binding{0,0,[this](const Invocation&){stop();return Reply{false,0.f};}});
    result.emplace(717,Binding{0,0,[this](const Invocation&){
        return Reply{speaking(),0.f};
    }});
    result.emplace(713,Binding{1,0,[this](const Invocation& c){
        const auto address=c.arguments[0];
        if(!std::isfinite(address) || address<0 || address!=std::floor(address) || double(address)>=c.program.size())throw std::runtime_error("Invalid voice bank name address");
        select(c.program.string(std::uint32_t(address)));return Reply{false,0.f};
    }});
    return result;
}
}
