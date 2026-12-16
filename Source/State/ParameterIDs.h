// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace lindirg
{
namespace ParameterIDs
{
// Ids are fixed once shipped. New parameters are appended after these so an
// older session still opens.
inline constexpr const char* threshold = "threshold";
inline constexpr const char* ratio = "ratio";
// The stepped attack and release of v0.1 to v0.3.4. Replaced in v0.3.5 by
// attackMs and releaseS, they stay in the layout so older sessions and
// presets still load, but no longer drive anything.
inline constexpr const char* attack = "attack";
inline constexpr const char* release = "release";
inline constexpr const char* makeup = "makeup";
inline constexpr const char* mix = "mix";
inline constexpr const char* sidechainFilter = "scFilter";
inline constexpr const char* sidechainSource = "scSource";
inline constexpr const char* bypass = "bypass";
// v0.2.0
inline constexpr const char* model = "model";
inline constexpr const char* autoFade = "autoFade";
inline constexpr const char* fadeRate = "fadeRate";
// v0.2.4
inline constexpr const char* oversampling = "oversampling";
// v0.2.5
inline constexpr const char* headroom = "headroom";
// v0.2.6. Replaces scFilter, which stays in the layout so older sessions and
// their automation lanes still load, but no longer drives the filter.
inline constexpr const char* sidechainHighPass = "scHpfHz";
// v0.3.1, appended.
inline constexpr const char* outputTrim = "outputTrim";
inline constexpr const char* mixMode = "mixMode";
// v0.3.2, appended.
inline constexpr const char* extended = "extended";
inline constexpr const char* extendedRatio = "extRatio";
// Replaced in v0.3.5 like attack and release above.
inline constexpr const char* extendedAttack = "extAttack";
inline constexpr const char* extendedRelease = "extRelease";
inline constexpr const char* range = "range";
// v0.3.3, appended.
inline constexpr const char* stereoMode = "stereoMode";
// v0.3.4, appended.
inline constexpr const char* noise = "noise";
// v0.3.5, appended. Continuous attack and release, in place of the stepped
// attack, release, extAttack, and extRelease.
inline constexpr const char* attackTime = "attackMs";
inline constexpr const char* releaseTime = "releaseS";
} // namespace ParameterIDs

// Engine. A session without the model parameter was saved by v0.1 and opens
// on the v0.1 engine so it sounds the same.
inline constexpr const char* modelNames[] = { "Console", "v0.1" };
inline constexpr int modelCount = 2;

// Oversampling of the detector and gain stage. Off is the default and adds
// no latency, so older sessions sound and line up as they did.
inline constexpr const char* oversamplingNames[] = { "Off", "2x", "4x" };
inline constexpr int oversamplingCount = 3;

// Analog colour. Headroom is how far above the console's operating level
// (0 dBu, taken as -18 dBFS) its input and output stages start to clip. Clean
// leaves the colour out entirely and is bit-exact, so it is the default and
// what an older session opens on.
inline constexpr float headroomDb[] = { 0.0f, 28.0f, 24.0f, 20.0f, 16.0f, 12.0f, 8.0f, 4.0f };
inline constexpr const char* headroomNames[] = { "Clean", "28 dB", "24 dB", "20 dB", "16 dB", "12 dB", "8 dB", "4 dB" };
inline constexpr int headroomCount = 8;

inline constexpr float fadeRateMin = 1.0f;
inline constexpr float fadeRateMax = 60.0f;
inline constexpr float fadeRateDefault = 10.0f;

// Stepped controls, in parameter order. The values are the console's
// switch positions. Attack and release are continuous from v0.3.5; their
// steps here are what older sessions and presets saved, and the marks on the
// knobs.
inline constexpr float ratioValues[] = { 2.0f, 4.0f, 10.0f };
inline constexpr const char* ratioNames[] = { "2:1", "4:1", "10:1" };
inline constexpr int ratioCount = 3;
inline constexpr int ratioDefaultIndex = 1;

inline constexpr float attackMs[] = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
inline constexpr const char* attackNames[] = { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" };
inline constexpr int attackCount = 6;
inline constexpr int attackDefaultIndex = 4;

// The last release position is Auto, the program-dependent release.
inline constexpr float releaseSeconds[] = { 0.1f, 0.3f, 0.6f, 1.2f };
inline constexpr const char* releaseNames[] = { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto" };
inline constexpr int releaseCount = 5;
inline constexpr int releaseAutoIndex = 4;
inline constexpr int releaseDefaultIndex = releaseAutoIndex;

// Sidechain high-pass, continuous from v0.2.6. Values under 20 Hz are Off,
// and the bottom of the range is Off so it is the default.
inline constexpr float sidechainHighPassOff = 19.0f;
inline constexpr float sidechainHighPassMin = 20.0f;
inline constexpr float sidechainHighPassMax = 500.0f;

// The five steps of the v0.1 to v0.2.5 sidechain high-pass. Index 0 is off.
// Read only to carry an older session's step over to the continuous control.
inline constexpr float sidechainFilterHz[] = { 0.0f, 60.0f, 90.0f, 150.0f, 250.0f };
inline constexpr const char* sidechainFilterNames[] = { "Off", "60 Hz", "90 Hz", "150 Hz", "250 Hz" };
inline constexpr int sidechainFilterCount = 5;

enum class SidechainSource
{
    internal = 0,
    external
};

inline constexpr float thresholdMin = -40.0f;
inline constexpr float thresholdMax = 0.0f;
inline constexpr float thresholdDefault = -10.0f;
inline constexpr float makeupMin = -10.0f;
inline constexpr float makeupMax = 20.0f;

// Output trim, v0.3.1. After everything the compressor does, including the
// colour, so it matches levels without changing how hard anything works.
inline constexpr float outputTrimMin = -18.0f;
inline constexpr float outputTrimMax = 18.0f;

// Mix mode, v0.3.1. Blend crossfades the dry input and the compressed signal.
// Parallel keeps the dry input at full level and Mix adds the compressed
// signal to it, as SSL's The Bus+ does.
inline constexpr const char* mixModeNames[] = { "Blend", "Parallel" };
inline constexpr int mixModeCount = 2;

// Extended, v0.3.2: the positions SSL's Bus Compressor 2 added to the
// console's switches, and a Range control after Cytomic's The Glue. While
// Extended is off these do nothing, so the console's switches stay as they
// are. Limit is 50:1.
inline constexpr float extendedRatioValues[] = { 1.5f, 2.0f, 3.0f, 4.0f, 10.0f, 20.0f, 50.0f };
inline constexpr const char* extendedRatioNames[] = { "1.5:1", "2:1", "3:1", "4:1", "10:1", "20:1", "Limit" };
inline constexpr int extendedRatioCount = 7;
inline constexpr int extendedRatioDefaultIndex = 3;
inline constexpr int extendedRatioForConsole[] = { 1, 3, 4 }; // 2, 4, 10

inline constexpr float extendedAttackMs[] = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 20.0f, 30.0f };
inline constexpr const char* extendedAttackNames[] = { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "20 ms", "30 ms" };
inline constexpr int extendedAttackCount = 7;
inline constexpr int extendedAttackDefaultIndex = 4;
inline constexpr int extendedAttackForConsole[] = { 0, 1, 2, 3, 4, 6 };

inline constexpr float extendedReleaseSeconds[] = { 0.1f, 0.3f, 0.4f, 0.6f, 0.8f, 1.2f };
inline constexpr const char* extendedReleaseNames[] = { "0.1 s", "0.3 s", "0.4 s", "0.6 s", "0.8 s", "1.2 s", "Auto" };
inline constexpr int extendedReleaseCount = 7;
inline constexpr int extendedReleaseAutoIndex = 6;
inline constexpr int extendedReleaseForConsole[] = { 0, 1, 3, 5, 6 };

// Continuous attack and release, v0.3.5. Both knobs are logarithmic, so the
// console's steps sit about where they did. Attack reads in 0.01 ms steps
// under 1 ms and 0.1 ms steps above, release in 0.01 s steps, so every old
// switch position is exact. The top of the release knob is Auto, stored as
// releaseTimeAuto, past the last fixed time.
inline constexpr float attackTimeMin = 0.1f;
inline constexpr float attackTimeMax = 30.0f;
inline constexpr float attackTimeDefault = 10.0f;
inline constexpr float releaseTimeMin = 0.1f;
inline constexpr float releaseTimeMax = 1.2f;
inline constexpr float releaseTimeAuto = 1.5f;
inline constexpr float releaseTimeDefault = releaseTimeAuto;
// Share of the release knob's turn for the fixed times. The rest is a detent
// that snaps to 1.2 s or Auto.
inline constexpr float releaseFixedSpan = 0.9f;

// Range caps the applied reduction, 1 to 20 dB. The top of the knob is Off.
inline constexpr float rangeMin = 1.0f;
inline constexpr float rangeMax = 20.0f;
inline constexpr float rangeOff = 21.0f;

// Stereo mode, v0.3.3: what the detector hears from a stereo key and how
// the gain reaches the two channels. Linked is the console's.
inline constexpr const char* stereoModeNames[] = { "Linked", "Summed", "Dual Mono", "Mid/Side" };
inline constexpr int stereoModeCount = 4;

// Session tree property. Bumped whenever a later stage changes what a session holds.
inline constexpr int schemaVersion = 10;
} // namespace lindirg
