#pragma once
// Voice relay for T-Deck Connect Lite push-to-talk (the private "rstptt" channel).
//
// Our units send voice as raw zero-hop packets, which stock repeaters drop. This passes them on:
//   notice   [0x50][ttl][chId:4][key6:6][nameLen][name][text]   "a clip is ready"
//   wrapped  [0x52][ttl][inner]   inner = [0x56][sid:4][idx][audio]  or  [0x72][sid:4][flags][key6:6][n][missing..]
// Each is passed on once (ttl - 1, only while ttl > 0), after a short random wait for clear air.
// The audio is passed on as-is (still sealed with the group key): the repeater never needs the password.
// The last few clips are kept so a request for missing pieces can be answered from here.
//
// Plain C++ (no Arduino calls) so it can be tested on a computer.
#include <stdint.h>
#include <stddef.h>

class VoiceRelay {
public:
  static const uint8_t NOTICE = 0x50, WRAP = 0x52, PKT = 0x56, REQ = 0x72;
  static const size_t MAX_LEN = 184;  // MeshCore's largest payload

  // a received raw packet: true if it was voice traffic (relayed or not)
  bool onRaw(const uint8_t* p, size_t n, uint32_t now, uint32_t rnd);
  // the next packet that is due to go out (copied into out), false if none yet
  bool nextDue(uint32_t now, uint8_t* out, size_t& n);

  uint32_t relayed = 0;   // packets passed on
  uint32_t answered = 0;  // missing pieces sent from the clip cache
  uint32_t heard = 0;     // voice packets heard
  void clear();
  ~VoiceRelay() { clear(); }

private:
  struct Q { uint32_t due; uint8_t len; uint8_t b[MAX_LEN]; };
  static const int QN = 24;
  Q q[QN];
  int qn = 0;

  static const int SEEN = 96;
  uint32_t seenH[SEEN] = {0};
  uint32_t seenT[SEEN] = {0};
  int seenAt = 0;

  // clip cache: 3 clips x 40 pieces, each piece kept as the whole inner packet (allocated as heard)
  static const int CLIPS = 3, PIECES = 40;
  struct Clip { uint32_t sid = 0; uint32_t at = 0; uint8_t* p[PIECES] = {nullptr}; uint8_t len[PIECES] = {0}; };
  Clip clips[CLIPS];

  bool seen(const uint8_t* p, size_t n, uint32_t now);
  void queue(const uint8_t* b, size_t n, uint32_t due);
  void cache(const uint8_t* inner, size_t n, uint32_t now);
};
