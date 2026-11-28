#include "japanese_dialogue.hpp"
#include "converters.hpp"
#include "media/dialogue_map.hpp"
#include <array>
#include <bit>
#include <charconv>
#include <fstream>
#include <set>
#include <sstream>
#include <tuple>

namespace lifeline::setup {
namespace {
std::string voice_plan() {
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(202), RT_RCDATA);
    require(resource != nullptr, "The Japanese voice import plan is missing");
    const auto data = static_cast<const char *>(LockResource(LoadResource(nullptr, resource)));
    const auto size = SizeofResource(nullptr, resource);
    require(data && size && size < 4 * 1024 * 1024, "Cannot read the Japanese voice import plan");
    return {data, size};
}

unsigned number(const std::string &text) {
    unsigned value=0;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    require(!text.empty()&&parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size(),"Invalid Japanese voice number");
    return value;
}

template<std::size_t Size>
std::array<std::string,Size> columns(const std::string &line) {
    std::istringstream input(line);
    std::array<std::string,Size> result;
    for(auto &field:result)
        require(bool(std::getline(input,field,'\t'))&&!field.empty(),"Invalid Japanese voice row");
    require(input.eof(),"Unexpected Japanese voice field");
    return result;
}

std::string dialogue_endpoint(const std::string& program,const std::string& offset,
                              const std::string& archive,const std::string& member,
                              const std::string& cue,const std::string& path){
    require(archive.starts_with("/archive/teru/v/"),"Invalid regional dialogue archive");
    return program+'\t'+offset+'\t'+archive.substr(9)+'\t'+member+'\t'+cue+'\t'+path;
}

bool original_voice_literal(View code,unsigned address,unsigned cue,bool japanese){
    if(address<12||std::uint64_t(address)+4>code.size())return false;
    const unsigned shift=japanese?8:0;
    const auto literal=u32(code,address-12),value=u32(code,address-8);
    return u32(code,address)==715-shift&&u32(code,address-4)==901-shift&&
           ((literal==888-shift&&value==cue)||(literal==889-shift&&std::bit_cast<float>(value)==float(cue)));
}
}

