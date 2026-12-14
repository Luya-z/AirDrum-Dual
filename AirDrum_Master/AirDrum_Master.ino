#include <Arduino.h>
#include <Preferences.h>
#include "Imu.h"
#include "Heading.h"
#include "DrumLink.h"
#if DRUM_MASTER
#include "Midi.h"
#else
namespace Midi {
inline bool ready(){return DrumLink::online(millis()) && DrumLink::remoteBle;}
inline void poll(uint32_t){}
inline void stop(uint32_t){}
inline bool audition(uint8_t,uint32_t){return false;}
inline bool hit(uint8_t slot,uint8_t velocity,uint32_t){return DrumLink::sendHit(slot,velocity);}
}
#endif
#include "TargetLayout.h"

Imu imu;
Heading heading;
HitDetector detector;
TargetLayout layout;
Preferences prefs;
bool storage=false, sensorReady=false, scanning=false, sampleGap=false;
float zeroElevation=0, yawNow=0, upNow=0, dynamicNow=0;
int selected=9, lastNote=-1, nextNote=35, scanEnd=84;
int preview=-1, locked=-1, quiet=0, errors=0;
uint32_t scanDue=0, nextSample=0, lastSample=0, lastLog=0, poseAt=0, lastStatus=0;
char input[48];size_t inputLength=0;
bool inputOverflow=false;
const char *names[15]={"woodfish1","woodfish2","woodfish3","woodfish4","woodfish5",
 "LEFT_GONG","RIGHT_CYMBAL","drumLeftOuter","drumLeftInner","drumCenter","drumRightInner","drumRightOuter","MID_SMALL_GONG","MID_BIG_DRUM","MID_SMALL_CYMBAL"};

