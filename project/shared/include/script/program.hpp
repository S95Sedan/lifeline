#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <optional>
#include <map>

namespace lifeline::script {
// Game script addresses are word offsets, not PS2 addresses.
enum class ScriptDialect { north_american, japanese };

class Program {
    std::string name_;
    ScriptDialect dialect_;
    std::vector<std::uint32_t> words_;
    std::size_t original_size_=0;
    std::map<std::uint32_t,std::uint32_t> regional_voice_entries_;
    std::map<std::uint32_t,std::pair<unsigned,unsigned>> battle_helpers_;
    std::optional<std::uint32_t> regional_opening_wait_;
public:
    Program(std::string name,std::span<const std::uint8_t> bytes,ScriptDialect dialect=ScriptDialect::north_american,
            std::span<const std::uint8_t> regional_voice={});
    ScriptDialect dialect()const{return dialect_;}
    unsigned opcode(std::uint32_t address)const;
    const std::string& name() const {return name_;}
    std::uint32_t word(std::uint32_t address) const;
    std::string string(std::uint32_t address) const;
    std::size_t size() const {return words_.size();}
    std::size_t data_size()const{return original_size_;}
    std::optional<std::uint32_t> regional_voice_entry(std::uint32_t address)const{
        const auto entry=regional_voice_entries_.find(address);
        return entry==regional_voice_entries_.end()?std::nullopt:std::optional{entry->second};
    }
    ScriptDialect voice_dialect(std::uint32_t address)const{
        if(address<original_size_||address>=words_.size())return dialect_;
        return dialect_==ScriptDialect::japanese?ScriptDialect::north_american:ScriptDialect::japanese;
    }
    const auto& battle_helpers()const{return battle_helpers_;}
};
class EventTable {
    std::vector<std::uint32_t> entries_;
    std::uint32_t leading_entry_=0;
public:
    EventTable(const Program&,std::span<const std::uint8_t> bytes);
    std::optional<std::uint32_t> entry(unsigned event) const;
    // Loader 13c374..13c3b4 starts slot zero here, then advances the table pointer.
    std::uint32_t startup() const {return leading_entry_;}
    std::size_t size() const {return entries_.size();}
};
}