void install_japanese_dialogue(Disc &disc, const fs::path &data, const InstalledFiles &base,
                              const SaveCommandAsset &save, const Report &report) {
    std::map<std::pair<std::string, std::string>, std::string> base_paths;
    std::map<std::string, std::string> hashes;
    for (const auto &[path, record] : base) {
        if (record.value("conversion", "") != "voice-wav-v1") continue;
        const auto key = std::pair{record.at("archive").get<std::string>(), record.at("member").get<std::string>()};
        require(base_paths.emplace(key, path).second, "Duplicate North American voice key");
        hashes.try_emplace(record.at("sha256").get<std::string>(), path);
    }
    std::istringstream plan(voice_plan());
    std::string line;
    require(bool(std::getline(plan, line)) && line == "LIFELINE_JAPANESE_VOICE_PLAN\t2",
            "Invalid Japanese voice import plan");
    std::string catalog = std::string(japanese_header) + '\n';
    std::string originals = std::string(japanese_bank_header) + '\n';
    std::string calls = std::string(japanese_call_header) + '\n';
    std::string mapping = std::string(dialogue_map_header) + '\n';
    std::string branches = std::string(japanese_branch_header) + '\n';
    std::map<std::pair<std::string,std::string>,std::string> japanese_paths;
    std::string loaded_archive;
    std::map<std::string, Bytes> members;
    std::string loaded_program;
    Bytes english_program,japanese_program;
    while (std::getline(plan, line)) {
        report.checkpoint();
        if(line.starts_with("OMIT\t")) {
            const auto [type,program,from,to]=columns<4>(line);
            require(base.contains("script/programs/"+program),"Unknown Japanese voice branch program");
            branches+=program+'\t'+from+'\t'+to+'\n';
            continue;
        }
        if(line.starts_with("CALL\t")) {
            const auto [type, program, offset, us_archive, us_member, us_cue, jp_archive, jp_member, jp_cue, reverse]=columns<10>(line);
            const auto script=base.find("script/programs/"+program);
            const auto us_address=number(offset),jp_address=number(reverse);
            require(script!=base.end()&&us_address%4==0&&std::uint64_t(us_address)+4<=script->second.at("bytes").get<std::uint64_t>()&&
                    jp_address%4==0&&jp_address>=12&&jp_archive.starts_with("/archive/teru/v/")&&
                    number(us_cue)<=65535&&number(jp_cue)<=65535,"Invalid regional voice call identity");
            if(loaded_program!=program){
                const auto archive=script->second.at("archive").get<std::string>();
                english_program=read_file(safe_path(data,script->first));
                require(sha256(english_program)==script->second.at("sha256").get<std::string>(),
                        "Invalid North American dialogue script");
                japanese_program=archive_members(disc.file(archive)).at(program);
                loaded_program=program;
            }
            require(original_voice_literal(english_program,us_address,number(us_cue),false)&&
                    original_voice_literal(japanese_program,jp_address,number(jp_cue),true),
                    "Regional voice call no longer matches the authored operand: "+program);
            const auto from=base_paths.find({us_archive,us_member+": "+us_cue});
            const auto to=japanese_paths.find({jp_archive,jp_member+": "+jp_cue});
            require(from!=base_paths.end()&&to!=japanese_paths.end(),"Japanese voice call references an unknown cue");
            calls+=program+'\t'+offset+'\t'+from->second+'\t'+to->second+'\t'+reverse+'\t'+
                jp_archive.substr(9)+'\t'+jp_member+'\t'+jp_cue+'\n';
            mapping+=dialogue_endpoint(program,offset,us_archive,us_member,us_cue,from->second)+'\t'+
                     dialogue_endpoint(program,reverse,jp_archive,jp_member,jp_cue,to->second)+'\n';
            continue;
        }
        const auto [type, archive, member, bank_hash, stream, stream_hash, count, cue_list]=columns<8>(line);
        require(type=="BANK","Unknown Japanese voice import record");
        if (loaded_archive != archive) {
            members = archive_members(disc.file(archive));
            loaded_archive = archive;
        }
        const auto bank = members.find(member);
        require(bank != members.end() && sha256(bank->second) == bank_hash,
                "Unsupported Japanese voice bank revision: " + archive + ":" + member);
        Bytes tail;
        if (stream != "-") {
            tail = disc.file(stream);
            require(sha256(tail) == stream_hash, "Unsupported Japanese voice stream revision: " + stream);
        }
        const auto converted = voice_bank(bank->second, tail);
        require(converted.size()==number(count)&&!converted.empty(),"Japanese voice bank entry count changed: "+member);
        for (const auto &[filename,wav] : converted) {
            report.checkpoint();
            const auto cue=filename.substr(0,filename.size()-4);
            const auto original = member + ": " + cue;
            const auto hash = sha256(wav);
            const auto [target, added] = hashes.try_emplace(hash, "media/audio/voices/japanese/" + hash + ".wav");
            if (added)
                save(Json{{"path", target->second}, {"archive", archive}, {"member", original},
                          {"conversion", japanese_voice_conversion}, {"source_sha256", bank_hash}}, wav);
            require(japanese_paths.emplace(std::pair{archive,original},target->second).second,"Duplicate Japanese bank cue");
            originals+=archive+'\t'+member+'\t'+cue+'\t'+target->second+'\n';
        }
        if(cue_list!="-") {
            std::istringstream ids(cue_list);
            std::string cue;
            while(std::getline(ids,cue,',')) {
                require(number(cue)<=65535,"Invalid base voice cue");
                const auto original=member+": "+cue;
                const auto from=base_paths.find({archive,original});
                const auto to=japanese_paths.find({archive,original});
                require(from!=base_paths.end()&&to!=japanese_paths.end(),"Missing corresponding voice cue: "+original);
                catalog+=from->second+'\t'+to->second+'\n';
                mapping+=dialogue_endpoint("-","0",archive,member,cue,from->second)+'\t'+
                         dialogue_endpoint("-","0",archive,member,cue,to->second)+'\n';
            }
        }
    }
    require(plan.eof()&&!japanese_paths.empty(),"Empty Japanese voice import plan");
    save(Json{{"path", japanese_catalog}, {"archive", "OS.FAT"}, {"member", "Japanese voice index"},
              {"conversion", japanese_catalog_conversion}}, bytes(catalog));
    save(Json{{"path",japanese_bank_catalog},{"archive","OS.FAT"},{"member","Japanese original bank index"},
              {"conversion",japanese_bank_catalog_conversion}},bytes(originals));
    save(Json{{"path",japanese_call_catalog},{"archive","OS.FAT"},{"member","Japanese script voice index"},
              {"conversion",japanese_call_catalog_conversion}},bytes(calls));
    save(Json{{"path",dialogue_map_path},{"archive","OS.FAT"},{"member","Regional dialogue mapping bank"},
              {"conversion",dialogue_map_conversion}},bytes(mapping));
    save(Json{{"path",japanese_branch_catalog},{"archive","OS.FAT"},{"member","Japanese script voice continuations"},
              {"conversion",japanese_branch_catalog_conversion}},bytes(branches));
}
namespace {
bool script_words(View code, std::uint32_t start, std::span<const unsigned> words) {
    if (std::uint64_t(start) + words.size() > code.size() / 4) return false;
    for (const auto word : words)
        if (u32(code, std::size_t(start++) * 4) != word) return false;
    return true;
}

bool script_words(View code,unsigned start,std::initializer_list<unsigned> words){
    return script_words(code,start,std::span<const unsigned>{words.begin(),words.size()});
}

bool dialogue_continuation(View code,unsigned next,unsigned shift){
    const auto begin=887-shift,local=890-shift,literal=888-shift,argument=901-shift;
    if(!script_words(code,next,{begin,2})||
       !script_words(code,next+3,{2,literal,0,905-shift,34,next+23,begin,local,0,argument,
                                  literal,3,argument,literal,0,argument,literal,0,argument,145,4}))return false;
    const auto helper=u32(code,std::size_t(next+2)*4);
    return script_words(code,helper,{32,65536,begin,local,0,literal})&&
           script_words(code,helper+7,{argument,913-shift,argument,literal,0,argument,910-shift,895-shift,
                                       begin,local,0,literal,1,900-shift,904-shift,34,helper+30,
                                       begin,literal,0,5})&&
           script_words(code,helper+30,{begin,literal,1,5});
}

struct VoiceChoice {
    unsigned slot,start,continuation;
    std::vector<unsigned> cues;
};

std::optional<VoiceChoice> dialogue_choice(View code,unsigned entry,unsigned shift){
    const auto word=[&](unsigned index){return u32(code,std::size_t(index)*4);};
    const auto begin=887-shift,local=890-shift,literal=888-shift,argument=901-shift;
    // The choice owns a scoped integer scratch slot. Both regions enter the
    // dialogue after the same flag test and original preparation helper.
    if(std::uint64_t(entry)+15>code.size()/4||
       !script_words(code,entry,{32,65536,32,65537,7,0x08000000})||
       !script_words(code,entry+8,{begin,2})||word(entry+11)!=2)
        return {};
    const bool face=script_words(code,entry+12,{505,507,2});
    const auto start=entry+(face?15:12);
    if(!script_words(code,start,{67,1}))return {};
    const auto count=word(start+2);
    constexpr unsigned arm=19;
    if(count<2||count>16||std::uint64_t(start)+3+count*arm>code.size()/4)return {};
    const auto tail=start+3+(count-1)*arm+17;
    const auto jump=tail+(face?2:0);
    if((face&&!script_words(code,tail,{507,0}))||!script_words(code,jump,{1})||
       word(entry+6)!=jump+2||std::uint64_t(jump)+2>code.size()/4)return {};
    VoiceChoice choice{1,start,tail,{}};
    for(unsigned i=0;i<count;++i){
        const auto p=start+3+i*arm;
        if(!script_words(code,p,{begin,local,choice.slot,literal,i,904-shift,34})||
           word(p+7)!=(i+1<count?p+arm:tail)||
           !script_words(code,p+8,{begin,716-shift,begin,literal})||
           !script_words(code,p+13,{argument,715-shift,begin,717-shift})||
           (i+1<count&&(!script_words(code,p+17,{1,tail})))||word(p+12)==0||word(p+12)>65535)return {};
        choice.cues.push_back(word(p+12));
    }
    // The continuation reads actor/status slot zero, then restores both
    // scoped locals on return. Check its helper too, so changing the random
    // range cannot leak a new choice value into gameplay or story state.
    const auto next=word(jump+1);
    if(next<jump+2||!dialogue_continuation(code,next,shift))return {};
    return choice;
}

void append_dialogue_fragment(Bytes& output,View host,unsigned anchor,
                              std::span<const unsigned> body,std::span<const unsigned> relocations={}){
    if(output.empty()){
        put32(output,0x3253534cu);
        put32(output,unsigned(host.size()/4));
    }
    const auto expected=u32(host,std::size_t(anchor)*4);
    for(const auto value:{anchor,expected,unsigned(body.size()),unsigned(relocations.size())})put32(output,value);
    for(const auto value:body)put32(output,value);
    for(const auto value:relocations)put32(output,value);
}

void append_dialogue_choice(Bytes& output,View host,const VoiceChoice& original,const VoiceChoice& replacement){
    // Compile only the selected edition's authored choice. The host owns
    // the preceding flag check, helper, and common continuation.
    const auto count=unsigned(replacement.cues.size());
    const auto exit=3+count*19;
    std::vector<unsigned> body{67,replacement.slot,count},relocations;
    for(unsigned i=0;i<count;++i){
        const auto p=unsigned(body.size());
        const unsigned arm[]{887,890,replacement.slot,888,i,904,34,p+19,887,716,887,888,
                             replacement.cues[i],901,715,887,717,1,exit};
        body.insert(body.end(),std::begin(arm),std::end(arm));
        relocations.push_back(p+7);relocations.push_back(p+18);
    }
    body.push_back(1);body.push_back(original.continuation);
    append_dialogue_fragment(output,host,original.start,body,relocations);
}

struct ResponsePrelude {
    unsigned helper,wait,prepare;
    std::array<unsigned,83> response;
    std::array<unsigned,93> delay;
};

std::optional<ResponsePrelude> response_prelude(View code,unsigned helper){
    // Match the complete English helper, including the branch that plays
    // without waiting and the three authored audio/animation wait modes.
    if(std::uint64_t(helper)+83>code.size()/4||
       !script_words(code,helper,{33,2,65536,65537,887,888,46,912}))return {};
    const auto prepare=u32(code,std::size_t(helper+25)*4);
    const auto wait=u32(code,std::size_t(helper+57)*4);
    const std::array<unsigned,83> response{
        33,2,65536,65537,887,888,46,912,888,1,904,34,helper+22,887,716,887,890,0,901,715,1,helper+79,
        600,887,2,prepare,2,505,507,2,887,716,887,890,0,901,715,6,65536,1,0,helper+46,
        887,717,1,helper+76,6,65536,1,1,helper+61,402,32,0,1056964608,887,2,wait,2,1,helper+76,
        6,65536,1,2,helper+76,402,34,0,1056964608,887,2,wait,2,1,helper+76,507,0,599,887,888,0,5
    };
    const std::array<unsigned,93> delay{
        32,65536,32,65537,32,65538,887,890,1,888,0,895,887,890,2,888,0,895,887,890,0,888,1,900,895,
        11,0,wait+89,887,890,1,888,0,904,757,888,0,904,902,34,wait+47,887,890,1,888,1,895,
        887,890,2,888,0,904,414,888,1,904,902,34,wait+70,887,890,2,888,1,895,402,0,1,1056964608,
        887,890,1,888,1,904,890,2,888,1,904,902,34,wait+86,1,wait+89,25,1,wait+25,887,888,0,5
    };
    if(!script_words(code,helper,response)||!script_words(code,wait,delay))return {};
    return ResponsePrelude{helper,wait,prepare,response,delay};
}

void append_omitted_response(Bytes& english,Bytes& japanese,View en,View jp,unsigned en_root,unsigned jp_root,
                             const std::map<unsigned,unsigned>& prepare_pairs){
    const auto en_word=[&](unsigned word){return u32(en,std::size_t(word)*4);};
    if(!script_words(en,en_root,{32,65536,887,888})||
       !script_words(en,en_root+5,{901,888})||!script_words(en,en_root+8,{901,2})||
       !script_words(en,en_root+11,{2})||!script_words(jp,jp_root,{32,65536}))return;
    const auto cue=en_word(en_root+4),mode=en_word(en_root+7);
    if(!cue||cue>65535||mode>2)return;
    const auto en_body=en_root+12,jp_body=jp_root+2;
    const bool gesture=script_words(en,en_body,{402,32,0,1056964608,887,416});
    const auto en_next=en_body+(gesture?6:0);
    if(!dialogue_continuation(en,en_next,0)||!dialogue_continuation(jp,jp_body,8))return;
    const auto prelude=response_prelude(en,en_word(en_root+10));
    if(!prelude)return;
    const auto prepare=prepare_pairs.find(prelude->prepare);
    if(prepare==prepare_pairs.end())return;

    // The Japanese event goes directly to its continuation. For English
    // playback, restore the original response in front of that continuation.
    // The installed bank still resolves the cue against the live archive.
    // Hook the event's scope setup so returning to the following instruction
    // reaches the host continuation without entering the prelude again.
    std::vector<unsigned> body{32,65536,887,888,cue,901,888,mode,901,2,0,2};
    if(gesture){
        constexpr unsigned animation[]{402,32,0,1056964608,887,416};
        body.insert(body.end(),std::begin(animation),std::end(animation));
    }
    body.push_back(1);body.push_back(jp_body);
    const auto start=unsigned(body.size());
    const auto wait=start+unsigned(prelude->response.size());
    body[10]=start;
    body.insert(body.end(),prelude->response.begin(),prelude->response.end());
    body.insert(body.end(),prelude->delay.begin(),prelude->delay.end());
    body[start+25]=prepare->second;
    std::vector<unsigned> relocations{10};
    for(const unsigned field:{12,21,41,45,50,60,65,75}){
        body[start+field]=start+body[start+field]-prelude->helper;
        relocations.push_back(start+field);
    }
    for(const unsigned field:{57,72}){
        body[start+field]=wait;
        relocations.push_back(start+field);
    }
    for(const unsigned field:{27,40,59,83,85,88}){
        body[wait+field]=wait+body[wait+field]-prelude->wait;
        relocations.push_back(wait+field);
    }
    append_dialogue_fragment(japanese,jp,jp_root,body,relocations);
    const unsigned silence[]{1,en_next};
    append_dialogue_fragment(english,en,en_root+2,silence);
}

Bytes japanese_event_prelude(View us, View us_events, View jp, View jp_events,Bytes& reverse) {
    // Event 15273 shares its animation helper with 15278 and rejoins at
    // the same interaction-status check. Accept the common authored
    // structure, with the local branch and helper addresses from each CB.
    if (us_events.size() != 65540 || jp_events.size() != 65540) return {};
    const auto en = u32(us_events, (15273 + 1) * 4);
    const auto ja = u32(jp_events, (15273 + 1) * 4);
    const auto en_peer = u32(us_events, (15278 + 1) * 4);
    const auto ja_peer = u32(jp_events, (15278 + 1) * 4);
    if (!en || !ja || !en_peer || !ja_peer ||
        std::uint64_t(en) + 34 > us.size() / 4 || std::uint64_t(ja) + 54 > jp.size() / 4 ||
        std::uint64_t(en_peer) + 12 > us.size() / 4 || std::uint64_t(ja_peer) + 12 > jp.size() / 4)
        return {};
    const auto en_animation = u32(us, (en_peer + 10) * 4);
    const auto ja_animation = u32(jp, (ja_peer + 10) * 4);
    const auto en_status = u32(us, (en + 12) * 4);
    const auto ja_status = u32(jp, (ja + 32) * 4);
    if (!script_words(us, en, {32,65536,32,65537,7,0x08000000,en+10,46,1,en+10,
                               887,2,en_status,2,888,0,905,34,en+33,
                               887,890,0,901,888,3,901,888,0,901,888,0,901,145,4}) ||
        !script_words(jp, ja, {32,65536,32,65537,7,0x08000000,ja+23,46,
                               879,2,ja_animation,2,879,708,879,880,4354,893,707,879,416,1,ja+30,
                               879,708,879,880,9553,893,707,
                               879,2,ja_status,2,880,0,897,34,ja+53,
                               879,882,0,893,880,3,893,880,0,893,880,0,893,145,4}) ||
        !script_words(us, en_peer+8, {887,2,en_animation,2}) ||
        !script_words(jp, ja_peer+8, {879,2,ja_animation,2}) ||
        !script_words(us, en_animation, {32,65536,32,65537,32,65538,32,65539,507,0,451,0,
                                         887,890,3,2,en_status,2,895}) ||
        !script_words(jp, ja_animation, {32,65536,32,65537,32,65538,32,65539,507,0,451,0,
                                         879,882,3,2,ja_status,2,887}))
        return {};
    const std::uint32_t body[]{
        7,0x08000000,19,46,887,2,en_animation,2,887,716,887,888,4354,901,715,
        887,416,1,26,887,716,887,888,9553,901,715,1,en+10,
    };
    Bytes output;
    constexpr unsigned relocations[]{2,18};
    append_dialogue_fragment(output,us,en+4,body,relocations);
    // The North American flag branches both reach this continuation without a
    // line or animation. Skip the Japanese prelude when replaying that edition.
    const unsigned english[]{1,ja+30};
    append_dialogue_fragment(reverse,jp,ja+4,english);
    return output;
}
}

