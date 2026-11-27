#pragma once
#include "japanese_commands.hpp"

namespace lifeline::setup {
inline constexpr auto japanese_catalog = "media/audio/voices/japanese.tsv";
inline constexpr auto japanese_header = "LIFELINE_JAPANESE_VOICES\t1";
inline constexpr auto japanese_voice_conversion = "japanese-voice-wav-v1";
inline constexpr auto japanese_catalog_conversion = "japanese-voice-catalog-v1";
inline constexpr auto japanese_movie_conversion = "japanese-movie-audio-v1";
inline constexpr auto japanese_title_font_conversion = "japanese-title-font-v1";
inline constexpr auto japanese_title_movie_conversion = "japanese-title-movie-v1";
inline constexpr auto japanese_inventory_conversion = "japanese-inventory-text-v1";
inline constexpr auto japanese_title_movie_archive = "/archive/mov/ts00.is";
inline constexpr auto japanese_title_movie_hash = "4c9a81c7bb2d6c60d30cc0e510f43b7d5941917212a3a95b7c7f95b255fc5450";
void install_japanese_dialogue(Disc &disc, const InstalledFiles &base,
                              const SaveCommandAsset &save, const Report &report);
void install_japanese_movie_audio(Disc &disc, const InstalledFiles &base,
                                  const SaveCommandAsset &save, const Report &report);
void install_japanese_inventory(Disc &disc,const SaveCommandAsset &save);
}