void resetClock(){lastSample=micros();nextSample=lastSample+Settings::SAMPLE_US;}
void listSlots(){
  for(int i=0;i<Settings::NOTE_COUNT;++i)Serial.printf("slot %d %-16s note=%u%s\n",i+1,names[i],Settings::NOTES[i],Settings::NOTES[i]>127?" UNSET":"");
}
void loadConfig(){
  storage=prefs.begin("airdrum15",false);
  Preferences previous;bool havePrevious=previous.begin("airdrum12",true);
  Preferences legacy;bool haveLegacy=legacy.begin("airdrum",true);
  for(int i=0;i<Settings::NOTE_COUNT;++i){
    char key[8];snprintf(key,sizeof(key),"n%d",i);
    uint8_t fallback=Settings::DEFAULT_NOTES[i];
    if(haveLegacy&&i==5)fallback=legacy.getUChar("left",128);
    if(haveLegacy&&i==6)fallback=legacy.getUChar("right",128);
    if(havePrevious&&i<12)fallback=previous.getUChar(key,fallback);
    uint8_t note=storage?prefs.getUChar(key,fallback):fallback;
    Settings::NOTES[i]=note<=127?note:Settings::DEFAULT_NOTES[i];
  }
  float upper=havePrevious?previous.getFloat("upper",20):20;
  float lower=havePrevious?previous.getFloat("lower",-20):-20;
  if(storage){upper=prefs.getFloat("upper",upper);lower=prefs.getFloat("lower",lower);}
  layout.setUpper(upper);layout.setLower(lower);
  if(havePrevious)previous.end();
  if(haveLegacy)legacy.end();
  Serial.printf("CONFIG storage=%d upPose=%.1f downPose=%.1f\n",storage,layout.upper,layout.lower);
  if(DRUM_MASTER)listSlots();
}
void calibrate(){
  scanning=false;Midi::stop(millis());sensorReady=false;heading.invalidate();detector.reset();
  preview=locked=-1;quiet=errors=0;sampleGap=false;
  MotionSample gravity;
  if(imu.begin()&&imu.calibrate(gravity)&&heading.begin(gravity)){
    zeroElevation=heading.elevation();sensorReady=true;
    Serial.println("READY: neutral forward is zero. Point +X forward; tilt tip UP then send up; tilt DOWN then send down.");
  }else Serial.println("NOT_READY: hold still with sensor +X near horizontal, then send c.");
  resetClock();
}
bool verifyFault=false, remoteFault=false;
bool healthy(){return sensorReady && heading.valid && Midi::ready();}
void command(char *line){
  char *end=line+strlen(line);while(end>line&&isspace((unsigned char)end[-1]))*--end=0;
  while(isspace((unsigned char)*line))++line;
  if(!*line)return;
  uint32_t now=millis();
  if(!strcmp(line,"verify on") || !strcmp(line,"verify start")){
    const bool capture=!strcmp(line,"verify start");
    scanning=false;
    Midi::stop(now);
    verifyFault=!healthy();
    remoteFault=!DrumLink::online(now);
    Midi::verifying=true;
    if(capture)Serial.printf("BEGIN,%lu,%d,%d\n",(unsigned long)now,!verifyFault,!remoteFault);
    return;
  }
  if(!strcmp(line,"verify off") || !strcmp(line,"verify end")){
    bool active=Midi::verifying;
    Midi::verifying=false;
    if(!strcmp(line,"verify end"))Serial.printf("END,%lu,%d,%d\n",(unsigned long)now,active&&!verifyFault&&healthy(),active&&!remoteFault&&DrumLink::online(now));
    return;
  }
  if(Midi::verifying)return;
  if(!strcmp(line,"link")){
    Serial.printf("ROLE=%s ESP-NOW=%s BLE=%s\n",DRUM_MASTER?"MASTER":"SLAVE",!DrumLink::started?"ERROR":DrumLink::online(now)?"ONLINE":"WAIT",Midi::ready()?"READY":"WAIT");return;
  }
#if !DRUM_MASTER
  if(!strcmp(line,"scan")||!strcmp(line,"all")||!strcmp(line,"save")||!strncmp(line,"note ",5)||!strcmp(line,"replay")||!strcmp(line,"list")){
    Serial.println("Use MASTER for presets and list. SLAVE: link, slot N, test, c, up, down.");return;
  }
#endif
  if(!strcmp(line,"scan")||!strcmp(line,"all")){
    if(!Midi::ready()){Serial.println("Connect Bluetooth MIDI first.");return;}
    Midi::stop(now);scanning=true;nextNote=!strcmp(line,"all")?0:35;scanEnd=!strcmp(line,"all")?127:84;
    lastNote=-1;scanDue=now;Serial.println("SCAN: stop -> replay -> save to selected slot.");return;
  }
  scanning=false;
  if(!strcmp(line,"c")){calibrate();return;}
  if(!strcmp(line,"stop")){Midi::stop(now);Serial.printf("STOP last note=%d\n",lastNote);}
  else if(!strcmp(line,"replay"))Serial.printf("REPLAY note=%d queued=%d\n",lastNote,lastNote>=0&&Midi::audition(lastNote,now));
  else if(!strcmp(line,"list"))listSlots();
  else if(!strncmp(line,"slot ",5)){
    char *tail;long value=strtol(line+5,&tail,10);
    if(*tail||value<1||value>Settings::NOTE_COUNT)Serial.println("Use slot 1 ... slot 15.");
    else{selected=value-1;Serial.printf("SELECTED slot=%d %s\n",selected+1,names[selected]);}
  }
  else if(!strncmp(line,"note ",5)){
    char *tail;long value=strtol(line+5,&tail,10);
    if(*tail||value<0||value>127)Serial.println("Use note 0 ... note 127.");
    else if(Midi::audition(value,now)){lastNote=value;Serial.printf("AUDITION note=%d\n",lastNote);}
    else Serial.println("BLE not ready; audition not recorded.");
  }
  else if(!strcmp(line,"save")){
    if(lastNote<0){Serial.println("First audition a note with scan or note N.");return;}
    Midi::stop(now);Settings::NOTES[selected]=lastNote;
    char key[8];snprintf(key,sizeof(key),"n%d",selected);
    bool saved=storage&&prefs.putUChar(key,lastNote)==1;
    Serial.printf("SAVED slot=%d %s note=%d saved=%d\n",selected+1,names[selected],lastNote,saved);
  }
  else if(!strcmp(line,"test"))Serial.printf("TEST slot=%d note=%u queued=%d\n",selected+1,Settings::NOTES[selected],Midi::hit(selected,80,now));
  else if(!strcmp(line,"up")||!strcmp(line,"down")){
    float speed=0;MotionSample s;
    if(!sensorReady||!heading.valid||!imu.read(s)){Serial.println("Pose unavailable; send c while neutral and still.");return;}
    for(int i=0;i<3;++i)speed+=s.g[i]*s.g[i];
    bool upper=!strcmp(line,"up");
    if(speed>225){Serial.println("Hold the pose STILL before saving.");return;}
    bool ok=upper?layout.setUpper(upNow):layout.setLower(upNow);
    if(!ok){Serial.println("Pose rejected: UP must be +10..65deg; DOWN -10..-65deg. Check mounting/neutral.");return;}
    bool saved=storage&&prefs.putFloat(upper?"upper":"lower",upNow)==sizeof(float);
    Serial.printf("POSE %s=%.1f saved=%d; row boundary=%.1f\n",line,upNow,saved,upNow/2);
  }
  else Serial.println("Commands (newline): verify on, verify off, c, up, down, slot N, scan, all, stop, replay, note N, save, test, list");
  // Configuration is performed while still; re-establish timing and reset stroke state.
  detector.reset();quiet=0;preview=locked=-1;resetClock();
}
void setup(){
  Serial.begin(115200);uint32_t t=millis();while(!Serial&&millis()-t<1400)delay(20);delay(500);
  Serial.println("AirDrum 15 TARGETS -- separate project and preset namespace. Commands need newline.");
  loadConfig();
  if(!DrumLink::begin())Serial.println("ESP-NOW ERROR: reset and check radio");
#if DRUM_MASTER
  Midi::begin();
#endif
  calibrate();
}
void loop(){
  Midi::poll(millis());
  DrumLink::poll(Midi::ready(),[](uint8_t slot,uint8_t velocity){
#if DRUM_MASTER
    uint32_t t=millis();
    bool ok=!scanning && Midi::hit(slot,velocity,t);
    if(!Midi::verifying)Serial.printf("REMOTE slot=%u note=%u velocity=%u queued=%d\n",slot+1,Settings::NOTES[slot],velocity,ok);
    if(ok)Serial.printf("HIT,R,%lu,%u,%s\n",(unsigned long)t,velocity,names[slot]);
#endif
  });
  uint32_t now=millis();
  if(Midi::verifying){
    verifyFault |= !healthy();
    remoteFault |= !DrumLink::online(now);
  }
  while(Serial.available()){
    char c=Serial.read();
    if(c=='\r'||c=='\n'){
      if(inputOverflow){if(!Midi::verifying)Serial.println("Command too long; discarded.");}
      else if(inputLength){input[inputLength]=0;command(input);}
      inputLength=0;inputOverflow=false;
    }else if(inputLength<sizeof(input)-1)input[inputLength++]=c;else inputOverflow=true;
  }
  if(scanning&&int32_t(now-scanDue)>=0){
    if(!Midi::ready()||nextNote>scanEnd){scanning=false;Serial.println("SCAN ended.");}
    else{int n=nextNote++;bool sent=Midi::audition(n,now);if(sent)lastNote=n;
      Serial.printf("SCAN note=%d queued=%d; stop/replay/save\n",n,sent);scanDue=now+3000;}
  }
  if(!Midi::verifying && uint32_t(now-lastStatus)>=2000){lastStatus=now;
    Serial.printf("ROLE=%s ESP-NOW=%s ",DRUM_MASTER?"MASTER":"SLAVE",!DrumLink::started?"ERROR":DrumLink::online(now)?"ONLINE":"WAIT");
    Serial.printf("STATUS sensor=%s BLE=%s heading_valid=%d; c=neutral calibration\n",sensorReady?"READY":"NOT_READY",Midi::ready()?"READY":"WAIT",heading.valid);}
  if(!sensorReady){delay(1);return;}
  uint32_t current=micros();if(int32_t(current-nextSample)<0){delay(1);return;}
  float dt=uint32_t(current-lastSample)/1000000.0f;lastSample=current;nextSample=current+Settings::SAMPLE_US;
  MotionSample s;
  if(!imu.read(s)){
    if(!Midi::verifying && heading.valid)Serial.println("HEADING LOST: missing/clipped sample; return neutral, hold still and send c.");
    heading.invalidate();detector.reset();quiet=0;preview=locked=-1;sampleGap=true;
    if(imu.readStatus==Imu::ReadStatus::SATURATED){errors=0;return;}
    if(!Midi::verifying)Serial.printf("I2C ERROR tx=%u bytes=%u\n",imu.i2cError,unsigned(imu.receivedBytes));
    if(++errors>=3){sensorReady=false;Midi::stop(now);}return;
  }
  errors=0;
  if(sampleGap){sampleGap=false;return;}
  if(dt<=0||dt>.020f){if(!Midi::verifying && heading.valid)Serial.println("HEADING LOST: timing gap; return neutral and send c.");heading.invalidate();detector.reset();preview=locked=-1;quiet=0;return;}
  const float beforeElevation=heading.elevation();
  heading.update(s,dt);
  yawNow=Settings::HEADING_SIGN*heading.yawDegrees();upNow=Settings::ELEVATION_SIGN*(heading.elevation()-zeroElevation);
  dynamicNow=heading.linearMagnitude(s);s.dynamicG=dynamicNow;
  float gyroMag=sqrtf(s.g[0]*s.g[0]+s.g[1]*s.g[1]+s.g[2]*s.g[2]);
  HitDetector::State before=detector.getState();
  if(before==HitDetector::WAIT&&heading.valid&&heading.horizontal()&&gyroMag<60){
    if(++quiet>=8){preview=layout.select(yawNow,upNow);poseAt=now;}
  }else quiet=0;
  // Positive only when the tip moves down, independent of the selected row.
  const float drop=Settings::ELEVATION_SIGN*(beforeElevation-heading.elevation());
  uint8_t velocity=detector.update(s,now,dt,drop);
  if(before==HitDetector::WAIT&&detector.getState()==HitDetector::SWING)
    locked=heading.valid&&uint32_t(now-poseAt)<=1500?preview:-1;
  if(velocity){
    if(!heading.valid||locked<0){if(!Midi::verifying)Serial.println("HIT silent: no prepared target / middle forward / heading lost. Hold pointing pose briefly.");}
    else{
      bool queued=!scanning&&Midi::hit(locked,velocity,now);
      if(DRUM_MASTER && queued)Serial.printf("HIT,L,%lu,%u,%s\n",(unsigned long)now,velocity,names[locked]);
      if(!Midi::verifying)Serial.printf("LOCAL slot=%d %s note=%u velocity=%u queued=%d dynamic_now=%.2fg%s\n",locked+1,names[locked],Settings::NOTES[locked],velocity,queued,dynamicNow,Settings::NOTES[locked]>127?" TONE_UNSET":"");
    }
  }
  if(!Midi::verifying && uint32_t(now-lastLog)>=200){lastLog=now;int target=heading.valid?layout.select(yawNow,upNow):-1;
    Serial.printf("DATA yaw=%.1f up=%.1f dynamic=%.2fg preview=%d candidate=%d state=%d heading_valid=%d\n",yawNow,upNow,dynamicNow,preview+1,target+1,int(detector.getState()),heading.valid);}
}