void install_japanese_sequences(Disc &disc, const fs::path &data, const InstalledFiles &base,
                                const SaveCommandAsset &save, const Report &report) {
    constexpr std::string_view directory = "script/programs/";
    for (const auto &[path, original] : base) {
        if (!path.starts_with("script/programs/entry_") || !path.ends_with(".cb")) continue;
        const auto archive = original.at("archive").get<std::string>();
        if (!disc.files().contains(archive)) continue;
        const auto member = path.substr(directory.size());
        const auto table = member.substr(0, member.size() - 3) + ".et";
        const auto original_events = base.find(std::string(directory) + table);
        if (original_events == base.end()) continue;
        report.checkpoint();
        const auto members = archive_members(disc.file(archive));
        const auto jp = members.find(member), jp_events = members.find(table);
        if (jp == members.end() || jp_events == members.end()) continue;
        const auto code = read_file(safe_path(data, path));
        const auto events = read_file(safe_path(data, original_events->first));
        require(sha256(code) == original.at("sha256").get<std::string>() &&
                    sha256(events) == original_events->second.at("sha256").get<std::string>(),
                "Invalid North American regional script inputs: " + member);
        Bytes reverse;
        auto output = japanese_event_prelude(code, events, jp->second, jp_events->second,reverse);
        if(events.size()==65540&&jp_events->second.size()==65540){
            std::set<std::pair<unsigned,unsigned>> processed;
            std::map<unsigned,unsigned> english_entries,japanese_entries,prepare_pairs;
            for(unsigned event=1;event<16385;++event){
                const auto en_entry=u32(events,event*4),jp_entry=u32(jp_events->second,event*4);
                if(en_entry)++english_entries[en_entry];
                if(jp_entry)++japanese_entries[jp_entry];
                if(!en_entry||!jp_entry||!processed.emplace(en_entry,jp_entry).second)continue;
                const auto en=dialogue_choice(code,en_entry,0),ja=dialogue_choice(jp->second,jp_entry,8);
                if(!en||!ja||en->start-en_entry!=ja->start-jp_entry||
                   u32(code,en_entry*4+28)!=u32(jp->second,jp_entry*4+28))continue;
                const auto en_prepare=u32(code, (en_entry+10)*4);
                const auto jp_prepare=u32(jp->second, (jp_entry+10)*4);
                const auto [prepared,inserted]=prepare_pairs.emplace(en_prepare,jp_prepare);
                if(!inserted&&prepared->second!=jp_prepare)prepared->second=0;
                if(en->cues==ja->cues)continue;
                append_dialogue_choice(output,code,*en,*ja);
                append_dialogue_choice(reverse,jp->second,*ja,*en);
            }
            std::erase_if(prepare_pairs,[](const auto& pair){return pair.second==0;});
            for(const auto [en_entry,jp_entry]:processed)
                if(english_entries.at(en_entry)==1&&japanese_entries.at(jp_entry)==1)
                    append_omitted_response(output,reverse,code,jp->second,en_entry,jp_entry,prepare_pairs);
        }
        if(!output.empty())
            save(Json{{"path", "script/voice-sequences/" + member + ".bin"}, {"archive", archive}, {"member", member},
                      {"conversion", japanese_sequence_conversion}, {"source_sha256", sha256(jp->second)}}, output);
        if(!reverse.empty())
            save(Json{{"path", "script/voice-sequences/scps/" + member + ".bin"}, {"archive", archive}, {"member", member},
                      {"conversion", japanese_sequence_conversion}, {"source_sha256", sha256(code)}}, reverse);
    }
}

