#include "japanese_commands.hpp"
#include "converters.hpp"
#include <array>
#include <set>
#include <sstream>

namespace lifeline::setup {
namespace {
constexpr auto model_identity = "Jpn.JPN.models.mike.1600.2.full.v2.0.0";
constexpr auto model_archive = "/archive/teru/cs.a";
constexpr auto model_member = "asrlanguage.lng";
constexpr auto vocabulary_header = "LIFELINE_SPEECH_VOCABULARY\t1\nid\tkind\ttext\n";

std::string fold_ascii(std::string text) {
    for (auto &c : text)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return text;
}
using PhraseRoles = std::set<std::uint32_t>;
struct Grammar {
    std::map<std::string, PhraseRoles> phrases;
    std::array<Bytes, 2> rules;
};
Grammar grammar(View data, bool japanese) {
    require(u32(data, 0) == 0x20504756 && u32(data, 4) == 0x30302e32, "Unsupported command grammar");
    const auto count = u32(data, 8), bid = u32(data, 12);
    require(count && count <= 1024 && bid >= 16 + count * 16 && bid < data.size(), "Invalid command grammar extent");
    const auto isolated = std::uint64_t(bid) + u32(data, std::size_t(bid) + 12);
    require(isolated <= data.size() &&
            u32(data, bid) == 0x20444942 && u32(data, std::size_t(bid) + 4) == 0x30302e31 &&
            u32(data, std::size_t(isolated)) == 0x5f444942 && u32(data, std::size_t(isolated) + 4) == 0x204f5349,
            "Invalid command grammar rules");
    Grammar result;
    for (unsigned section = 0; section < 2; ++section) {
        const auto offset = std::size_t(section == 0 ? bid : isolated);
        const auto rows = u32(data, offset + 8);
        require(rows <= 1024, "Invalid command rule count");
        const auto rules = slice(data, offset + 16, rows * 24);
        result.rules[section].assign(rules.begin(), rules.end());
    }
    for (unsigned i = 0; i < count; ++i) {
        const auto offset = 16 + i * 16;
        const auto flags = u32(data, offset), position = u32(data, offset + 8);
        const auto extent = (u32(data, offset + 4) & 65535) * 8;
        require((flags & 65535) < 8 && position >= 16 + count * 16 && position < bid && extent <= bid - position,
                "Invalid command phrase");
        if (!extent) continue;
        const auto text = fold_ascii(japanese ? decode_sjis(slice(data, position, extent)) :
                                             fixed_string(data, position, extent));
        if (!text.empty()) result.phrases[text].insert(flags);
    }
    return result;
}

struct Word { bool control; std::string text; };
std::vector<Word> vocabulary(View data) {
    std::string text(data.begin(), data.end());
    require(text.starts_with(vocabulary_header), "Invalid command vocabulary");
    std::istringstream input(text.substr(std::char_traits<char>::length(vocabulary_header)));
    std::vector<Word> words;
    std::string row;
    while (std::getline(input, row)) {
        const auto first = row.find('\t'), second = row.find('\t', first + 1);
        require(first != std::string::npos && second != std::string::npos &&
                row.substr(0, first) == std::to_string(words.size()), "Invalid command word ID");
        const auto kind = row.substr(first + 1, second - first - 1);
        require(kind == "spoken" || kind == "control", "Invalid command word kind");
        words.push_back({kind == "control", row.substr(second + 1)});
    }
    require(!words.empty(), "Empty command vocabulary");
    return words;
}

// Use the base game's parser to dispatch translated acoustic labels. A row
// can be translated only when its complete authored category/ID binding is
// the same and the ordered command rules match in both regional grammars.
// Exclude ambiguous multi-role phrases and require coverage of every base
// role reachable from the installed base vocabulary before enabling a pair.
Bytes canonical_vocabulary(const Grammar &english, const Grammar &japanese,
                           const std::vector<Word> &base, const std::vector<Word> &translated) {
    if (english.rules != japanese.rules) return {};
    std::map<PhraseRoles, std::string> labels;
    for (const auto &word : base) {
        if (word.control) continue;
        auto label = fold_ascii(word.text);
        if (label == "washroom") label = "bathroom"; // Same canonical alias as SpeechVocabulary.
        const auto role = english.phrases.find(label);
        if (role == english.phrases.end()) continue;
        if (role->second.size() != 1) return {};
        labels.try_emplace(role->second, std::move(label));
    }
    if (labels.empty()) return {};
    std::set<PhraseRoles> covered;
    std::string output = vocabulary_header;
    for (std::size_t id = 0; id < translated.size(); ++id) {
        const auto &word = translated[id];
        output += std::to_string(id) + '\t';
        if (word.control) {
            output += "control\t" + word.text + '\n';
            continue;
        }
        const auto role = japanese.phrases.find(fold_ascii(word.text));
        const auto label = role == japanese.phrases.end() ? labels.end() : labels.find(role->second);
        if (label == labels.end()) {
            // Preserve CTX word indices and allow the authored pronunciation
            // as a rejection candidate for unsupported Japanese speech.
            output += "control\t...\n";
        } else {
            covered.insert(label->first);
            output += "spoken\t" + label->second + '\n';
        }
    }
    return covered.size() == labels.size() ? bytes(output) : Bytes{};
}
}

bool japanese_command_asset(const Json &record) {
    return record.value("conversion", "").starts_with("japanese-command-");
}

void install_japanese_commands(Disc &disc, const fs::path &data, const InstalledFiles &base,
                               const SaveCommandAsset &save, const Report &report) {
    const auto language_archive = archive_members(disc.file(model_archive));
    const auto &language = language_archive.at(model_member);
    require(sha256(language) == "574852e158544613f00703547cbef194f2eeca47c881a00b703981f631bfbf3f",
            "Unsupported Japanese command acoustic model revision");
    std::map<std::string, std::map<std::string, std::string>> groups;
    std::map<std::string, std::string> hashes;
    for (const auto &[path, record] : base) {
        if (!path.starts_with("speech/contexts/")) continue;
        groups[record.at("archive").get<std::string>()].emplace(record.at("member").get<std::string>(), path);
        hashes.try_emplace(record.at("sha256").get<std::string>(), path);
    }
    const auto store = [&](const Bytes &blob, const std::string &archive, const std::string &member,
                           const std::string &conversion, const char *extension) {
        const auto hash = sha256(blob);
        const auto [file, added] = hashes.try_emplace(hash, "speech/japanese/blobs/" + hash + extension);
        if (added) save(Json{{"path", file->second}, {"archive", archive}, {"member", member},
                             {"conversion", conversion}}, blob);
        return file->second;
    };
    std::string index = std::string(command_catalog_header) + '\n';
    std::string audited_inputs;
    for (const auto &[archive, members] : groups) {
        report.checkpoint();
        if (!archive.ends_with(".a") || !disc.files().contains(archive)) continue;
        const auto japanese = archive_members(disc.file(archive));
        for (const auto &[member, path] : members) {
            if (!member.ends_with(".ctx") || !japanese.contains(member)) continue;
            const auto &context = japanese.at(member);
            if (context.size() < 0xb8 || u32(context, 0) != 6 ||
                fixed_string(context, 8, 128) != model_identity) continue;
            const auto extent = u32(context, 4);
            require(extent >= 0xb8 && extent <= context.size(), "Invalid Japanese command context extent");
            const auto stem = member.substr(0, member.size() - 4);
            const auto words = stem + ".wrd";
            auto vgp = stem + ".vgp";
            if (!members.contains(vgp) && stem.starts_with("ai_")) vgp = "os_" + stem.substr(3) + ".vgp";
            if (!members.contains(words) || !members.contains(vgp) ||
                !japanese.contains(words) || !japanese.contains(vgp)) continue;
            const auto &base_words = members.at(words);
            const auto &base_grammar = members.at(vgp);
            auto original = grammar(read_file(safe_path(data, base_grammar)), false);
            auto translated = grammar(japanese.at(vgp), true);
            if (original.rules != translated.rules) continue;
            const auto vocabulary_bytes = convert_member("speech-vocabulary-v1", japanese.at(words), Json{});
            const auto jp_words = vocabulary(vocabulary_bytes);
            require(jp_words.size() == u32(context, 0x9c), "Japanese context and vocabulary count differ");
            auto canonical = canonical_vocabulary(original, translated, vocabulary(read_file(safe_path(data, base_words))), jp_words);
            if (canonical.empty()) continue;
            const Bytes model(context.begin(), context.begin() + extent);
            const auto context_path = store(model, archive, member, "japanese-command-context-v1", ".ctx");
            const auto word_path = store(canonical, archive, words, "japanese-command-vocabulary-v1", ".tsv");
            index += path + '\t' + base_words + '\t' + base_grammar + '\t' + context_path + '\t' + word_path + '\n';
            audited_inputs += archive + '\t' + member + '\t' + words + '\t' + vgp + '\t' +
                              sha256(context) + '\t' + sha256(japanese.at(words)) + '\t' +
                              sha256(japanese.at(vgp)) + '\n';
        }
    }
    // Bind WRD word positions to the audited pronunciation data. A changed
    // vocabulary can retain identical semantic coverage while reordering rows.
    require(sha256(bytes(audited_inputs)) == "611e41ca36b04be81c25921f98eefe997ce5dd0c23e18e4407ec68cdbebd1dc6",
            "Japanese command resources differ from the supported disc revision");
    save(Json{{"path", command_acoustics}, {"archive", model_archive}, {"member", model_member},
              {"conversion", "japanese-command-acoustics-v1"}}, language);
    save(Json{{"path", command_catalog}, {"archive", model_archive}, {"member", "Japanese command index"},
              {"conversion", "japanese-command-catalog-v1"}}, bytes(index));
}

std::size_t verify_japanese_commands(const fs::path &data, const InstalledFiles &files) {
    if (!files.contains(command_catalog)) {
        require(std::none_of(files.begin(), files.end(), [](const auto &file) { return japanese_command_asset(file.second); }),
                "Missing Japanese command catalog");
        return 0;
    }
    require(files.contains(command_acoustics), "Missing Japanese command acoustic model");
    std::ifstream input(safe_path(data, command_catalog), std::ios::binary);
    std::string row;
    require(bool(std::getline(input, row)) && row == command_catalog_header, "Invalid Japanese command catalog header");
    std::set<std::array<std::string, 3>> seen;
    while (std::getline(input, row)) {
        std::istringstream fields(row);
        std::array<std::string, 5> paths;
        for (auto &path : paths)
            require(bool(std::getline(fields, path, '\t')) && path.starts_with("speech/") && files.contains(path),
                    "Invalid Japanese command asset reference");
        require(fields.eof() && seen.insert({paths[0], paths[1], paths[2]}).second, "Duplicate or invalid Japanese command context");
    }
    require(input.eof() && !seen.empty(), "Empty or unreadable Japanese command catalog");
    return seen.size();
}
}
