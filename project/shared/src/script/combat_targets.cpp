#include "script/combat_targets.hpp"
#include "assets/resources.hpp"
#include "ui/combat_panel.hpp"
#include <bit>
#include <cmath>

namespace lifeline::script {
namespace {
unsigned pointer(float word){
    const float bytes=word*4;const double rounded=std::trunc(double(bytes+std::copysign(.5f,bytes)));
    if(!std::isfinite(rounded)||rounded<0||rounded>2147483647.||std::fmod(rounded,4))throw std::runtime_error("Invalid combat label pointer");return unsigned(rounded)/4;
}
unsigned read(const Program& p,const State& state,unsigned word){
    if(!state.data_contains(p,word))throw std::runtime_error("Combat label outside live script data");
    const auto i=state.data->find(word);return i==state.data->end()?p.word(word):std::bit_cast<unsigned>(i->second);
}
int integer(float value){
    if(!std::isfinite(value)||double(value)<-2147483648.||double(value)>2147483647.)throw std::runtime_error("Invalid combat HUD integer");
    return int(value);
}

std::string label_at(const Bytes& bytes,unsigned word){
    const auto offset=std::uint64_t(word)*4;
    if(offset>=bytes.size())throw std::runtime_error("Combat label outside regional script");
    const auto first=bytes.begin()+offset;
    const auto end=std::find(first,bytes.end(),0);
    if(end==bytes.end())throw std::runtime_error("Unterminated regional combat label");
    return {first,end};
}

struct RegionalTargetLabels {
    using Labels=CombatTargets::Labels;
    struct Table {std::array<Labels,2> labels;bool tutorial;};
    std::vector<Table> tables;
    std::vector<std::array<std::string,2>> names;

    explicit RegionalTargetLabels(const Resources& resources){
        // Word offsets of matching service 32774 tables on the supported discs.
        // Repeated encounters, including Complete Data, reuse these part sets.
        constexpr struct {const char* scene;unsigned english,japanese;} sources[]{
            {"002",144813,139001},
            {"002",164641,158824},
            {"004",184571,178637},
            {"015",154384,148558},
            {"017",187158,181327},
            {"020",151092,145268},
            {"033",156215,150391},
            {"1000",110305,104153},
        };
        std::string loaded_scene;
        std::array<Bytes,2> scripts;
        for(const auto& entry:sources){
            if(loaded_scene!=entry.scene){
                loaded_scene=entry.scene;
                const auto archive="teru/cs/cs"+loaded_scene+".a";
                const auto member="entry_"+loaded_scene+".cb";
                for(unsigned region=0;region<scripts.size();++region){
                    const auto* source=resources.regional_raw(archive,member,region!=0);
                    scripts[region]=source&&resources.asset_directory().file_exists(source->path)
                        ?resources.asset_directory().read(source->path):Bytes{};
                }
            }
            if(scripts[0].empty()||scripts[1].empty())continue;
            const std::array<unsigned,2> offsets{entry.english,entry.japanese};
            Table table{{},loaded_scene=="1000"};
            for(unsigned region=0;region<scripts.size();++region){
                const auto& bytes=scripts[region];
                if((std::uint64_t(offsets[region])+9)*4>bytes.size())
                    throw std::runtime_error("Regional combat label table outside program");
                for(unsigned i=0;i<9;++i){
                    const auto encoded=le32(bytes.data()+(offsets[region]+i)*4);
                    if(encoded)table.labels[region][i]=label_at(bytes,pointer(std::bit_cast<float>(encoded)));
                }
            }
            if(loaded_scene=="002"&&names.empty()){
                // The shared enemy-group setup substitutes these numbered
                // captions at runtime. Its first caption also has a full-width 1.
                constexpr std::array<std::array<unsigned,2>,4> captions{{
                    {144659,138843},{144696,138881},{144698,138884},{144700,138887}
                }};
                for(const auto& caption:captions)
                    names.push_back({label_at(scripts[0],caption[0]),label_at(scripts[1],caption[1])});
            }
            tables.push_back(std::move(table));
        }
    }