void install_japanese_scenes(Disc &disc, const InstalledFiles &base,
                             const SaveCommandAsset &save, const Report &report) {
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(203), RT_RCDATA);
    require(resource != nullptr, "The original Japanese scene plan is missing");
    const auto data = static_cast<const char *>(LockResource(LoadResource(nullptr, resource)));
    const auto size = SizeofResource(nullptr, resource);
    require(data && size && size < 1024 * 1024, "Invalid Japanese scene plan");
    const auto plan = Json::parse(data, data + size);
    require(plan.at("format") == 1, "Unsupported Japanese scene plan");

    const auto control = archive_members(disc.file("/archive/teru/cs.a"));
    const auto& kernel = control.at("kernel.cb");
    const auto kernel_hash = plan.at("kernel_sha256").get<std::string>();
    require(sha256(kernel) == kernel_hash, "Unsupported Japanese kernel revision");
    save(Json{{"path", "script/scps/kernel.cb"}, {"archive", "/archive/teru/cs.a"}, {"member", "kernel.cb"},
              {"conversion", japanese_scene_resource_conversion}, {"source_sha256", kernel_hash}}, kernel);

    std::map<std::string, std::string> installed_hashes;
    for (const auto &[path, asset] : base)
        installed_hashes.try_emplace(asset.at("sha256").get<std::string>(), path);
    std::string resources = "LIFELINE_RESOURCE_CATALOG\t1\n";
    for (const auto &item : plan.at("archives")) {
        report.checkpoint();
        const auto archive = item.at("archive").get<std::string>();
        const auto members = archive_members(disc.file("/archive/" + archive));
        resources += "archive\t" + archive + (item.value("inherit_base", false)?"\t1\tbase\n":"\t1\n");
        for (const auto &asset : item.at("assets")) {
            report.checkpoint();
            const auto member = asset.at("member").get<std::string>();
            const auto conversion = asset.at("conversion").get<std::string>();
            const auto origin = asset.at("source_sha256").get<std::string>();
            const auto expected = asset.at("output_sha256").get<std::string>();
            const auto found = members.find(member);
            require(found != members.end() && sha256(found->second) == origin,
                    "Unsupported Japanese scene resource: " + archive + ":" + member);
            auto path = asset.value("reuse", std::string{});
            if (!path.empty()) {
                const auto installed = base.find(path);
                require(installed != base.end() && installed->second.at("sha256").get<std::string>() == expected,
                        "Missing shared scene resource: " + path);
            } else if (const auto duplicate = installed_hashes.find(expected); duplicate != installed_hashes.end()) {
                path = duplicate->second;
            } else {
                auto source = found->second;
                if (conversion == "effect-index-bitmap-v1") {
                    const auto extent = asset.at("width").get<std::size_t>() * asset.at("height").get<std::size_t>();
                    require(source.size() <= extent, "Invalid Japanese indexed effect: " + member);
                    source.resize(extent);
                }
                const auto output = convert_member(conversion, source, asset);
                require(sha256(output) == expected, "Japanese scene conversion differs: " + archive + ":" + member);
                path = "script/scps/assets/" + expected + ".bin";
                save(Json{{"path", path}, {"archive", archive}, {"member", member},
                          {"conversion", japanese_scene_resource_conversion}, {"source_sha256", origin}}, output);
                installed_hashes.emplace(expected, path);
            }
            resources += "file\t" + archive + '\t' + member + '\t' + conversion + '\t' + path + '\n';
        }
    }
    std::string scenes = "LIFELINE_JAPANESE_SCENES\t1\n";
    for (const auto &row : plan.at("scenes"))
        scenes += std::to_string(row.at(0).get<int>()) + '\t' + row.at(1).get<std::string>() + '\t' +
                  row.at(2).get<std::string>() + '\t' + row.at(3).get<std::string>() + '\n';
    save(Json{{"path", "script/scps/resources.tsv"}, {"archive", "OS.FAT"}, {"member", "Japanese script resource catalog"},
              {"conversion", japanese_scene_resource_conversion}}, bytes(resources));
    save(Json{{"path", "script/scps/scenes.tsv"}, {"archive", "OS.FAT"}, {"member", "Japanese scene dispatch"},
              {"conversion", japanese_scene_resource_conversion}}, bytes(scenes));

    // These captions also serve English-authored rooms, so their catalog is
    // independent of the regional script resource catalog.
    std::string labels = "LIFELINE_MAP_LABELS\t1\n";
    for (const auto &label : plan.at("navigator_labels")) {
        report.checkpoint();
        const auto archive = label.at("archive").get<std::string>();
        const auto member = label.at("member").get<std::string>();
        const auto english = label.at("english").get<std::string>();
        const auto hash = label.at("source_sha256").get<std::string>();
        require(base.contains(english), "English map label is missing: " + member);
        const auto members = archive_members(disc.file(archive));
        const auto &pixels = members.at(member);
        Bytes output;
        if (label.contains("palette")) {
            const auto &palette = members.at(label.at("palette").get<std::string>());
            auto source = pixels;
            append(source, palette);
            require(sha256(source) == hash, "Unsupported Japanese map texture: " + member);
            output = indexed_map_bitmap(pixels, palette, label.at("width"), label.at("height"));
        } else {
            require(sha256(pixels) == hash, "Unsupported Japanese map label: " + member);
            output = convert_member("rgba-bitmap-v1", pixels, label);
        }
        const auto digest = sha256(output);
        const auto [path, added] = installed_hashes.try_emplace(digest, "ui/maps/japanese/" + member + ".bmp");
        if (added)
            save(Json{{"path", path->second}, {"archive", archive}, {"member", member},
                      {"conversion", japanese_map_conversion}, {"source_sha256", hash}}, output);
        labels += member + '\t' + english + '\t' + path->second + '\n';
    }
    save(Json{{"path", "ui/maps/japanese/labels.tsv"}, {"archive", "OS.FAT"}, {"member", "Navigator label catalog"},
              {"conversion", japanese_map_conversion}}, bytes(labels));

    constexpr auto battle_archive = "/archive/sns/ac.a";
    constexpr auto battle_hash = "9f6a1c3689b2808127246a1c10043af927fad02117c2d28fcb6182c882ef5735";
    const auto combat = archive_members(disc.file(battle_archive)).at("bat.cf");
    require(sha256(combat) == battle_hash, "Unsupported Japanese battle panel revision");
    save(Json{{"path", "ui/combat/japanese/bat.cf"}, {"archive", battle_archive}, {"member", "bat.cf"},
              {"conversion", japanese_scene_resource_conversion}, {"source_sha256", battle_hash}}, combat);
}

