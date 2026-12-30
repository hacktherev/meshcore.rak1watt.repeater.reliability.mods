#include "VoiceRelay.h"
#include <string.h>
#include <stdlib.h>

static uint32_t fnv(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

bool VoiceRelay::seen(const uint8_t* p, size_t n, uint32_t now) {
  uint32_t h = fnv(p, n);
  for (int i = 0; i < SEEN; i++)
    if (seenH[i] == h && seenT[i] && now - seenT[i] < 120000) return true;
  seenH[seenAt] = h;
  seenT[seenAt] = now ? now : 1;
  seenAt = (seenAt + 1) % SEEN;
  return false;
}

void VoiceRelay::queue(const uint8_t* b, size_t n, uint32_t due) {
  if (n > MAX_LEN || qn >= QN) return;
  Q& e = q[qn++];
  e.due = due;
  e.len = (uint8_t)n;
  memcpy(e.b, b, n);
}

bool VoiceRelay::nextDue(uint32_t now, uint8_t* out, size_t& n) {
  int best = -1;
  for (int i = 0; i < qn; i++)
    if ((int32_t)(now - q[i].due) >= 0 && (best < 0 || (int32_t)(q[i].due - q[best].due) < 0)) best = i;
  if (best < 0) return false;
  n = q[best].len;
  memcpy(out, q[best].b, n);
  q[best] = q[--qn];
  return true;
}

void VoiceRelay::cache(const uint8_t* inner, size_t n, uint32_t now) {
  if (n < 7 || n > MAX_LEN) return;
  uint32_t sid = ((uint32_t)inner[1] << 24) | ((uint32_t)inner[2] << 16) | ((uint32_t)inner[3] << 8) | inner[4];
  uint8_t idx = inner[5];
  if (idx >= PIECES) return;
  Clip* c = nullptr;
  for (auto& x : clips)
    if (x.sid == sid && x.at) c = &x;
  if (!c) {  // new clip: take an empty slot or the oldest one
    c = &clips[0];
    for (auto& x : clips)
      if (!x.at || (int32_t)(x.at - c->at) < 0) c = &x;
    for (int i = 0; i < PIECES; i++) {
      free(c->p[i]);
      c->p[i] = nullptr;
      c->len[i] = 0;
    }
    c->sid = sid;
    c->at = now ? now : 1;
  }
  if (c->p[idx]) return;
  c->p[idx] = (uint8_t*)malloc(n);
  if (!c->p[idx]) return;
  memcpy(c->p[idx], inner, n);
  c->len[idx] = (uint8_t)n;
}

void VoiceRelay::clear() {
  for (auto& c : clips) {
    for (int i = 0; i < PIECES; i++) {
      free(c.p[i]);
      c.p[i] = nullptr;
      c.len[i] = 0;
    }
    c.sid = c.at = 0;
  }
  qn = 0;
}

bool VoiceRelay::onRaw(const uint8_t* p, size_t n, uint32_t now, uint32_t rnd) {
  if (n < 4 || n > MAX_LEN) return false;
  if (p[0] == NOTICE) {
    if (n < 14 || n < 13u + p[12]) return false;
    heard++;
    if (seen(p + 2, n - 2, now)) return true;  // ttl left out: the same notice passed on is the same notice
    if (p[1] > 0) {
      uint8_t b[MAX_LEN];
      memcpy(b, p, n);
      b[1] = p[1] - 1;
      queue(b, n, now + 60 + rnd % 300);  // a little sooner than our handhelds (120-700 ms): the repeater sits higher
      relayed++;
    }
    return true;
  }
  if (p[0] != WRAP) return false;
  const uint8_t* inner = p + 2;
  size_t il = n - 2;
  bool isPkt = inner[0] == PKT && il >= 7;
  bool isReq = inner[0] == REQ && il >= 13 && il == 13u + inner[12];
  if (!isPkt && !isReq) return false;
  heard++;
  if (seen(inner, il, now)) return true;
  if (isPkt) cache(inner, il, now);
  if (p[1] > 0) {
    uint8_t b[MAX_LEN];
    memcpy(b, p, n);
    b[1] = p[1] - 1;
    queue(b, n, now + 50 + rnd % 250);
    relayed++;
  }
  if (isReq && (inner[5] & 0x01)) {
    // someone is missing pieces of a clip we kept: send them from here (likely nearer than the talker)
    uint32_t sid = ((uint32_t)inner[1] << 24) | ((uint32_t)inner[2] << 16) | ((uint32_t)inner[3] << 8) | inner[4];
    for (auto& c : clips) {
      if (!c.at || c.sid != sid) continue;
      uint32_t at = now + 300 + rnd % 400;
      for (int k = 0; k < inner[12]; k++) {
        uint8_t i = inner[13 + k];
        if (i >= PIECES || !c.p[i]) continue;
        uint8_t b[MAX_LEN];
        if (c.len[i] + 2u > MAX_LEN) continue;
        b[0] = WRAP;
        b[1] = p[1];  // same reach as the request
        memcpy(b + 2, c.p[i], c.len[i]);
        queue(b, c.len[i] + 2, at);
        at += 350;  // one piece after another
        answered++;
      }
    }
  }
  return true;
}
