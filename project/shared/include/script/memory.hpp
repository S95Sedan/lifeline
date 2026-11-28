#pragma once
#include "script/runtime.hpp"
namespace lifeline::script {
using ScriptMemoryWrite=std::function<void(const Invocation&,unsigned destination,std::optional<unsigned> source,unsigned count)>;
Bindings memory_bindings(ScriptMemoryWrite on_write={});
void write_script_string(const Invocation&,float byte_address,const std::string&);
std::string read_script_string(const Invocation&,float byte_address);
}