    Labels translate(const Labels& authored,bool japanese,bool tutorial)const{
        auto result=authored;
        for(const auto& table:tables){
            const auto& labels=table.labels[japanese];
            // Match the complete part layout. "head" and "body" have different
            // regional counterparts depending on the enemy.
            if(table.tutorial!=tutorial||!std::equal(authored.begin(),authored.begin()+8,labels.begin()))continue;
            std::copy_n(table.labels[!japanese].begin(),8,result.begin());
            if(authored[8]==labels[8])result[8]=table.labels[!japanese][8];
            break;
        }
        if(authored[8]&&result[8]==authored[8]){
            const auto name=std::find_if(names.begin(),names.end(),
                [&](const auto& pair){return *authored[8]==pair[japanese];});
            if(name!=names.end())result[8]=(*name)[!japanese];
        }
        return result;
    }
};
}
Bindings combat_target_bindings(CombatTargets& targets,CombatPanel* panel,const Resources* resources){
    Bindings b;
    b.emplace(860,Binding{3,0,[&targets,panel](const Invocation& c){
        const auto message=integer(c.arguments[0]);
        if(panel)return Reply{false,float(panel->message(message,integer(c.arguments[1]),integer(c.arguments[2]),c.state && c.state->flags[400]))};
        if(message!=32771)throw std::runtime_error("Combat HUD integer message not implemented: "+std::to_string(message));
        targets.select(integer(c.arguments[1]),integer(c.arguments[2]));return Reply{false,0.f};
    }});
    for(unsigned opcode:{861u,862u})b.emplace(opcode,Binding{3,0,[&targets,opcode](const Invocation& c){
        const auto message=integer(c.arguments[0]);
        if(message!=32772)throw std::runtime_error("Combat HUD pointer message not implemented: "+std::to_string(message));
        const int enemy=integer(c.arguments[1]);if(enemy<0)return Reply{false,0.f};
        if(!c.state)throw std::runtime_error("Combat update requires script state");
        // 104168 truncates the word offset; 104250 uses the byte-address
        // resolver, which rounds half away from zero before checking alignment.
        const auto signed_word=opcode==861?integer(c.arguments[2]):0;
        if(opcode==861 && signed_word<0)throw std::runtime_error("Negative combat update pointer");
        const auto word=opcode==861?unsigned(signed_word):pointer(c.arguments[2]);
        if(!c.state->data_contains(c.program,word,14))throw std::runtime_error("Combat update outside live script data");
        std::array<float,14> values;
        for(unsigned i=0;i<14;++i)values[i]=std::bit_cast<float>(read(c.program,*c.state,word+i));
        targets.update(enemy,values);return Reply{false,0.f};
    }});
    b.emplace(863,Binding{3,0,[&targets,resources,regional=std::shared_ptr<RegionalTargetLabels>{}](const Invocation& c) mutable {
        if(c.arguments[0]!=32774.f)throw std::runtime_error("Combat HUD message not implemented: "+std::to_string(c.arguments[0]));
        const float index=c.arguments[1];if(!std::isfinite(index)||index<0||index>=3)throw std::runtime_error("Combat label group outside 0..2");
        if(!c.state)throw std::runtime_error("Combat labels require script state");
        const auto table=pointer(c.arguments[2]);std::array<std::optional<unsigned>,9> words;
        // 104348 resolves the nine pointer values immediately. Text behind
        // those pointers remains live for subsequent selection messages.
        for(unsigned i=0;i<9;++i){const float value=std::bit_cast<float>(read(c.program,*c.state,table+i));if(value!=0)words[i]=pointer(value);}
        auto program=std::make_shared<Program>(c.program);State source;source.data=c.state->data;source.arrays=c.state->arrays;
        auto labels=[program,source=std::move(source),words]{
            CombatTargets::Labels out;
            for(unsigned i=0;i<9;++i)if(words[i]){
                std::string text;std::uint64_t byte=std::uint64_t(*words[i])*4;
                for(;;++byte){if(byte>2147483647u)throw std::runtime_error("Combat label string exceeds address space");const auto value=read(*program,source,unsigned(byte/4));const char ch=char((value>>(8*(byte%4)))&255);if(!ch)break;text+=ch;}
                out[i]=std::move(text);
            }
            return out;
        };
        labels(); // Validate before replacing the previous installed group.
        const bool japanese=c.program.voice_dialect(c.address)==ScriptDialect::japanese;
        CombatTargets::Translation translate;
        if(resources&&resources->japanese_scene(2)){
            if(!regional)regional=std::make_shared<RegionalTargetLabels>(*resources);
            translate=[regional,japanese,tutorial=c.program.name()=="entry_1000.cb"](const auto& authored){
                return regional->translate(authored,japanese,tutorial);
            };
        }
        targets.install(unsigned(index),std::move(labels),std::move(translate),japanese);
        return Reply{false,0.f};
    }});
    return b;
}
}
