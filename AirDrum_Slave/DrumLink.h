#pragma once
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <esp_random.h>

namespace DrumLink {
constexpr uint32_t group=0xA7D24EF1u; // paired build identifier
constexpr uint8_t channel=6;
constexpr uint8_t broadcast[6]={255,255,255,255,255,255};
struct Packet {
  uint32_t tag, boot, serial;
  uint8_t source, kind, slot, velocity;
};
static_assert(sizeof(Packet)==16);
struct Event { Packet p; uint8_t mac[6]; uint32_t at; };
inline QueueHandle_t queue=nullptr;
inline uint8_t peer[6]={};
inline uint32_t boot=0, seq=0, seen=0, hello=0, remoteBoot=0, lastSeq=0;
inline bool started=false, paired=false, remoteBle=false;
inline bool online(uint32_t now){return paired && uint32_t(now-seen)<3500;}
inline void receive(const esp_now_recv_info_t *info,const uint8_t *buf,int len){
  if(!info || !info->src_addr || len!=sizeof(Packet))return;
  Event e{};
  memcpy(&e.p,buf,sizeof(Packet));
  if(e.p.tag!=group || e.p.source!=1-DRUM_MASTER || e.p.kind>1)return;
  if(e.p.kind && (!DRUM_MASTER || e.p.slot>=15 || !e.p.velocity || e.p.velocity>127))return;
  memcpy(e.mac,info->src_addr,6);e.at=millis();
  xQueueSend(queue,&e,0);
}
inline bool add(const uint8_t *addr){
  if(esp_now_is_peer_exist(addr))return true;
  esp_now_peer_info_t cfg{};
  memcpy(cfg.peer_addr,addr,6);cfg.channel=channel;cfg.ifidx=WIFI_IF_STA;
  return esp_now_add_peer(&cfg)==ESP_OK;
}
inline bool begin(){
  queue=xQueueCreate(24,sizeof(Event));
  if(!queue || !WiFi.mode(WIFI_STA))return false;
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false,false);
  if(esp_wifi_set_channel(channel,WIFI_SECOND_CHAN_NONE)!=ESP_OK ||
     esp_now_init()!=ESP_OK || !add(broadcast) ||
     esp_now_register_recv_cb(receive)!=ESP_OK)return false;
  boot=esp_random();started=true;hello=millis()-1000;
  return true;
}
inline bool sendHit(uint8_t slot,uint8_t velocity){
  if(!started || !online(millis()))return false;
  Packet p{group,boot,++seq,DRUM_MASTER,1,slot,velocity};
  return esp_now_send(peer,(const uint8_t*)&p,sizeof(p))==ESP_OK;
}
template<class Fn> inline void poll(bool ble,Fn hit){
  if(!started)return;
  Event e;
  for(int n=0;n<12 && xQueueReceive(queue,&e,0)==pdTRUE;n++){
    uint32_t now=millis();
    if(uint32_t(now-e.at)>(e.p.kind?75u:1500u))continue;
    if(!paired || memcmp(peer,e.mac,6)){
      if(e.p.kind || online(now) || !add(e.mac))continue;
      if(paired)esp_now_del_peer(peer);
      memcpy(peer,e.mac,6);paired=true;remoteBoot=e.p.boot;lastSeq=0;
      hello=now-1000;
    }
    if(!e.p.kind){
      if(remoteBoot!=e.p.boot){remoteBoot=e.p.boot;lastSeq=0;}
      remoteBle=e.p.velocity!=0;seen=e.at;continue;
    }
    if(e.p.boot!=remoteBoot || int32_t(e.p.serial-lastSeq)<=0)continue;
    seen=e.at;lastSeq=e.p.serial;
    hit(e.p.slot,e.p.velocity);
  }
  uint32_t now=millis();
  if(uint32_t(now-hello)>=800){
    hello=now;
    Packet p{group,boot,0,DRUM_MASTER,0,0,uint8_t(ble)};
    esp_now_send(broadcast,(const uint8_t*)&p,sizeof(p));
  }
}
}
