#pragma once
#include "assets/asset_directory.hpp"
#include "assets/resource_cache.hpp"
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <set>
#include <tuple>

namespace lifeline {
struct ResourceFile {std::string conversion,path;std::shared_ptr<const Bytes> bytes;};
class Resources {
public:
    struct JapaneseScene {std::string archive,program,events;};
private:
    struct Group {bool complete=false;std::map<std::string,std::vector<ResourceFile>> members;bool loaded=false;unsigned lookup_slot=0,generation=0;};
    AssetDirectory assets_;
    ResourceCache cache_;
    std::map<std::string,Group> groups_;
    std::map<std::string,Group> japanese_groups_;
    std::map<int,JapaneseScene> japanese_scenes_;
    std::set<std::string> active_japanese_groups_;
    bool japanese_scene_resources_=false;
    using VoiceKey=std::tuple<std::string,std::string,unsigned>;
    std::optional<std::map<VoiceKey,std::string>> japanese_recordings_;
    unsigned next_request_=1;
    bool ready_=false;
    std::vector<std::map<std::string,unsigned>> checkpoints_;
    struct Generated {Bytes bytes;unsigned generation=0;};
    std::map<std::string,Generated> generated_;
    struct Addressed {unsigned base;std::weak_ptr<const Bytes> bytes;};
    std::vector<Addressed> addresses_;
    unsigned next_address_=65536;
    static std::string key(std::string);
    void read_catalog(const std::string& path,std::map<std::string,Group>& groups);
    void load_japanese_recordings();
public:
    explicit Resources(const AssetDirectory&);
    const AssetDirectory& asset_directory()const{return assets_;}
    Bytes read_raw(const std::string& archive,const std::string& member,bool original_japanese=false) const;
    const ResourceFile& installed_raw(const std::string& archive,const std::string& member,bool original_japanese=false) const;
    const std::vector<ResourceFile>* regional_files(const std::string& archive,const std::string& member,bool japanese) const;
    const ResourceFile* regional_raw(const std::string& archive,const std::string& member,bool japanese) const;
    bool has_japanese_recordings()const;
    const std::string* japanese_recording_path(const std::string& archive,const std::string& member,unsigned cue);
    std::shared_ptr<const Bytes> japanese_recording(const std::string& archive,const std::string& member,unsigned cue);
    const JapaneseScene* japanese_scene(int id)const;
    void japanese_scene_resources(bool enabled);
    unsigned load(const std::string& archive);
    void unload(const std::string& archive);
    void checkpoint();
    void restore_checkpoint();
    void store(const std::string& name,Bytes bytes);
    std::optional<Bytes> stored(const std::string& name)const;
    bool ready() const {return ready_;}
    bool loaded(const std::string& archive) const;
    unsigned address(const std::string& member);
    std::span<const unsigned char> addressed(unsigned address)const;
    const std::vector<ResourceFile>& files(const std::string& archive,const std::string& member) const;
    const std::vector<ResourceFile>& installed_files(const std::string& archive,const std::string& member) const;
    const ResourceFile& find_raw(const std::string& member) const;
    const std::vector<ResourceFile>& find_files(const std::string& member) const;
    const std::vector<ResourceFile>* find_loaded_files(const std::string& member,std::string* archive=nullptr) const;
    const std::vector<ResourceFile>* first_loaded_files(const std::string& member,std::string* archive=nullptr) const;
};
}
