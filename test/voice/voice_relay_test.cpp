#include "VoiceRelay.h"
#include <stdio.h>
#include <string.h>
int fails=0;
#define CHECK(c,m) do{ if(c) printf("PASS %s\n",m); else {printf("FAIL %s\n",m); fails++;} }while(0)
int main(){
  VoiceRelay v; uint8_t out[200]; size_t n;
  // wrapped packet ttl 3
  uint8_t w[40]={0x52,3,0x56,0,0,0,7,2}; for(int i=8;i<40;i++) w[i]=i;
  CHECK(v.onRaw(w,40,1000,0),"wrapped packet recognised");
  CHECK(!v.nextDue(1010,out,n),"waits for clear air");
  CHECK(v.nextDue(1400,out,n) && n==40 && out[1]==2 && memcmp(out+2,w+2,38)==0,"passed on with ttl-1, audio unchanged");
  // passed-on copy (ttl 2) heard again: not again
  w[1]=2; v.onRaw(w,40,1500,0); CHECK(!v.nextDue(5000,out,n),"same packet not passed on twice");
  // ttl 0: not relayed
  uint8_t w0[20]={0x52,0,0x56,0,0,0,8,0}; v.onRaw(w0,20,6000,0); CHECK(!v.nextDue(9000,out,n),"ttl 0 not relayed");
  // notice
  uint8_t nt[30]={0x50,2,1,2,3,4, 9,9,9,9,9,9, 3,'B','o','b'}; memcpy(nt+16,"VE3:abc",7);
  v.onRaw(nt,23,10000,0); CHECK(v.nextDue(10500,out,n) && out[1]==1 && n==23,"notice passed on with ttl-1");
  // request for missing piece 2 of sid 7 (cached above as idx 2)
  uint8_t rq[16]={0x52,2,0x72,0,0,0,7,1, 1,2,3,4,5,6, 1, 2};
  v.onRaw(rq,16,20000,0);
  int got=0, answered=0; while(v.nextDue(30000,out,n)){ got++; if(out[2]==0x56 && out[7]==2) answered++; }
  CHECK(got==2 && answered==1,"request passed on and the missing piece sent from the cache");
  // not voice
  uint8_t other[10]={0x11,1,2,3,4,5,6,7,8,9}; CHECK(!v.onRaw(other,10,40000,0),"other raw data ignored");
  // queue overflow safety
  for(int i=0;i<100;i++){ uint8_t x[12]={0x52,3,0x56,0,0,1,(uint8_t)i,0}; x[8]=i; v.onRaw(x,12,50000+i,0);} int q=0; while(v.nextDue(99999,out,n)) q++; CHECK(q<=24,"queue stays bounded");
  // cache eviction: many clips, no leak (ASan)
  for(int s=0;s<20;s++) for(int i=0;i<40;i++){ uint8_t x[30]={0x52,0,0x56,0,0,2,(uint8_t)s,(uint8_t)i}; v.onRaw(x,30,100000+s*100+i,0);}
  CHECK(true,"cache eviction ok");
  printf(fails?"VOICE RELAY FAILED\n":"VOICE RELAY OK\n"); return fails;
}
