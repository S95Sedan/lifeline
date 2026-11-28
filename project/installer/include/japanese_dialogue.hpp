#pragma once
#include "japanese_commands.hpp"

namespace lifeline::setup {
inline constexpr auto japanese_catalog = "media/audio/voices/japanese.tsv";
inline constexpr auto japanese_header = "LIFELINE_JAPANESE_VOICES\t1";
inline constexpr auto japanese_bank_catalog = "media/audio/voices/japanese-banks.tsv";
inline constexpr auto japanese_bank_header = "LIFELINE_JAPANESE_VOICE_BANKS\t1";
inline constexpr auto japanese_call_catalog = "media/audio/voices/japanese-calls.tsv";
inline constexpr auto japanese_call_header = "LIFELINE_JAPANESE_VOICE_CALLS\t1";
inline constexpr auto japanese_branch_catalog = "media/audio/voices/japanese-branches.tsv";
inline constexpr auto japanese_branch_header = "LIFELINE_JAPANESE_VOICE_BRANCHES\t1";
inline constexpr auto japanese_scene_conversion = "japanese-scene-script-v1";
inline constexpr auto japanese_scene_resource_conversion = "japanese-scene-resource-v1";
inline constexpr auto japanese_sequence_conversion = "japanese-voice-sequence-v1";
void install_japanese_sequences(Disc &disc, const fs::path &data, const InstalledFiles &base,
                                const SaveCommandAsset &save, const Report &report);
void install_japanese_scenes(Disc &disc, const InstalledFiles &base,
                             const SaveCommandAsset &save, const Report &report);
inline constexpr auto japanese_voice_conversion = "japanese-voice-wav-v1";
inline constexpr auto japanese_catalog_conversion = "japanese-voice-catalog-v1";
inline constexpr auto japanese_bank_catalog_conversion = "japanese-voice-bank-catalog-v1";
inline constexpr auto japanese_call_catalog_conversion = "japanese-voice-call-catalog-v1";
inline constexpr auto dialogue_map_conversion = "regional-dialogue-map-v1";
inline constexpr auto japanese_branch_catalog_conversion = "japanese-voice-branch-catalog-v1";
inline constexpr auto japanese_movie_conversion = "japanese-movie-audio-v1";
inline constexpr auto japanese_movie_timing_conversion = "japanese-movie-timing-v1";
inline constexpr auto japanese_stream_conversion = "japanese-stream-wav-v1";
inline constexpr auto japanese_title_font_conversion = "japanese-title-font-v1";
inline constexpr auto japanese_title_movie_conversion = "japanese-title-movie-v1";
inline constexpr auto japanese_cinematic_conversion = "japanese-cinematic-v1";
inline constexpr auto japanese_inventory_conversion = "japanese-inventory-text-v1";
inline constexpr auto japanese_analysis_conversion = "japanese-analysis-text-v1";
inline constexpr auto japanese_map_conversion = "japanese-map-label-v1";
struct JapaneseCinematic { const char *name, *archive, *hash, *conversion; };
inline constexpr JapaneseCinematic japanese_cinematics[]{
    {"ts00", "/archive/mov/ts00.is", "4c9a81c7bb2d6c60d30cc0e510f43b7d5941917212a3a95b7c7f95b255fc5450", japanese_title_movie_conversion},
    {"s0", "/archive/mov/s0.is", "19631de3e6687dec7d7a8924eefae91e76a16f61d493a028032fb72e4e2f5cb4", japanese_cinematic_conversion},
    {"s12b", "/archive/mov/s12b.is", "0f5880505117de9e2c0ab96202154419289a22250c37dac539207664137d6e2f", japanese_cinematic_conversion},
    {"s27", "/archive/mov/s27.is", "0f31f3ba4addfe2ebd8cec84b75dc4e26318bb1624d300f79edae3ebe6dee7ac", japanese_cinematic_conversion},
};
void install_japanese_dialogue(Disc &disc, const fs::path &data, const InstalledFiles &base,
                              const SaveCommandAsset &save, const Report &report);
Json verify_japanese_voice_catalogs(const fs::path &data, const InstalledFiles &files);
void install_japanese_movie_audio(Disc &disc, const InstalledFiles &base,
                                  const SaveCommandAsset &save, const Report &report);
void install_japanese_streams(Disc &disc, const InstalledFiles &base,
                              const SaveCommandAsset &save, const Report &report);
void install_japanese_inventory(Disc &disc,const SaveCommandAsset &save);
void install_japanese_analysis(Disc &disc,const SaveCommandAsset &save);
}
