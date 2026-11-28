#include "script/interface.hpp"
#include "assets/installed_paths.hpp"
#include "ui/title_layout.hpp"
#include "ui/input_prompts.hpp"
#include "ui/menu_text.hpp"
#include <cmath>
#include <algorithm>
#include <bit>

namespace lifeline::script {
namespace {
constexpr auto tutorial_program="entry_1000.cb";
constexpr auto tutorial_message_movie="ui/scenes/tutorial/msg.cf";
const char* tutorial_text_field(std::string_view movie){
    if(movie=="msg.cf")return "text_tu0";
    if(movie=="word.cf")return "text_w";
    if(movie=="nw_002.cf")return "text_N02";
    return nullptr;
}
std::uint32_t address(const Program& program,float value){
    if(!std::isfinite(value) || value<0 || std::floor(value)!=value || double(value)>=program.size())throw std::runtime_error("Invalid interface string address");
    return std::uint32_t(value);
}
std::string text(const Invocation& c,float value){
    if(!std::isfinite(value) || value<0 || double(value)>INT32_MAX)throw std::runtime_error("Invalid interface text address");
    std::string result;
    for(unsigned word=unsigned(std::trunc(value));;++word){
        if(c.state?!c.state->data_contains(c.program,word):word>=c.program.size())throw std::runtime_error("Unterminated interface script text");
        auto bits=word<c.program.size()?c.program.word(word):0;
        if(c.state){const auto it=c.state->data->find(word);if(it!=c.state->data->end())bits=std::bit_cast<unsigned>(it->second);}
        for(unsigned i=0;i<4;++i){const char ch=char(bits>>(i*8));if(!ch)return result;result+=ch;}
    }
}
std::string storage_message(const Invocation& c,const Interface::Instance& instance,std::string_view field,std::string content){
    constexpr std::string_view original="\n\n\n No save data present on memory card (8MB)\n(for PlayStation*2) in MEMORY CARD slot 1.";
    if(has_native_save_menu(c.program.name())&&instance.movie.name=="systemwindow.cf"&&field=="text_sys"&&content==original)
        return std::string(empty_save_message);
    return content;
}
std::string_view caption_prefix(std::string_view text,std::size_t bytes){
    if(bytes>=text.size())return text;
    // A partial line can be followed by another buffer in the same caption.
    // Keep Shift-JIS characters and CF style directives whole across the join.
    std::size_t end=0;
    while(end<bytes){
        const auto ch=static_cast<unsigned char>(text[end]);
        std::size_t width=1;
        if((ch>=0x81&&ch<=0x9f)||(ch>=0xe0&&ch<=0xfc))width=2;
        else if(ch=='@'){
            const auto directive=text.substr(end);
            width=directive.starts_with("@c")?10:directive.starts_with("@ph")||directive.starts_with("@pv")?5:4;
        }
        if(width>bytes-end)break;
        end+=width;
    }
    return text.substr(0,end);
}
}
Interface::TutorialText& Interface::tutorial_text(ScriptDialect dialect){
    if(!tutorial_messages_){
        const Program english(tutorial_program,resources_.asset_directory().read(installed::program(tutorial_program)));
        std::optional<Program> japanese;
        if(resources_.japanese_scene(1000))
            japanese.emplace(tutorial_program,resources_.read_raw("teru/cs/cs1000.a",tutorial_program,true),ScriptDialect::japanese);
        TutorialText catalog;
        // The two table walkers use the same lesson IDs, including the battle
        // exercises. Only the table and string addresses differ between discs.
        unsigned en=0x5f9e8/4,ja=0x59c28/4;
        for(unsigned row=0;row<74;++row,en+=2,ja+=2){
            const float id=std::bit_cast<float>(english.word(en));
            const auto en_address=address(english,std::bit_cast<float>(english.word(en+1)));
            TutorialMessage message{{english.string(en_address),{}},id==100};
            catalog.sources[0].emplace(en_address*4,row);
            if(japanese){
                if(id!=std::bit_cast<float>(japanese->word(ja)))throw std::runtime_error("Regional tutorial message IDs differ");
                const auto ja_address=address(*japanese,std::bit_cast<float>(japanese->word(ja+1)));
                message.original[1]=japanese->string(ja_address);
                catalog.sources[1].emplace(ja_address*4,row);
            }
            catalog.messages.push_back(std::move(message));
        }
        if(std::bit_cast<float>(english.word(en))!=-1||(japanese&&std::bit_cast<float>(japanese->word(ja))!=-1))
            throw std::runtime_error("Unexpected regional tutorial message table length");
        if(japanese){
            // Both lesson workers set text_N02 when they reveal the wine.
            constexpr unsigned english_wine=0x6b28c,japanese_wine=0x65284;
            const auto row=unsigned(catalog.messages.size());
            catalog.sources[0].emplace(english_wine,row);
            catalog.sources[1].emplace(japanese_wine,row);
            catalog.messages.push_back({{english.string(english_wine/4),japanese->string(japanese_wine/4)},false});
        }
        tutorial_messages_=std::move(catalog);
    }
    auto& catalog=*tutorial_messages_;
    if(catalog.dialect!=dialect){catalog.fragments.clear();catalog.dialect=dialect;}
    return catalog;
}
void Interface::observe_tutorial_write(const Invocation& c,unsigned destination,std::optional<unsigned> source,unsigned count){
    if(c.program.name()!=tutorial_program)return;
    auto& catalog=tutorial_text(c.program.dialect());
    const bool japanese=catalog.dialect==ScriptDialect::japanese;
    std::vector<TutorialFragment> copied;
    if(source){
        const auto& authored=catalog.sources[japanese];
        if(const auto line=authored.find(*source);line!=authored.end()){
            const auto length=unsigned(catalog.messages[line->second].original[japanese].size());
            copied.push_back({destination,std::min(length,count),line->second});
        }else{
            for(const auto& fragment:catalog.fragments){
                if(fragment.address<*source||fragment.address-*source>=count)continue;
                const auto offset=fragment.address-*source;
                copied.push_back({destination+offset,std::min(fragment.length,count-offset),fragment.lesson});
            }
        }
    }
    // The tutorial copies growing text prefixes into scratch buffers and can
    // concatenate several buffers. Follow their source IDs without changing
    // the script's reveal length, input waits, or timing.
    std::erase_if(catalog.fragments,[&](const auto& fragment){
        return fragment.address<destination+count&&destination<fragment.address+fragment.length;
    });
    catalog.fragments.insert(catalog.fragments.end(),copied.begin(),copied.end());
}
void Interface::set_text(const Invocation& c,Instance& instance,const std::string& field,unsigned byte_address,std::string content){
    const auto* tutorial_field=tutorial_text_field(instance.movie.name);
    if(!tutorial_field||field!=tutorial_field||c.program.name()!=tutorial_program){
        instance.player.text_content(field,storage_message(c,instance,field,std::move(content)));
        return;
    }
    auto& catalog=tutorial_text(c.program.dialect());
    const bool japanese=catalog.dialect==ScriptDialect::japanese;
    std::vector<TutorialFragment> parts;
    const auto& authored=catalog.sources[japanese];
    if(const auto line=authored.find(byte_address);line!=authored.end())
        parts.push_back({byte_address,unsigned(content.size()),line->second});
    else{
        for(const auto& fragment:catalog.fragments)
            if(fragment.address>=byte_address&&fragment.address-byte_address<content.size())parts.push_back(fragment);
        std::sort(parts.begin(),parts.end(),[](const auto& a,const auto& b){return a.address<b.address;});
    }
    auto& localized=instance.tutorial_caption.emplace();
    std::size_t cursor=0;
    for(const auto& part:parts){
        const auto offset=part.address-byte_address;
        const auto& line=catalog.messages[part.lesson];
        const auto& original=line.original[japanese];
        const auto length=std::min<std::size_t>(part.length,content.size()-offset);
        if(offset<cursor||!length||length>original.size()||content.compare(offset,length,original,0,length)!=0)continue;
        for(unsigned locale=0;locale<localized.size();++locale){
            auto& caption=localized[locale];
            caption.append(content,cursor,offset-cursor);
            std::string_view target=line.original[locale];
            // The SLUS table left this one notice in Japanese.
            if(locale==0&&line.repeated_failure)target="@ph28You seem to have made several mistakes.";
            if(locale==0&&target=="\x81\x40")target=" ";
            if(target.empty())target=original;
            caption.append(caption_prefix(target,target.size()*length/original.size()));
        }
        cursor=offset+length;
    }
    for(auto& caption:localized)caption.append(content,cursor);
    instance.player.text_content(field,localized[japanese_title_]);
}
Interface::Instance* Interface::get(float value){
    if(!std::isfinite(value) || value<0 || value>=slots_.size() || std::floor(value)!=value)throw std::runtime_error("Invalid interface slot");
    return slots_[unsigned(value)].get();
}
void Interface::pointer(Instance& instance,bool down){
    if(!instance.pointer)return;
    // 992/15dbd0 receives movie-local coordinates. Hit bounds use the
    // placement/part matrices (15e1d0), not the instance's screen projection.
    // Scripts click offscreen control buttons to start authored animations.
    instance.player.pointer((*instance.pointer)[0],(*instance.pointer)[1],down);
}
Bindings Interface::bindings(){
    Bindings result;
    result.emplace(save_menu_update_opcode,Binding{3,0,[this](const Invocation& c){
        for(float value:c.arguments)if(!std::isfinite(value)||value<0||value!=std::floor(value)||value>0x400000)throw std::runtime_error("Invalid save list argument");
        if(!has_native_save_menu(c.program.name()))throw std::runtime_error("Save list service called outside storage menu");
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{};
        if(instance->movie.name!="fileselecter.cf"||!c.state)throw std::runtime_error("Save list requires its storage panel");
        if(c.arguments[1]==1)instance->save_metadata=unsigned(c.arguments[2]);
        else if(c.arguments[2]>=3&&c.arguments[2]<save_slot_count+3)instance->save_list.select(unsigned(c.arguments[2])-3);
        else {instance->pointer=std::array{0.f,0.f};pointer(*instance,false);return Reply{};}
        const auto base=instance->save_metadata;
        const auto word=[&](unsigned address){
            if(!c.state->data_contains(c.program,address))throw std::runtime_error("Save list metadata is outside its allocation");
            const auto it=c.state->data->find(address);return it==c.state->data->end()?(address<c.program.size()?std::bit_cast<float>(c.program.word(address)):0.f):it->second;
        };
        if(base)for(unsigned row=0;row<save_visible_rows;++row){
            const unsigned record=base+(instance->save_list.first+row)*128;
            const auto suffix=std::to_string(row+1);
            instance->player.text_content("text_d"+suffix,text(c,word(record+1)));
            const bool valid=word(record)>0;
            const float fields[]{word(record+2),word(record+3),float(record+64),word(record+9),float(record+96),float(record+16),float(record+32)};
            for(unsigned field=0;field<7;++field)instance->player.text_content("text_dw"+suffix+"_"+std::to_string(field+1),valid?text(c,fields[field]):" ");
        }
        else for(unsigned row=1;row<=save_visible_rows;++row){
            const auto suffix=std::to_string(row);instance->player.text_content("text_d"+suffix," ");
            for(unsigned field=1;field<=7;++field)instance->player.text_content("text_dw"+suffix+"_"+std::to_string(field)," ");
        }
        for(unsigned row=0;row<save_visible_rows;++row){
            const auto value=instance->save_list.first+row+1;
            instance->player.set_text("save_label_"+std::to_string(row+1),"DATA "+std::string(value<10?"0":"")+std::to_string(value),16,16,{.2f,1.f,.95f,1.f},FlashTextAlignment::center);
        }
        constexpr float row_y[]{128,192,240,304};
        instance->pointer=std::array{100.f,row_y[instance->save_list.row()]};pointer(*instance,false);
        return Reply{};
    }});
    // 108bd0 reboots the Flash allocation pools, not the story or resources.
    result.emplace(999,Binding{0,0,[this](const Invocation&){
        for(auto& slot:slots_)slot.reset();++generation_;
        if(tutorial_messages_)tutorial_messages_->fragments.clear();
        if(reboot_)reboot_();return Reply{false,0.f};
    }});
    result.emplace(117,Binding{0,1,[this](const Invocation& c){
        enabled_=c.operands[0]!=0;
        // A display-off immediately following a fade-to-black freezes the
        // scene behind that black frame. Ordinary gameplay commonly keeps CF
        // display disabled and must continue rendering its 3D room.
        // Enabling CF display can precede the next room's actor/camera setup
        // by many ticks. Only its fade-in (125), not CF enable (117), releases
        // an existing black transition; otherwise those setup poses flash.
        if(!enabled_&&fade_.alpha>0&&fade_.step>0)scene_suspended_=true;
        return Reply{};
    }});
    result.emplace(159,Binding{0,0,[this](const Invocation&){return Reply{false,float(enabled_)};}});
    result.emplace(981,Binding{2,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        if(!std::isfinite(c.arguments[1]))throw std::runtime_error("Invalid interface loop flag");
        // 15e988 restarts the root timeline only when decoder +460 is 1.
        instance->player.looping(std::trunc(c.arguments[1])==1.f);return Reply{false,1.f};
    }});
    result.emplace(982,Binding{1,0,[this](const Invocation& c){
        const auto name=c.program.string(address(c.program,c.arguments[0]));
        for(unsigned i=0;i<slots_.size();++i)if(!slots_[i]){
            // 1588d0 calls 1c6e50, which returns the first matching archive
            // slot. Shared/room CF names can coexist with different contents.
            const auto* files=resources_.first_loaded_files(name);
            if(!files)throw std::runtime_error("Resource member is not loaded: "+name);
            if(files->size()!=1||files->front().conversion!="raw")throw std::runtime_error("Interface requires one authored CF resource: "+name);
            auto instance=std::make_unique<Instance>(files->front(),name);
            if(name=="tit_load.cf"){
                prepare_title_prompt(instance->movie,FlashMovie(resources_.read_raw("/archive/teru/a/1004.a","systemwindow.cf"),"systemwindow.cf"));
                title_selection_.reset();
                prepare_title_exit_art(instance->movie);
                prepare_japanese_title_art(instance->movie,resources_.asset_directory());
                instance->movie.japanese_title=japanese_title_;
            }
            if(name=="display2.cf"||name=="inputinfo.cf"){
                const FlashMovie font(resources_.asset_directory().read(tutorial_message_movie),"msg.cf");
                if(name=="inputinfo.cf")prepare_navigation_prompt(instance->movie,font);
                else prepare_continue_prompt(instance->movie,font);
            }
            if(tutorial_text_field(name)&&c.program.name()==tutorial_program&&resources_.japanese_scene(1000)){
                const bool japanese=c.program.dialect()==ScriptDialect::japanese;
                const FlashMovie alternate(japanese?resources_.asset_directory().read("ui/scenes/tutorial/"+name):
                    resources_.read_raw("teru/a/1000.a",name,true),name);
                prepare_tutorial_message_fonts(instance->movie,alternate,japanese);
            }
            if(has_japanese_menu(name)&&Font::installed(resources_.asset_directory())){
                if(!menu_font_)menu_font_.emplace(resources_.asset_directory());
                prepare_japanese_menu(instance->movie,*menu_font_);
                instance->movie.japanese_menu=japanese_title_;
            }
            if(name=="fileselecter.cf"){
                // The four DATA headings are baked images, not text fields.
                // Reuse their exact placements with the menu's own font atlas;
                // no texture uploads or CF reconstruction while scrolling.
                constexpr unsigned headings[]{8,10,14,19};
                for(unsigned row=0;row<save_visible_rows;++row){
                    const auto id=headings[row];const auto bounds=instance->movie.shapes.at(id).bounds;
                    FlashText label;label.variable="save_label_"+std::to_string(row+1);
                    label.font=instance->movie.texts.at(20).font;label.bounds={bounds.x,bounds.y,bounds.z-bounds.x,bounds.w-bounds.y};
                    instance->movie.shapes.erase(id);instance->movie.texts.emplace(id,std::move(label));
                }
            }
            instance->generation=++generation_;
            slots_[i]=std::move(instance);return Reply{false,float(i)};
        }
        return Reply{false,-1.f};
    }});
    for(unsigned opcode:{983u,984u,985u})result.emplace(opcode,Binding{1,0,[this,opcode](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        instance->state=opcode==983?2:opcode==984?4:3;
        if(opcode==985)instance->player.rewind_stopped();
        return Reply{false,1.f};
    }});
    result.emplace(986,Binding{1,0,[this](const Invocation& c){
        if(!get(c.arguments[0]))return Reply{false,0.f};slots_[unsigned(c.arguments[0])].reset();return Reply{false,1.f};
    }});
    result.emplace(987,Binding{0,0,[this](const Invocation&){for(auto& slot:slots_)slot.reset();return Reply{false,1.f};}});
    result.emplace(988,Binding{2,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        // 108178..1081f4 calls 15b030 for 0/1/2. That helper changes
        // projection only for mode 2; the 0/1 calls leave it unchanged.
        if(c.arguments[1]==2)instance->projection=2;
        else if(!std::isfinite(c.arguments[1]))throw std::runtime_error("Invalid interface projection");
        // 1081d8 ignores other selectors, including the datapad's 3. Its
        // constructor retains the default world-space projection (zero).
        return Reply{false,1.f};
    }});
    result.emplace(989,Binding{4,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        for(unsigned i=1;i<4;++i)if(!std::isfinite(c.arguments[i]))throw std::runtime_error("Invalid interface position");
        instance->position={c.arguments[1],c.arguments[2],c.arguments[3],1};return Reply{false,1.f};
    }});
    for(const auto opcode:{990u,991u})result.emplace(opcode,Binding{4,0,[this,opcode](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        for(unsigned i=1;i<4;++i)if(!std::isfinite(c.arguments[i]))throw std::runtime_error("Invalid interface transform");
        (opcode==990?instance->rotation:instance->scale)={c.arguments[1],c.arguments[2],c.arguments[3],0};return Reply{false,1.f};
    }});
    result.emplace(125,Binding{5,0,[this](const Invocation& c){
        for(float value:c.arguments)if(!std::isfinite(value))throw std::runtime_error("Invalid screen fade");
        const float seconds=c.arguments[0];
        fade_.alpha=seconds<=0?128.f:1.f;fade_.step=seconds==0?128.f:128.f/(seconds*60.f);
        if(seconds<0)scene_suspended_=false;
        for(unsigned i=0;i<4;++i)fade_.rectangle[i]=std::trunc(c.arguments[i+1]);
        return Reply{false,0.f};
    }});
    result.emplace(997,Binding{2,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        if(!std::isfinite(c.arguments[1]) || double(c.arguments[1])<INT32_MIN || double(c.arguments[1])>INT32_MAX)throw std::runtime_error("Invalid interface drawing order");
        // 108a78 -> 158810 stores +1a4; 15d4dc submits this drawing band.
        instance->draw_order=int(std::trunc(c.arguments[1]));return Reply{false,1.f};
    }});
    result.emplace(993,Binding{2,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        if(!std::isfinite(c.arguments[1]) || c.arguments[1]<0 || c.arguments[1]>=24)throw std::runtime_error("Invalid interface callback worker");
        const unsigned worker=unsigned(std::trunc(c.arguments[1])),slot=unsigned(c.arguments[0]);
        if(worker>=24)throw std::runtime_error("Invalid interface callback worker");
        instance->player.on_event([this,worker,slot](unsigned kind,int value){
            if(!message_)throw std::runtime_error("Interface callback has no script message sink");
            message_(worker,{std::int32_t(kind),std::int32_t(slot),value});
        });return Reply{false,1.f};
    }});
    result.emplace(994,Binding{3,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        const auto field=text(c,c.arguments[1]);
        auto content=text(c,c.arguments[2]);
        set_text(c,*instance,field,unsigned(c.arguments[2])*4,std::move(content));
        return Reply{false,1.f};
    }});
    result.emplace(992,Binding{4,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        if(!std::isfinite(c.arguments[1]))throw std::runtime_error("Invalid interface input mode");
        const auto mode=std::trunc(c.arguments[1]);if(mode!=0 && mode!=1)return Reply{false,1.f};
        if(!std::isfinite(c.arguments[2]) || !std::isfinite(c.arguments[3]))throw std::runtime_error("Invalid interface pointer position");
        instance->pointer=std::array{c.arguments[2],c.arguments[3]};pointer(*instance,false);
        if(mode==1)pointer(*instance,true);
        // 15dbd0 restores hover mode after injecting the press. The next
        // interface update releases it and keeps tracking animated hit bounds.
        return Reply{false,1.f};
    }});
    result.emplace(996,Binding{6,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        for(unsigned i=2;i<6;++i)if(!std::isfinite(c.arguments[i]))throw std::runtime_error("Invalid interface text color");
        instance->player.text_color(text(c,c.arguments[1]),{c.arguments[2],c.arguments[3],c.arguments[4],c.arguments[5]});return Reply{false,1.f};
    }});
    result.emplace(995,Binding{4,0,[this](const Invocation& c){
        auto* instance=get(c.arguments[0]);if(!instance)return Reply{false,0.f};
        for(unsigned i=2;i<4;++i)if(!std::isfinite(c.arguments[i]) || double(c.arguments[i])<INT32_MIN || double(c.arguments[i])>INT32_MAX)throw std::runtime_error("Invalid interface text property");
        const int selector=int(std::trunc(c.arguments[2])),value=int(std::trunc(c.arguments[3]));
        const auto name=text(c,c.arguments[1]);
        if(selector==2){
            // Unlike 994, selector 2 receives a byte pointer, not a word index.
            if(value<0)throw std::runtime_error("Invalid interface text pointer");
            std::string content;
            if(value){
                // Read from the addressed byte, including unaligned strings.
                for(unsigned at=unsigned(value);;++at){
                    const unsigned index=at/4;
                    if(c.state?!c.state->data_contains(c.program,index):index>=c.program.size())throw std::runtime_error("Unterminated interface text pointer");
                    auto bits=index<c.program.size()?c.program.word(index):0;
                    if(c.state){const auto it=c.state->data->find(index);if(it!=c.state->data->end())bits=std::bit_cast<unsigned>(it->second);}
                    const char ch=char(bits>>((at%4)*8));if(!ch)break;content+=ch;
                }
            }
            set_text(c,*instance,name,unsigned(value),std::move(content));
        }else instance->player.text_property(name,selector,value);
        return Reply{false,1.f};
    }});
    result.emplace(998,Binding{1,0,[this](const Invocation& c){
        const auto* instance=get(c.arguments[0]);
        // 108b38 reads the timeline state at +198, not loader mode +464.
        return Reply{false,instance?float(instance->player.playback_state()):-1.f};
    }});
    return result;
}
void Interface::append_background(StaticModel& model,const SceneCamera& camera)const{
    // Destination-alpha effects must read preceding CF bands in the same
    // framebuffer, rather than an independently cleared scene texture.
    const auto forward=math::normalize_xyz(camera.target+camera.eye*(-1));
    const auto base_right=math::normalize_xyz(math::cross_xyz(forward,camera.up));
    const auto right=base_right*(camera.mirror_horizontal?-1.f:1.f),up=math::cross_xyz(base_right,forward);
    const float depth=std::max(1.f,camera.near_plane*2),scale=depth/camera.focal_pixels;
    for(const auto& command:compose(Layer::background)){
        const auto& instance=*slots_[command.slot];if(instance.draw_order>=4)continue;
        const auto& draw=command.geometry;
        const auto texture=unsigned(model.textures.size());
        model.textures.push_back(draw.textured?instance.movie.textures.at(draw.texture):AssetImage{"CF fill",1,1,Bytes{255,255,255,255}});
        ModelMesh mesh;mesh.texture=texture;mesh.background=true;mesh.depth_test=mesh.depth_write=false;mesh.linear_filter=true;mesh.fog_mode=0;
        for(const auto& v:draw.vertices)mesh.vertices.push_back({camera.eye+forward*depth+right*((v.x-320)*scale)+up*((224-v.y)*scale),{},v.color,v.u,v.v});
        for(auto index:draw.indices)mesh.indices.push_back(unsigned(index));
        model.meshes.push_back(std::move(mesh));
    }
}
void Interface::append_world(StaticModel& model)const{
    if(!enabled_)return;
    std::vector<const Instance*> instances;
    for(const auto& slot:slots_)if(slot&&slot->state!=3&&slot->projection==0)instances.push_back(slot.get());
    std::stable_sort(instances.begin(),instances.end(),[](const auto* a,const auto* b){return a->draw_order<b->draw_order;});
    for(const auto* instance:instances){
        // 15ce20..15d4dc: translation, X/Y/Z rotations, then local scale.
        const auto& r=instance->rotation;
        auto rx=math::identity(),ry=rx,rz=rx,scale=rx;
        rx.columns[1]={0,std::cos(r.x),std::sin(r.x),0};rx.columns[2]={0,-std::sin(r.x),std::cos(r.x),0};
        ry.columns[0]={std::cos(r.y),0,-std::sin(r.y),0};ry.columns[2]={std::sin(r.y),0,std::cos(r.y),0};
        rz.columns[0]={std::cos(r.z),std::sin(r.z),0,0};rz.columns[1]={-std::sin(r.z),std::cos(r.z),0,0};
        scale.columns[0].x=instance->scale.x;scale.columns[1].y=instance->scale.y;scale.columns[2].z=instance->scale.z;
        auto transform=math::multiply(math::multiply(math::multiply(rx,ry),rz),scale);transform.columns[3]=instance->position;
        std::map<unsigned,unsigned> textures;
        for(const auto& [id,image]:instance->movie.textures){textures[id]=unsigned(model.textures.size());model.textures.push_back(image);}
        const auto white=unsigned(model.textures.size()),node=model.nodes++;
        model.textures.push_back({"Interface solid fill",1,1,Bytes{255,255,255,255}});
        auto draws=instance->player.compose();
        if(title_extended_)extend_title_layout(instance->movie,draws,title_quit_selected_);
        for(const auto& draw:draws){
            ModelMesh mesh;mesh.node=node;mesh.texture=draw.textured?textures.at(draw.texture):white;mesh.depth_write=false;
            for(const auto& v:draw.vertices)mesh.vertices.push_back({math::transform(transform,{v.x,v.y,0,1}),{},v.color,v.u,v.v});
            for(const auto index:draw.indices){if(index<0||std::size_t(index)>=mesh.vertices.size())throw std::runtime_error("Invalid world interface index");mesh.indices.push_back(unsigned(index));}
            model.meshes.push_back(std::move(mesh));
        }
    }
}
void Interface::japanese_title(bool value){
    if(japanese_title_==value)return;
    japanese_title_=value;
    for(auto& slot:slots_)if(slot){
        if(slot->movie.name=="tit_load.cf")slot->movie.japanese_title=value;
        if(slot->movie.japanese_menu_font)slot->movie.japanese_menu=value;
        if(slot->tutorial_caption)slot->player.text_content(tutorial_text_field(slot->movie.name),(*slot->tutorial_caption)[value]);
    }
}
void Interface::advance(){
    for(auto& slot:slots_)if(slot && slot->state==2){slot->player.advance();pointer(*slot,false);}
    // Opcode 125 calls 1ce980 with hold=0. Completed positive fades therefore
    // deactivate; loading and room transitions rely on that behavior.
    if(fade_.alpha>0){fade_.alpha+=fade_.step;const auto rounded=std::nearbyint(fade_.alpha);if(rounded>128||rounded<=0)fade_.alpha=0;}
}
std::vector<Interface::Draw> Interface::compose(Layer layer) const {
    std::vector<Draw> result;if(!enabled_)return result;
    for(unsigned i=0;i<slots_.size();++i){const auto& slot=slots_[i];if(!slot || slot->state==3)continue;
        if(slot->projection==0)continue; // Submitted with scene geometry.
        if(slot->projection!=2)throw std::runtime_error("Interface requires an implemented projection before rendering");
        if((layer==Layer::background&&slot->draw_order>=4)||(layer==Layer::foreground&&slot->draw_order<4))continue;
        auto draws=slot->player.compose();
        if(title_extended_)extend_title_layout(slot->movie,draws,title_quit_selected_);
        for(auto draw:draws){
            // 15d5a8's screen projection applies scale and translation but
            // does not read the rotation used by the other projections.
            for(auto& vertex:draw.vertices){vertex.x=vertex.x*slot->scale.x+slot->position.x+320;vertex.y=vertex.y*slot->scale.y+slot->position.y+224;}
            result.push_back({i,std::move(draw)});
        }
    }
    std::stable_sort(result.begin(),result.end(),[this](const Draw& a,const Draw& b){return slots_[a.slot]->draw_order<slots_[b.slot]->draw_order;});
    return result;
}
}
