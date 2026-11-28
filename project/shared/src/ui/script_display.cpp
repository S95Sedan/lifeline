#include "ui/script_display.hpp"
#include "script/interface.hpp"
#include "game/effects/effects.hpp"
#include "ui/combat_panel.hpp"
#include "ui/control_panel.hpp"
#include "ui/inventory_panel.hpp"
#include "ui/world_overlay.hpp"
#include "ui/geometry_batch.hpp"
#include <SDL3/SDL.h>

namespace lifeline {
namespace {
void check(bool value){if(!value)throw std::runtime_error(std::string("Script interface renderer: ")+SDL_GetError());}
using Texture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;

bool tutorial_backdrop(const script::Interface::Instance& instance,const FlashDraw& draw){
    if(instance.movie.name!="bg01.cf"||!draw.textured||draw.vertices.size()!=4)return false;
    const auto& v=draw.vertices;
    return v[0].x==0&&v[0].y==0&&v[1].x==640&&v[1].y==0&&
           v[2].x==640&&v[2].y==448&&v[3].x==0&&v[3].y==448;
}
void render_tutorial_backdrop(SDL_Renderer* renderer,SDL_Texture* texture,const FlashDraw& draw){
    WorldOverlayViewport viewport(renderer);
    // Cover the last output pixel even when floating point rounds a screen
    // edge just below its integer coordinate in the software rasterizer.
    const float sides=viewport.x>0?(viewport.x+1)/viewport.scale:0;
    const float ends=viewport.y>0?(viewport.y+1)/viewport.scale:0;
    // Repeat the outside texels of the full-screen CF quad into the margins.
    // Keep the original fold, logo and animated layer at their authored scale.
    const std::array xs{-sides,0.f,640.f,640.f+sides};
    const std::array ys{-ends,0.f,448.f,448.f+ends};
    constexpr unsigned corners[2][2]{{0,1},{3,2}};
    float width=0,height=0;
    check(SDL_GetTextureSize(texture,&width,&height));
    GeometryBatch geometry(renderer);
    for(unsigned y=0;y<3;++y)for(unsigned x=0;x<3;++x){
        if(xs[x]==xs[x+1]||ys[y]==ys[y+1])continue;
        FlashDraw tile{true,draw.texture,{}, {0,1,2,0,2,3}};
        for(const auto& corner:std::array<std::array<unsigned,2>,4>{{{0,0},{1,0},{1,1},{0,1}}}){
            const auto cx=x+corner[0],cy=y+corner[1];
            auto v=draw.vertices[corners[cy>=2][cx>=2]];
            v.x=xs[cx];v.y=ys[cy];
            if(x==0)v.u=corner[0]/width;
            if(x==2)v.u=1.f-(1-corner[0])/width;
            if(y==0)v.v=corner[1]/height;
            if(y==2)v.v=1.f-(1-corner[1])/height;
            tile.vertices.push_back(v);
        }
        geometry.append(texture,tile,[&](const FlashVertex& v){return viewport.point(v.x,v.y);});
    }
    geometry.flush();
}
}
struct ScriptInterfaceDisplay::Impl {
    struct Slot {std::uint64_t generation=0;std::map<unsigned,Texture> textures;};
    SDL_Renderer* renderer;
    const script::Interface& interface;
    std::array<Slot,12> slots;
    std::array<Slot,7> combat;
    std::uint64_t combat_generation=0;
    Slot control;
    std::array<std::array<Slot,3>,2> inventory;
    std::map<std::shared_ptr<const script::Effects::Display>,Slot> loading;
    Impl(SDL_Renderer* renderer,const script::Interface& interface):renderer(renderer),interface(interface){}
    void render(ScriptInterfaceDisplay::Layer layer){
        for(unsigned i=0;i<slots.size();++i){auto& slot=slots[i];const auto* instance=interface.instance(i);
            if(!instance){slot.textures.clear();slot.generation=0;continue;}
            if(slot.generation==instance->generation)continue;
            slot.textures.clear();
            for(const auto& [id,image]:instance->movie.textures){
                Texture texture(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,int(image.width),int(image.height)),SDL_DestroyTexture);check(bool(texture));
                check(SDL_UpdateTexture(texture.get(),nullptr,image.rgba.data(),int(image.width*4)));
                check(SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND));
                check(SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_LINEAR));
                slot.textures.emplace(id,std::move(texture));
            }
            slot.generation=instance->generation;
        }
        const auto band=layer==ScriptInterfaceDisplay::Layer::background?script::Interface::Layer::background:layer==ScriptInterfaceDisplay::Layer::foreground?script::Interface::Layer::foreground:script::Interface::Layer::all;
        GeometryBatch geometry(renderer);
        for(const auto& command:interface.compose(band)){
            const auto& draw=command.geometry;
            auto* texture=draw.textured?slots[command.slot].textures.at(draw.texture).get():nullptr;
            if(tutorial_backdrop(*interface.instance(command.slot),draw)){
                geometry.flush();
                render_tutorial_backdrop(renderer,texture,draw);
            }else geometry.append(texture,draw);
        }
        geometry.flush();
    }
};
ScriptInterfaceDisplay::ScriptInterfaceDisplay(SDL_Renderer* renderer,const script::Interface& interface):impl_(std::make_unique<Impl>(renderer,interface)){}
ScriptInterfaceDisplay::~ScriptInterfaceDisplay()=default;
void ScriptInterfaceDisplay::render(Layer layer){impl_->render(layer);}
void ScriptInterfaceDisplay::render_effects(const script::Effects& effects){
    const auto procedural=effects.procedural_displays(true);
    if(!procedural.empty()){
        // Globe lines are already projected beyond 640x448. Draw their existing
        // geometry into the full target instead of clipping at the HUD viewport.
        auto* renderer=impl_->renderer;int logical_w=0,logical_h=0,width=0,height=0;SDL_RendererLogicalPresentation mode;
        check(SDL_GetRenderLogicalPresentation(renderer,&logical_w,&logical_h,&mode));
        if(auto* target=SDL_GetRenderTarget(renderer)){float w=0,h=0;check(SDL_GetTextureSize(target,&w,&h));width=int(w);height=int(h);}
        else check(SDL_GetRenderOutputSize(renderer,&width,&height));
        const float scale=std::min(float(width)/640,float(height)/448),ox=(width-640*scale)*.5f,oy=(height-448*scale)*.5f;
        check(SDL_SetRenderLogicalPresentation(renderer,width,height,SDL_LOGICAL_PRESENTATION_DISABLED));
        for(const auto& draw:procedural){std::vector<SDL_Vertex> vertices;for(const auto& v:draw.vertices)vertices.push_back({{v.x*scale+ox,v.y*scale+oy},{v.color.x,v.color.y,v.color.z,v.color.w},{v.u,v.v}});check(SDL_RenderGeometry(renderer,nullptr,vertices.data(),int(vertices.size()),draw.indices.data(),int(draw.indices.size())));}
        check(SDL_SetRenderLogicalPresentation(renderer,logical_w,logical_h,mode));
    }
    const auto displays=effects.displays();
    std::erase_if(impl_->loading,[&](const auto& item){return std::find(displays.begin(),displays.end(),item.first)==displays.end();});
    for(const auto& display:displays){auto [it,created]=impl_->loading.try_emplace(display);auto& slot=it->second;
        if(created)for(const auto& [id,image]:display->movie.textures){
            Texture texture(SDL_CreateTexture(impl_->renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,int(image.width),int(image.height)),SDL_DestroyTexture);check(bool(texture));
            check(SDL_UpdateTexture(texture.get(),nullptr,image.rgba.data(),int(image.width*4)));check(SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND));check(SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_LINEAR));slot.textures.emplace(id,std::move(texture));
        }
        for(const auto& draw:display->compose()){std::vector<SDL_Vertex> vertices;
            for(const auto& v:draw.vertices)vertices.push_back({{v.x,v.y},{v.color.x,v.color.y,v.color.z,v.color.w},{v.u,v.v}});
            check(SDL_RenderGeometry(impl_->renderer,draw.textured?slot.textures.at(draw.texture).get():nullptr,vertices.data(),int(vertices.size()),draw.indices.data(),int(draw.indices.size())));
        }
    }
}
void ScriptInterfaceDisplay::render_inventory(const InventoryPanel& panel){
    auto& slots=impl_->inventory.at(panel.mode()-3);
    for(unsigned i=0;i<slots.size();++i){auto& slot=slots[i];if(slot.generation==panel.generation())continue;slot.textures.clear();
        if(panel.panels()[i])for(const auto& [id,image]:panel.panels()[i]->movie.textures){
            Texture t(SDL_CreateTexture(impl_->renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,int(image.width),int(image.height)),SDL_DestroyTexture);check(bool(t));
            check(SDL_UpdateTexture(t.get(),nullptr,image.rgba.data(),int(image.width*4)));check(SDL_SetTextureBlendMode(t.get(),SDL_BLENDMODE_BLEND));check(SDL_SetTextureScaleMode(t.get(),SDL_SCALEMODE_LINEAR));slot.textures.emplace(id,std::move(t));
        }slot.generation=panel.generation();
    }
    GeometryBatch geometry(impl_->renderer);for(const auto& command:panel.compose()){const auto& draw=command.geometry;
        geometry.append(draw.textured?slots[command.panel].textures.at(draw.texture).get():nullptr,draw);
    }
    geometry.flush();
}
void ScriptInterfaceDisplay::render_control(const ControlPanel& panel){
    auto& slot=impl_->control;
    if(slot.generation!=panel.generation()){
        slot.textures.clear();
        if(panel.panel())for(const auto& [id,image]:panel.panel()->movie.textures){
            Texture t(SDL_CreateTexture(impl_->renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,int(image.width),int(image.height)),SDL_DestroyTexture);check(bool(t));
            check(SDL_UpdateTexture(t.get(),nullptr,image.rgba.data(),int(image.width*4)));
            check(SDL_SetTextureBlendMode(t.get(),SDL_BLENDMODE_BLEND));check(SDL_SetTextureScaleMode(t.get(),SDL_SCALEMODE_LINEAR));slot.textures.emplace(id,std::move(t));
        }
        slot.generation=panel.generation();
    }
    GeometryBatch geometry(impl_->renderer);for(const auto& draw:panel.compose()){
        geometry.append(draw.textured?slot.textures.at(draw.texture).get():nullptr,draw);
    }
    geometry.flush();
}
void ScriptInterfaceDisplay::render_combat(CombatPanel& panel,const SceneCamera& camera){
    if(impl_->combat_generation!=panel.generation()){
        for(unsigned i=0;i<impl_->combat.size();++i){
            auto& textures=impl_->combat[i].textures;textures.clear();
            if(!panel.panels()[i])continue;
            for(const auto& [id,image]:panel.panels()[i]->movie.textures){
                Texture t(SDL_CreateTexture(impl_->renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,int(image.width),int(image.height)),SDL_DestroyTexture);check(bool(t));
                check(SDL_UpdateTexture(t.get(),nullptr,image.rgba.data(),int(image.width*4)));
                check(SDL_SetTextureBlendMode(t.get(),SDL_BLENDMODE_BLEND));check(SDL_SetTextureScaleMode(t.get(),SDL_SCALEMODE_LINEAR));textures.emplace(id,std::move(t));
            }
        }
        impl_->combat_generation=panel.generation();
    }
    std::optional<WorldOverlayViewport> world;
    GeometryBatch geometry(impl_->renderer);
    for(const auto& command:panel.compose(camera)){
        // Only enemy health and number panels are world attached. The top
        // status panel, target list and selection cursor stay in HUD space.
        const bool attached=command.panel==1||command.panel>=4;
        if(attached!=world.has_value()){
            geometry.flush();
            if(attached)world.emplace(impl_->renderer);else world.reset();
        }
        const auto& draw=command.geometry;
        geometry.append(draw.textured?impl_->combat[command.panel].textures.at(draw.texture).get():nullptr,draw,[&](const FlashVertex& v){return world?world->point(v.x,v.y):SDL_FPoint{v.x,v.y};});
    }
    geometry.flush();
}
}
