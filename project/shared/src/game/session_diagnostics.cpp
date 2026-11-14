#include "game/session.hpp"
#include <SDL3/SDL.h>
#include <iomanip>
#include <iostream>
#include <cstring>

namespace lifeline {
bool GameSession::movement_trace_enabled(){
    static const bool enabled=[] {const char* value=SDL_getenv("LIFELINE_TRACE_MOVEMENT");return value&&*value&&std::strcmp(value,"0")!=0;}();
    return enabled;
}
void GameSession::trace_movement(std::string_view stage,const script::Invocation* call)const{
    if(!movement_trace_enabled()||!process_)return;
    static bool announced=false;
    if(!announced){std::cout<<"MOVE_TRACE version=1 build=movement-diagnostic-v1\n";announced=true;}
    const auto flags=std::cout.flags();const auto precision=std::cout.precision();
    std::cout<<std::setprecision(9)<<"MOVE stage="<<stage<<" tick="<<frame_<<" wall_ms="<<SDL_GetTicks()
             <<" scene="<<process_->scene_number()<<" context="<<context_.name()<<" result="<<speech_.result()
             <<" listening="<<listening()<<" worker23="<<process_->active(23)
             <<" speaking="<<voice_.speaking()<<" voice="<<voice_.voice()<<" bank="<<voice_.name();
    objects_.write_movement_trace(std::cout);
    if(call){
        std::cout<<" op="<<call->opcode<<" source="<<call->program.name()<<":0x"<<std::hex<<call->address*4<<std::dec<<" args=";
        for(float value:call->arguments)std::cout<<value<<',';
        std::cout<<" operands=";for(unsigned value:call->operands)std::cout<<value<<',';
    }
    std::cout<<" pcs=";for(const auto& [name,pc]:process_->locations())std::cout<<name<<":0x"<<std::hex<<pc<<std::dec<<',';
    std::cout<<'\n';std::cout.flags(flags);std::cout.precision(precision);
    if(frame_%60==0||stage=="recognized")std::cout.flush();
}
}
