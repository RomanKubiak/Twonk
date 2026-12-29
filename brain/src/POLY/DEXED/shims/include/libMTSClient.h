#pragma once
/// @file libMTSClient.h
/// @brief Stands in for the tuning-over-MIDI library Dexed links: there is no master to follow.
struct MTSClient;
inline bool MTS_HasMaster(MTSClient*) { return false; }
inline double MTS_NoteToFrequency(MTSClient*, int, int) { return 0.0; }