void install_japanese_streams(Disc &disc, const InstalledFiles &base,
                              const SaveCommandAsset &save, const Report &report) {
    struct Stream { const char *folder, *name, *hash; };
    constexpr Stream streams[]{
        {"ending", "PD99_P1", "92832ac5932a7f4fba210f01fe7c4b2ae6a217b70801921bdbb8c5141f3f67e4"},
        {"ending", "PD99_P2", "ab5cb7b685a82115c4d644ed4b3a27932a08221f26760c8e33f29b419c24e11a"},
        {"ending", "PD99_P3", "3d3db82a3579dc572c1537cb46b405f33bc698208a81a22ead8494f51f528c08"},
        {"mov/pb", "PD08_P1", "77f1b1d413e50871225af1d1f43e0de0f60c26d48f0d84d59dd62b52497862f8"},
        {"mov/pb", "PD29_P1", "42f59984691c391054715d9e18d6ab3bbda5055a59d26196848da6efd23e2c52"},
        {"mov/pb", "PD29_P2", "07517e13bf088a034f1dcd58807bab3a9f045ec944b0c6fabbab7d9e52a24069"},
        {"mov/pb", "PD29_P3", "e9e646557f29fc2142c2822b0a2f4b4e18c7fe8fc1e02847de06a401bada5b7f"},
        {"mov/pb", "PD30_P2", "72599d264fe0eb41fda4b557831c24848860e6f186647923fc39eb1b7d0b44ee"},
        {"mov/pb", "PD31_P1", "cb784a07b989e96ef067be5497320c045cae545f40a97c41e0ca2465da268f4a"},
        {"mov/pb", "RADIO_1", "d0ea72adaac88ebd535eac7e64693067167108e20b3d9d316e92bbfe4af2e3fa"},
        {"mov/pb", "RADIO_2", "df5070e913699eaf37f10a1a2dd00e070b30a1b7e9cb4fcafff0f4265693b848"},
        {"mov/pb", "RADIO_3", "46192cad780fb5d21fabe86003cf1eac13ba46bd5eb9c52af9cc24fa0280ed15"},
    };
    for (const auto &stream : streams) {
        report.checkpoint();
        const std::string name = stream.name;
        const auto member = name + ".int";
        const auto archive = std::string("/archive/") + stream.folder + '/' + member;
        const auto original = base.find("media/audio/streams/" + name + ".wav");
        require(original != base.end() && original->second.value("conversion", "") == "stream-wav-v1" &&
                    original->second.value("archive", "") == archive,
                "Missing North American stream: " + name);
        const auto encoded = disc.file(archive);
        require(sha256(encoded) == stream.hash, "Unsupported Japanese stream revision: " + name);
        save(Json{{"path", "media/audio/streams/japanese/" + name + ".wav"},
                  {"archive", archive}, {"member", member}, {"conversion", japanese_stream_conversion},
                  {"source_sha256", stream.hash}}, wave(stream_pcm(encoded, 2), 2, 48000));
    }
}

