#include "japanese_dialogue.hpp"
#include "converters.hpp"
#include <array>
#include <charconv>
#include <sstream>

namespace lifeline::setup {
namespace {
std::string voice_plan() {
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(202), RT_RCDATA);
    require(resource != nullptr, "The Japanese voice import plan is missing");
    const auto data = static_cast<const char *>(LockResource(LoadResource(nullptr, resource)));
    const auto size = SizeofResource(nullptr, resource);
    require(data && size && size < 1024 * 1024, "Cannot read the Japanese voice import plan");
    return {data, size};
}

std::vector<unsigned> voice_ids(const std::string &text) {
    std::vector<unsigned> result;
    std::istringstream input(text);
    std::string item;
    while (std::getline(input, item, ',')) {
        unsigned cue = 0;
        const auto parsed = std::from_chars(item.data(), item.data() + item.size(), cue);
        require(!item.empty() && parsed.ec == std::errc{} && parsed.ptr == item.data() + item.size() &&
                cue <= 65535 && (result.empty() || cue > result.back()), "Invalid Japanese voice import cue");
        result.push_back(cue);
    }
    require(!result.empty(), "Empty Japanese voice bank plan");
    return result;
}
}

void install_japanese_dialogue(Disc &disc, const InstalledFiles &base,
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
    require(bool(std::getline(plan, line)) && line == "LIFELINE_JAPANESE_VOICE_PLAN\t1",
            "Invalid Japanese voice import plan");
    std::string catalog = std::string(japanese_header) + '\n';
    std::string loaded_archive;
    std::map<std::string, Bytes> members;
    unsigned installed = 0;
    while (std::getline(plan, line)) {
        report.checkpoint();
        std::istringstream row(line);
        std::array<std::string, 6> fields;
        for (auto &field : fields)
            require(bool(std::getline(row, field, '\t')) && !field.empty(), "Invalid Japanese voice plan row");
        require(row.eof(), "Unexpected Japanese voice plan field");
        const auto &[archive, member, bank_hash, stream, stream_hash, cue_list] = fields;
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
        const auto cues = voice_ids(cue_list);
        const auto converted = voice_bank(bank->second, tail, cues);
        for (const auto cue : cues) {
            report.checkpoint();
            const auto number = std::to_string(cue);
            const auto original = member + ": " + number;
            const auto base_path = base_paths.find({archive, original});
            require(base_path != base_paths.end(), "Missing North American voice mapping: " + archive + ":" + original);
            const auto voice = converted.find(number + ".wav");
            require(voice != converted.end(), "Missing Japanese voice cue: " + archive + ":" + original);
            const auto hash = sha256(voice->second);
            const auto [target, added] = hashes.try_emplace(hash, "media/audio/voices/japanese/" + hash + ".wav");
            if (added)
                save(Json{{"path", target->second}, {"archive", archive}, {"member", original},
                          {"conversion", japanese_voice_conversion}, {"source_sha256", bank_hash}}, voice->second);
            catalog += base_path->second + '\t' + target->second + '\n';
            ++installed;
        }
    }
    require(plan.eof() && installed != 0, "Empty Japanese voice import plan");
    save(Json{{"path", japanese_catalog}, {"archive", "OS.FAT"}, {"member", "Japanese voice index"},
              {"conversion", japanese_catalog_conversion}}, bytes(catalog));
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
}