Json verify_japanese_voice_catalogs(const fs::path &data,const InstalledFiles &files) {
    std::set<std::string> base_voices,japanese_voices;
    for(const auto &[path,record]:files) {
        const auto conversion=record.value("conversion","");
        if(conversion=="voice-wav-v1")base_voices.insert(path);
        if(conversion==japanese_voice_conversion)japanese_voices.insert(path);
    }
    const auto owned_voice=[&](const std::string &path){return base_voices.contains(path)||japanese_voices.contains(path);};
    const auto read=[&](const char *path,const char *conversion,const char *header,const auto &row){
        const auto found=files.find(path);
        if(found==files.end())return false;
        require(found->second.value("conversion","")==conversion,"Unexpected Japanese voice catalog type");
        std::ifstream input(safe_path(data,path),std::ios::binary);
        std::string line;
        require(bool(std::getline(input,line))&&line==header,"Invalid Japanese voice catalog header");
        while(std::getline(input,line))row(line);
        require(input.eof(),"Cannot read Japanese voice catalog");
        return true;
    };
    std::set<std::string> mapped,regional_recordings;
    std::map<DialogueCue,std::string> originals;
    std::set<std::tuple<std::string,unsigned,std::string>> calls;
    std::set<std::tuple<std::string,unsigned,std::string,std::string,unsigned>> reverse_calls;
    std::map<std::pair<std::string,unsigned>,unsigned> branches;
    const auto has_base=read(japanese_catalog,japanese_catalog_conversion,japanese_header,[&](const std::string &line){
        const auto [from,to]=columns<2>(line);
        require(base_voices.contains(from)&&mapped.insert(from).second&&owned_voice(to),
                "Japanese voice catalog refers to an unowned or duplicate cue");
    });
    std::map<std::pair<std::string,std::string>,unsigned> bank_counts;
    const auto has_banks=read(japanese_bank_catalog,japanese_bank_catalog_conversion,japanese_bank_header,[&](const std::string &line){
        const auto [archive,member,cue,path]=columns<4>(line);
        const auto id=number(cue);
        require(id<=65535&&archive.starts_with("/archive/teru/v/")&&owned_voice(path)&&
                    originals.emplace(DialogueCue{archive.substr(9),member,id},path).second,
                "Japanese bank catalog refers to an unowned or duplicate cue");
        ++bank_counts[{archive,member}];
        regional_recordings.insert(path);
    });
    const auto has_calls=read(japanese_call_catalog,japanese_call_catalog_conversion,japanese_call_header,[&](const std::string &line){
        std::array<std::string,4> forward;
        if(std::count(line.begin(),line.end(),'\t')==3)forward=columns<4>(line);
        else{
            const auto fields=columns<8>(line);
            std::copy_n(fields.begin(),forward.size(),forward.begin());
            const auto position=number(fields[4]),cue=number(fields[7]);
            require(position%4==0&&fields[5].starts_with("teru/v/")&&cue<=65535&&
                    originals.contains({fields[5],fields[6],cue})&&
                    reverse_calls.emplace(fields[0],position,fields[5],fields[6],cue).second,
                    "Invalid or duplicate North American voice call");
        }
        const auto &[program,offset,from,to]=forward;
        const auto position=number(offset);
        const auto script=files.find("script/programs/"+program);
        require(script!=files.end()&&position%4==0&&std::uint64_t(position)+4<=script->second.at("bytes").get<std::uint64_t>()&&
                base_voices.contains(from)&&regional_recordings.contains(to)&&calls.emplace(program,position,from).second,
                "Invalid or duplicate Japanese voice call mapping");
    });
    std::string loaded_program;
    Bytes program_bytes;
    const auto has_branches=read(japanese_branch_catalog,japanese_branch_catalog_conversion,japanese_branch_header,[&](const std::string &line){
        const auto [program,from,to]=columns<3>(line);
        const auto start=number(from),end=number(to);
        const auto script="script/programs/"+program;
        require(files.contains(script)&&start%4==0&&end%4==0&&start<end,"Invalid Japanese voice continuation");
        if(loaded_program!=script){program_bytes=read_file(safe_path(data,script));loaded_program=script;}
        require(u32(program_bytes,start)==887&&u32(program_bytes,end)==887&&branches.emplace(std::pair{program,start},end).second,
                "Japanese voice continuation does not match the installed script");
    });
    require(has_base?!mapped.empty():japanese_voices.empty(),"Missing Japanese voice catalog");
    require(has_calls==has_banks,"Incomplete Japanese original bank catalogs");
    require(!has_branches||has_banks,"Japanese voice continuations require the original bank catalog");
    std::size_t map_banks=0,map_calls=0,map_silences=0;
    if(const auto found=files.find(dialogue_map_path);found!=files.end()){
        require(has_banks&&found->second.value("conversion","")==dialogue_map_conversion,
                "Regional dialogue map needs the original bank catalog");
        std::ifstream input(safe_path(data,dialogue_map_path),std::ios::binary);
        std::array<std::set<DialogueSite>,2> sites;
        std::map<DialogueCue,std::string> english;
        for(const auto& path:base_voices){
            const auto& record=files.at(path);
            const auto archive=record.at("archive").get<std::string>();
            const auto name=record.at("member").get<std::string>();
            const auto separator=name.rfind(": ");
            require(archive.starts_with("/archive/teru/v/")&&separator!=std::string::npos,
                    "Invalid North American voice recording identity");
            require(english.emplace(DialogueCue{archive.substr(9),name.substr(0,separator),number(name.substr(separator+2))},path).second,
                    "Duplicate North American voice recording");
        }
        DialogueMap::read(input,[&](const auto& pair){
            const bool call=!pair[0].site.program.empty();
            for(unsigned edition=0;edition<2;++edition){
                const auto& [site,path]=pair[edition];
                const auto& directory=edition?originals:english;
                const auto recording=directory.find(site.cue);
                require(sites[edition].insert(site).second&&
                        (path.empty()?recording==directory.end():recording!=directory.end()&&recording->second==path),
                        "Regional dialogue endpoint disagrees with its original bank");
            }
            if(call)++map_calls;else ++map_banks;
            if(pair[0].path.empty()||pair[1].path.empty())++map_silences;
        });
        require(map_banks>=mapped.size()&&map_calls>=calls.size(),"Regional dialogue index is missing verified mappings");
    }
    if(has_banks) {
        std::istringstream plan(voice_plan());
        std::string line;
        std::getline(plan,line);
        std::map<std::pair<std::string,std::string>,unsigned> expected;
        std::map<std::pair<std::string,unsigned>,unsigned> expected_branches;
        while(std::getline(plan,line)){
            if(line.starts_with("BANK\t")) {
                const auto fields=columns<8>(line);
                expected.emplace(std::pair{fields[1],fields[2]},number(fields[6]));
            }else if(line.starts_with("OMIT\t")){
                const auto [type,program,from,to]=columns<4>(line);
                expected_branches.emplace(std::pair{program,number(from)},number(to));
            }
        }
        require(bank_counts==expected,"Installed Japanese bank inventory is incomplete");
        if(has_branches)require(branches==expected_branches,"Installed Japanese voice continuations are incomplete");
    }
    return Json{{"japanese_voice_cues",mapped.size()},{"japanese_voice_files",japanese_voices.size()},
                {"japanese_original_banks",bank_counts.size()},{"japanese_original_cues",originals.size()},
                {"japanese_voice_calls",calls.size()},{"japanese_voice_omissions",branches.size()},
                {"regional_dialogue_bank_pairs",map_banks},{"regional_dialogue_call_pairs",map_calls},
                {"regional_dialogue_no_sample_pairs",map_silences}};
}
void install_japanese_inventory(Disc &disc,const SaveCommandAsset &save){
    constexpr auto archive="/archive/sns/item.a";
    const auto members=archive_members(disc.file(archive));
    const auto emit=[&](const char* member,const char* hash,const char* path,unsigned excluded){
        const auto& source=members.at(member);
        require(sha256(source)==hash,"Unsupported Japanese item table revision");
        const auto count=u32(source,8);
        const auto end=16+count*32;
        Bytes output;
        put32(output,1);
        put32(output,count-(excluded!=0));
        const auto string=[&](unsigned offset){
            require(offset>=end&&offset<source.size(),"Invalid Japanese item text offset");
            const auto first=source.begin()+offset,last=std::find(first,source.end(),0);
            require(last!=source.end(),"Unterminated Japanese item text");
            put32(output,unsigned(last-first));
            append(output,View(&*first,std::size_t(last-first)));
        };
        for(unsigned i=0;i<count;++i){
            const auto record=16+i*32;
            const auto id=u32(source,record);
            if(id==excluded)continue; // Item 12 is exclusive to SCPS.
            put32(output,id);
            string(u32(source,record+16));
            string(u32(source,record+20));
        }
        save(Json{{"path",path},{"archive",archive},{"member",member},
                  {"conversion",japanese_inventory_conversion},{"source_sha256",hash}},output);
    };
    emit("item.itd","116a931d764b33cd3725fb1bd061c3113096831fbf58f3e05bdc3d16f41834fa",
         "game/inventory/japanese/item.bin",12);
    emit("keyword.itd","5a8f57171fc8d38d958507ef58a87a215ef65088913d8f56dc822a1154ac0caa",
         "game/inventory/japanese/keyword.bin",0);
}
void install_japanese_analysis(Disc &disc,const SaveCommandAsset &save){
    constexpr auto archive="/archive/sns/ana.a";
    const auto source=disc.file(archive);
    require(sha256(source)=="123515a68be40bdd2c3a346f90039109f1ace8d8ffa9e4cf61d740488de9386a",
            "Unsupported Japanese analysis archive revision");
    for(const auto& [member,table]:archive_members(source)){
        if(!member.starts_with("ana_")||!member.ends_with(".ana"))continue;
        const auto path="game/interaction/japanese/"+member+".tsv";
        const auto output=convert_member("interaction-tsv-v1",table,Json{{"preserve_shift_jis",true}});
        save(Json{{"path",path},{"archive",archive},{"member",member},
                  {"conversion",japanese_analysis_conversion},{"source_sha256",sha256(table)}},output);
    }
}
}
