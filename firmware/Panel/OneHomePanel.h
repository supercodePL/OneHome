#pragma once
#include <Arduino.h>
#include "OneHomeLocalConfig.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <esp_random.h>
#include <esp_system.h>
#include "OneHomeAssets.h"
#include "OneHomeClockAssets.h"
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>
#include <atomic>
#include <math.h>
#include <new>
#include <esp_attr.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "OneHomeTrust.h"
#include <lvgl.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <cstring>

#if LVGL_VERSION_MAJOR != 8
#error "OneHome wymaga LVGL 8.x (np. 8.4.0)."
#endif

namespace OneHome {
#include "OneHomeExtraTypes.h"
static constexpr int MAX_NODES=12, MAX_TILES=12;
static constexpr uint32_t MAGIC=0x4F484D32;
static const char* AP_SSID="OneHome-Setup";
static const char* AP_PASSWORD=ONEHOME_AP_PASSWORD;
static const char* DEFAULT_ADMIN_PASSWORD=ONEHOME_ADMIN_PASSWORD;
static const char* NODE_KEY=ONEHOME_NODE_KEY;
static_assert(sizeof(ONEHOME_AP_PASSWORD)>=9 && sizeof(ONEHOME_AP_PASSWORD)<=64, "Configure local AP password (8-63 characters)");
static_assert(sizeof(ONEHOME_ADMIN_PASSWORD)>=13 && sizeof(ONEHOME_ADMIN_PASSWORD)<=64, "Configure local admin password (12-63 characters)");
static_assert(sizeof(ONEHOME_NODE_KEY)>=25 && sizeof(ONEHOME_NODE_KEY)<=64, "Configure local node key (24-63 characters)");
enum Language:uint8_t { Polish=0, EnglishUK=1 };
enum TileType:uint8_t { Light=0, Socket=1, Blind=2 };
enum ClockQuality:uint8_t { ClockUnknown=0, ClockApproximate=1, ClockManual=2, ClockNetwork=3 };
struct Tile {
  char name[64], room[64], nodeId[24];
  uint8_t used, type, visible, order;
};
struct Config {
  uint32_t magic;
  char home[64], adminPassword[64];
  char wifiSsid[33], wifiPassword[65];
  uint8_t apWanted;
  char nodes[MAX_NODES][24];
  Tile tiles[MAX_TILES];
};
struct LegacyDevice {char id[24],name[64],room[64];uint8_t visible,order;};
struct LegacyConfig {uint32_t magic;char home[64],adminPassword[64];LegacyDevice node[6];};
struct NodeState {bool seen,on,simulation;int8_t pending;uint32_t lastSeen,sentAt,session;};
struct TileView {Tile tile;bool online,on,pending,simulation;bool timerActive,timerOn;uint32_t timerRemaining;};
static constexpr int MAX_WIFI=16;
// Network task owns the radio and copies results into the UI snapshot.
struct WifiEntry {char ssid[33];int16_t rssi;bool secured;};
struct WifiScanView {WifiEntry item[MAX_WIFI];uint32_t generation;uint8_t state,count;};
enum WifiScanState:uint8_t { ScanIdle,ScanRunning,ScanReady,ScanFailed };
enum WifiTrialState:uint8_t { TrialIdle,TrialConnecting,TrialFailed,TrialSaveFailed };
struct Snapshot {
  char home[64],ssid[33],staIp[24];
  TileView tile[MAX_TILES];
  uint32_t revision;
  uint8_t language;
  uint16_t saverSeconds;
  bool clockAuto;
  WeatherView weather;SceneView scenes[SCENE_COUNT];
  WifiScanView wifi;
  uint8_t wifiTrial;
  char trialSsid[33];
  bool saving;
  bool apActive,apWanted,staConnected,connecting,hasWifiPassword,persistOk,defaultPassword,restarting;
};
enum RequestKind:uint8_t { Control=0,Login=1,SaveNetwork=2,Logout=3,SaveLanguage=4,SaveClock=5,ScanWifi=6,RunScene=7,StartTimer=8,CancelTimer=9 };
struct Request {
  RequestKind kind;
  uint32_t token;
  uint8_t index,target,apWanted;
  char user[24],password[65],ssid[33],date[11],clock[6];
  uint16_t idleSeconds;
};
enum ReplyKind:uint8_t { LoginAccepted,LoginRejected,NetworkSaved,NetworkRejected,SessionExpired,LanguageRejected,ClockRejected,ScanRejected,TimerStarted,TimerCancelled,TimerRejected };
struct Reply {ReplyKind kind;uint32_t token;};

static WebServer server(80);
static Preferences preferences;
static Config config;
static uint8_t language=Polish;
static const char* W(const char* pl,const char* en){return language==EnglishUK?en:pl;}
// Localise only trusted template literals, never user names or input.
static String H(const char* t){
  String out;out.reserve(strlen(t));
  while(*t){
    if(t[0]=='{'&&t[1]=='{'){
      const char* sep=strchr(t+2,'|');const char* end=sep?strstr(sep+1,"}}"):nullptr;
      if(end){const char* a=language==EnglishUK?sep+1:t+2;const char* b=language==EnglishUK?end:sep;while(a<b)out+=*a++;t=end+2;continue;}
    }
    out+=*t++;
  }return out;
}
static NodeState runtime[MAX_NODES];
static uint32_t revision=1;
static bool storageReady=false,persistOk=true,apActive=false,staConnected=false,connecting=false,mdns=false;
static bool restartPending=false,saving=false;
static WifiScanView wifiScan={};
static uint8_t wifiTrial=TrialIdle;
static char trialSsid[33],trialPass[65];
static bool trialAP=false,trialRadioStarted=false;
static uint32_t trialAt=0,scanAt=0;

static constexpr uint16_t saverOptions[]={0,30,60,120,300};
static uint16_t saverSeconds=60;
static constexpr char CLOCK_TZ[]="CET-1CEST,M3.5.0,M10.5.0/3"; // Europe/Warsaw
static constexpr uint32_t CLOCK_MAGIC=0x4F484332;
struct ClockRecord {
  int64_t epoch; // UTC seconds; zero if the time has never been set
  uint32_t magic;
  uint16_t saver;
  uint8_t automatic,quality;
};
static_assert(sizeof(ClockRecord)==16,"ClockRecord layout");
static std::atomic<uint8_t> clockQuality{ClockUnknown};
static bool clockAuto=true,clockSyncStarted=false;

static TaskHandle_t restartWorker=nullptr;
static void (*backlight)(bool)=nullptr;
static uint32_t bootId=0;
static esp_reset_reason_t bootReason=ESP_RST_UNKNOWN;
// Do not change the RGB driver's timing or DMA configuration. Keep the
// manufacturer's working LVGL adapter untouched (as in OneHome 0.2.1).
// Optional hardware backlight is used only around explicit settings saves.
static void quietLCD(){
  if(backlight){backlight(false);vTaskDelay(pdMS_TO_TICKS(40));}
}
static void recoverLCD(){if(backlight)backlight(true);}
static void restartChip(){
  // ESP-IDF resets both CPU cores and reloads the sketch via the bootloader.
  esp_restart();
}
static void restartTask(void*){
  vTaskDelay(pdMS_TO_TICKS(900)); // Allow the HTTP success response to leave.
  restartChip();
  vTaskDelete(nullptr);
}
static uint32_t restartAt=0,staStartedAt=0,staUpAt=0,staLostAt=0;
static char csrf[33],staIp[24];
static QueueHandle_t snapshots=nullptr,requests=nullptr,replies=nullptr;
static uint32_t touchToken=0,touchLoginAt=0,loginBlockedAt=0;
static uint8_t loginFailed=0;
static bool loginBlocked=false;

static void copyText(char* d,size_t n,const char* s){snprintf(d,n,"%s",s?s:"");}
static bool validText(String s,int max=63,bool empty=false){
  if((!empty&&!s.length())||s.length()>(unsigned)max)return false;
  for(unsigned i=0;i<s.length();++i)if((uint8_t)s[i]<32||(uint8_t)s[i]==127)return false;
  return true;
}
static bool validId(const String& id){
  if(id.length()<3||id.length()>23)return false;
  for(unsigned i=0;i<id.length();++i){char c=id[i];if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return false;}
  return true;
}
static void publish();
static void beginConfigSave(){
  saving=true;publish();
  // Give the LVGL task time to render the message before blanking the LCD.
  vTaskDelay(pdMS_TO_TICKS(1600));quietLCD();
}
static void cancelConfigSave(){
  saving=false;recoverLCD();publish();
}
static bool saveConfig(const Config& value,bool reboot=false){
  if(!storageReady){persistOk=false;return false;}
  if(reboot)beginConfigSave();
  persistOk=preferences.putBytes("config2",&value,sizeof(value))==sizeof(value);
  // On an explicit settings save, remain blank only until reset. Never
  // touch the LCD driver during startup or an automatic module discovery.
  if(reboot&&!persistOk)cancelConfigSave();
  return persistOk;
}
static void defaults(){
  memset(&config,0,sizeof(config));config.magic=MAGIC;config.apWanted=1;
  copyText(config.home,sizeof(config.home),"Moj dom");
  copyText(config.adminPassword,sizeof(config.adminPassword),DEFAULT_ADMIN_PASSWORD);
}
static uint8_t readLanguage(Preferences& prefs){
  uint8_t v=Polish;
  if(prefs.getBytesLength("language")==1&&prefs.getBytes("language",&v,1)==1&&v<=EnglishUK)return v;
  return Polish;
}
static bool validSaver(uint16_t seconds){
  for(uint16_t option:saverOptions)if(option==seconds)return true;
  return false;
}
static bool validClockEpoch(int64_t epoch){
  // Include UTC offsets at the edges of the supported local calendar.
  return epoch>=946598400LL&&epoch<4102531200LL&&int64_t(time_t(epoch))==epoch;
}
static bool readClockRecord(Preferences& prefs,ClockRecord& record){
  if(prefs.getBytesLength("clock42")!=sizeof(record)||
     prefs.getBytes("clock42",&record,sizeof(record))!=sizeof(record))return false;
  return record.magic==CLOCK_MAGIC&&validSaver(record.saver)&&record.automatic<=1&&
      record.quality<=ClockNetwork&&
      (record.quality==ClockUnknown?record.epoch==0:validClockEpoch(record.epoch));
}
static uint16_t readSaver(Preferences& prefs){
  ClockRecord record={};if(readClockRecord(prefs,record))return record.saver;
  uint16_t value=60;
  if(prefs.getBytesLength("saver34")==sizeof(value)&&prefs.getBytes("saver34",&value,sizeof(value))==sizeof(value)&&validSaver(value))return value;
  return 60;
}
// One UTC system clock shared by the UI and network task. The local timezone
// is independent of the interface language.
static bool clockParts(tm& out){
  if(clockQuality.load()==ClockUnknown)return false;
  time_t now=time(nullptr);
  return localtime_r(&now,&out)&&out.tm_year>=100&&out.tm_year<=199;
}
static void stopClockSync(){
  if(clockSyncStarted){esp_sntp_stop();clockSyncStarted=false;}
}
static void clockTick(){
  if(!clockAuto||!staConnected){stopClockSync();return;}
  if(!clockSyncStarted){
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTzTime(CLOCK_TZ,"pl.pool.ntp.org","time.cloudflare.com","pool.ntp.org");
    clockSyncStarted=true;
  }
  if(sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED&&validClockEpoch(time(nullptr))){
    if(clockQuality.exchange(ClockNetwork)!=ClockNetwork)Serial.println("[OneHome] Clock: NTP synchronized");
  }
}
static const char* clockStatusText(){
  switch(clockQuality.load()){
    case ClockNetwork:return W("Zsynchronizowano z NTP","Synchronized with NTP");
    case ClockManual:return W("Ustawiono ręcznie","Set manually");
    case ClockApproximate:return W("Czas orientacyjny po restarcie — ustaw lub zsynchronizuj","Approximate time after restart — set or synchronize");
    default:return W("Nie ustawiono czasu","Clock not set");
  }
}
static const char* clockStatusCode(){
  switch(clockQuality.load()){
    case ClockNetwork:return "ntp";
    case ClockManual:return "manual";
    case ClockApproximate:return "approx";
    default:return "unset";
  }
}
static bool applyClockEpoch(time_t epoch){
  timeval tv={epoch,0};return settimeofday(&tv,nullptr)==0;
}
static bool writeClockRecord(uint16_t saver,bool automatic,uint8_t quality,time_t epoch){
  if(quality==ClockUnknown||!validClockEpoch(epoch)){quality=ClockUnknown;epoch=0;}
  ClockRecord record={int64_t(epoch),CLOCK_MAGIC,saver,uint8_t(automatic),quality};
  return preferences.putBytes("clock42",&record,sizeof(record))==sizeof(record);
}
static void restoreClock(){
  stopClockSync();clockQuality.store(ClockUnknown);
  setenv("TZ",CLOCK_TZ,1);tzset();
  clockAuto=true;
  ClockRecord record={};
  if(!storageReady||!readClockRecord(preferences,record))return;
  clockAuto=record.automatic;saverSeconds=record.saver;
  if(record.quality==ClockUnknown)return;
  // A software reset can retain the real RTC-backed POSIX clock. If it
  // has been lost, restore the checkpoint, explicitly marked approximate.
  time_t retained=time(nullptr);
  if(esp_reset_reason()==ESP_RST_SW&&validClockEpoch(retained)){
    clockQuality.store(record.quality);return;
  }
  if(applyClockEpoch(time_t(record.epoch)))clockQuality.store(ClockApproximate);
}
static void checkpointClock(){
  uint8_t q=clockQuality.load();
  if(storageReady&&q!=ClockUnknown&&!writeClockRecord(saverSeconds,clockAuto,q,time(nullptr)))
    Serial.println("[OneHome] Clock checkpoint failed");
}
static void clockStrings(char (&date)[11],char (&clock)[6]){
  tm t={};
  if(clockParts(t)){strftime(date,sizeof(date),"%Y-%m-%d",&t);strftime(clock,sizeof(clock),"%H:%M",&t);}
  else {date[0]=0;copyText(clock,sizeof(clock),"--:--");}
}
static bool leapYear(int y){return y%4==0&&(y%100!=0||y%400==0);}
static int monthDays(int y,int m){
  static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
  return m>=1&&m<=12?days[m-1]+(m==2&&leapYear(y)):0;
}
static bool numberAt(const char* s,int n){
  for(int i=0;i<n;++i)if(s[i]<'0'||s[i]>'9')return false;
  return true;
}
// Allow compact numeric input on the touch keyboard and ISO input on WWW.
static bool parseClock(const char* date,const char* clock,time_t& result){
  char dateISO[11],clockISO[6];
  if(strlen(date)==8&&numberAt(date,8)){
    snprintf(dateISO,sizeof(dateISO),"%.4s-%.2s-%.2s",date,date+4,date+6);date=dateISO;
  }
  if(strlen(clock)==4&&numberAt(clock,4)){
    snprintf(clockISO,sizeof(clockISO),"%.2s:%.2s",clock,clock+2);clock=clockISO;
  }
  if(strlen(date)!=10||strlen(clock)!=5||date[4]!='-'||date[7]!='-'||clock[2]!=':'||
     !numberAt(date,4)||!numberAt(date+5,2)||!numberAt(date+8,2)||!numberAt(clock,2)||!numberAt(clock+3,2))return false;
  int year=atoi(date),month=atoi(date+5),day=atoi(date+8),hour=atoi(clock),minute=atoi(clock+3);
  if(year<2000||year>2099||month<1||month>12||day<1||day>monthDays(year,month)||hour>23||minute>59)return false;
  tm local={};local.tm_year=year-1900;local.tm_mon=month-1;local.tm_mday=day;
  local.tm_hour=hour;local.tm_min=minute;local.tm_isdst=-1;
  result=mktime(&local);
  tm check={};
  // Reject nonexistent local times during the spring DST transition.
  return validClockEpoch(result)&&localtime_r(&result,&check)&&check.tm_year==year-1900&&
      check.tm_mon==month-1&&check.tm_mday==day&&check.tm_hour==hour&&check.tm_min==minute;
}
static void loadExtras();
static void initHistory();
static void resetTimers();
static void loadConfig(){
  defaults();storageReady=preferences.begin("onehome",false);persistOk=storageReady;
  language=storageReady?readLanguage(preferences):uint8_t(Polish);
  saverSeconds=storageReady?readSaver(preferences):60;
  restoreClock();
  if(storageReady&&preferences.getBytesLength("config2")==sizeof(Config)){
    Config saved;
    if(preferences.getBytes("config2",&saved,sizeof(saved))==sizeof(saved)&&saved.magic==MAGIC){
      saved.home[63]=saved.adminPassword[63]=saved.wifiSsid[32]=saved.wifiPassword[64]=0;
      if(strlen(saved.adminPassword)<6)copyText(saved.adminPassword,64,DEFAULT_ADMIN_PASSWORD);
      for(int i=0;i<MAX_NODES;++i)saved.nodes[i][23]=0;
      for(int i=0;i<MAX_TILES;++i){
        Tile& t=saved.tiles[i];t.name[63]=t.room[63]=t.nodeId[23]=0;
        if(t.type>Blind)t.type=Light;
        if(t.order<1||t.order>MAX_TILES)t.order=i+1;
      }
      config=saved;
    }
  }else if(storageReady&&preferences.getBytesLength("config")==sizeof(LegacyConfig)){
    LegacyConfig old;
    if(preferences.getBytes("config",&old,sizeof(old))==sizeof(old)&&old.magic==0x4F484D31){
      old.home[63]=old.adminPassword[63]=0;copyText(config.home,64,old.home);
      if(strlen(old.adminPassword)>=6)
        copyText(config.adminPassword,64,old.adminPassword);
      for(int i=0;i<6;++i){
        LegacyDevice& n=old.node[i];n.id[23]=n.name[63]=n.room[63]=0;
        if(!n.id[0])continue;
        copyText(config.nodes[i],24,n.id);Tile& t=config.tiles[i];
        t.used=1;t.type=Light;t.visible=n.visible;t.order=i+1;
        copyText(t.name,64,n.name);copyText(t.room,64,n.room);copyText(t.nodeId,24,n.id);
      }
      // Migrate in RAM; the next explicit settings save commits config2.
    }
  }
  for(int i=0;i<MAX_NODES;++i){runtime[i]={};runtime[i].pending=-1;}
  loadExtras();initHistory();resetTimers();
}
static int findNode(const String& id){
  if(!id.length())return -1;
  for(int i=0;i<MAX_NODES;++i)if(config.nodes[i][0]&&id==config.nodes[i])return i;
  return -1;
}
static int discover(const String& id){
  int i=findNode(id);if(i>=0)return i;
  for(i=0;i<MAX_NODES;++i)if(!config.nodes[i][0]){
    copyText(config.nodes[i],24,id.c_str());runtime[i]={};runtime[i].pending=-1;
    ++revision;return i; // retain discovery in RAM until next explicit save
  }return -1;
}
static bool online(int i){return i>=0&&runtime[i].seen&&uint32_t(millis()-runtime[i].lastSeen)<6000;}
#include "OneHomeHistory.h"
static bool setCommand(int i,bool on,EventSource source=SrcSystem){
  if(restartPending||saving||!online(i))return false;
  if(runtime[i].pending==-1&&runtime[i].on==on)return true;
  if(runtime[i].pending>=0&&runtime[i].pending!=int(on))losePending(i);
  if(runtime[i].pending!=int(on))addEvent(on?EvRequestOn:EvRequestOff,source,nodeLabel(i),runtime[i].simulation);
  runtime[i].pending=on?1:0;runtime[i].sentAt=millis();pendingSource[i]=source;return true;
}
static bool tileCanControl(int i){
  return i>=0&&i<MAX_TILES&&config.tiles[i].used&&config.tiles[i].type!=Blind&&online(findNode(config.tiles[i].nodeId));
}
static bool tileCommand(int i,bool on,EventSource source=SrcSystem){
  if(!tileCanControl(i))return false;
  return setCommand(findNode(config.tiles[i].nodeId),on,source);
}
static void scheduleRestart(bool saveClock);
#include "OneHomeAutomation.h"
#include "OneHomeTimers.h"
#include "OneHomeOnline.h"
static void publish(){
  for(int i=0;i<MAX_NODES;++i)
    if(!online(i)||(runtime[i].pending>=0&&uint32_t(millis()-runtime[i].sentAt)>10000))losePending(i);
  historyTick();
  Snapshot s={};copyOnlineView(s);copyText(s.home,64,config.home);copyText(s.ssid,33,config.wifiSsid);copyText(s.staIp,24,staIp);
  s.wifi=wifiScan;s.wifiTrial=wifiTrial;copyText(s.trialSsid,sizeof(s.trialSsid),trialSsid);
  s.revision=revision;s.language=language;s.saverSeconds=saverSeconds;s.clockAuto=clockAuto;s.saving=saving;s.apActive=apActive;s.apWanted=config.apWanted;s.staConnected=staConnected;s.connecting=connecting;
  s.hasWifiPassword=config.wifiPassword[0];s.persistOk=persistOk;s.defaultPassword=!strcmp(config.adminPassword,DEFAULT_ADMIN_PASSWORD);s.restarting=restartPending;
  for(int i=0;i<MAX_TILES;++i){
    s.tile[i].tile=config.tiles[i];int n=findNode(config.tiles[i].nodeId);
    if(n>=0&&config.tiles[i].type!=Blind){s.tile[i].online=online(n);s.tile[i].on=runtime[n].on;s.tile[i].pending=runtime[n].pending>=0;s.tile[i].simulation=runtime[n].simulation;}
    if(const DeviceTimer* t=activeTileTimer(i)){s.tile[i].timerActive=true;s.tile[i].timerOn=t->on;s.tile[i].timerRemaining=timerSeconds(*t);}
  }
  if(snapshots)xQueueOverwrite(snapshots,&s);
}
// The AP is a recovery path. It is not turned off until DHCP is successful.
static void ensureAP(){
  if(apActive)return;
  WiFi.mode(config.wifiSsid[0]?WIFI_AP_STA:WIFI_AP);
  IPAddress ip(192,168,4,1);
  apActive=WiFi.softAPConfig(ip,ip,IPAddress(255,255,255,0))&&WiFi.softAP(AP_SSID,AP_PASSWORD,1,0,8);
}
static void applyNetwork(){
  // Keep the configuration network alive while a different router is tested.
  // Stop the station only; AP remains active.
  if(mdns){MDNS.end();mdns=false;}
  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(false,false);
  ensureAP();
  staConnected=false;staIp[0]=0;staUpAt=0;staLostAt=millis();
  if(config.wifiSsid[0]){
    WiFi.setAutoReconnect(true);
    WiFi.begin(config.wifiSsid,config.wifiPassword);
    connecting=true;staStartedAt=millis();
  }else{connecting=false;WiFi.mode(WIFI_AP);}
}
static void scheduleRestart(bool saveClock=true){
  if(!restartPending){
    if(saveClock)checkpointClock();
    cancelTimersForRestart();addEvent(EvRestart,SrcSystem,"OneHome");
    saving=false;restartPending=true;restartAt=millis();
    // Allocate the restart task only after a successful flash write; keep
    // its stack out of internal RAM during normal display/network startup.
    if(xTaskCreate(restartTask,"OH-reset",4096,nullptr,3,&restartWorker)!=pdPASS)restartWorker=nullptr;
  }
}
// A separate 1-byte key preserves the existing config2 binary layout.
static bool updateLanguage(uint8_t next){
  if(next>EnglishUK||!storageReady)return false;
  beginConfigSave();persistOk=preferences.putBytes("language",&next,1)==1;
  if(!persistOk){cancelConfigSave();return false;}
  language=next;++revision;scheduleRestart();publish();return true;
}
static bool updateClock(const char* date,const char* clock,uint16_t seconds,bool automatic){
  if(!storageReady||!validSaver(seconds))return false;
  bool change=date[0]||clock[0];
  time_t epoch=0;
  if(change){
    char oldDate[11],oldClock[6];clockStrings(oldDate,oldClock);
    if(!parseClock(date[0]?date:oldDate,clock[0]?clock:oldClock,epoch))return false;
  }
  beginConfigSave();
  stopClockSync(); // Avoid an NTP correction racing with a manual save.
  timeval oldTime={};gettimeofday(&oldTime,nullptr);
  uint8_t quality=clockQuality.load();
  if(change&&!applyClockEpoch(epoch)){cancelConfigSave();return false;}
  if(change)quality=ClockManual;
  // Commit clock and screensaver atomically in one NVS blob.
  persistOk=writeClockRecord(seconds,automatic,quality,time(nullptr));
  if(!persistOk){if(change)settimeofday(&oldTime,nullptr);cancelConfigSave();return false;}
  clockAuto=automatic;clockQuality.store(quality);
  saverSeconds=seconds;++revision;scheduleRestart(false);publish();return true;
}
static bool networkCandidate(Config& next,String ssid,String password,bool keep,bool apWanted){
  if(!validText(ssid,32,true)||(!ssid.length()&&!apWanted))return false;
  next=config;
  if(keep&&!password.length()&&ssid==config.wifiSsid)password=config.wifiPassword;
  if(!ssid.length())password="";
  if(password.length()&&(password.length()<8||password.length()>63))return false;
  if(!validText(password,63,true))return false;
  copyText(next.wifiSsid,33,ssid.c_str());copyText(next.wifiPassword,65,password.c_str());next.apWanted=apWanted;
  return true;
}
static bool updateNetwork(String ssid,String password,bool keep,bool apWanted){
  Config next;
  if(!networkCandidate(next,ssid,password,keep,apWanted))return false;
  if(!saveConfig(next,true))return false;
  config=next;++revision;
  // Commit only after the caller validates the candidate. Keep recovery AP until reboot.
  scheduleRestart();publish();return true;
}
static void addWifiResult(const String& name,int32_t rssi,bool secured){
  if(!validText(name,32)||name==AP_SSID)return;
  // Merge multiple BSSIDs advertising the same SSID, retaining strongest.
  int index=-1;
  for(int i=0;i<wifiScan.count;++i)if(name==wifiScan.item[i].ssid){index=i;break;}
  if(index>=0){
    if(wifiScan.item[index].rssi>=rssi)return;
  }else if(wifiScan.count<MAX_WIFI)index=wifiScan.count++;
  else{
    index=wifiScan.count-1;
    if(wifiScan.item[index].rssi>=rssi)return;
  }
  WifiEntry entry={};copyText(entry.ssid,sizeof(entry.ssid),name.c_str());
  entry.rssi=(int16_t)rssi;entry.secured=secured;
  // Arrays are always ordered by descending RSSI.
  while(index>0&&wifiScan.item[index-1].rssi<entry.rssi){wifiScan.item[index]=wifiScan.item[index-1];--index;}
  wifiScan.item[index]=entry;
}
static void finishWifiScan(int16_t result){
  wifiScan.count=0;
  if(result>=0)for(int i=0;i<result&&i<256;++i)
    addWifiResult(WiFi.SSID(i),WiFi.RSSI(i),WiFi.encryptionType(i)!=WIFI_AUTH_OPEN);
  WiFi.scanDelete();
  wifiScan.state=result>=0?ScanReady:ScanFailed;++wifiScan.generation;
  if(!config.wifiSsid[0]){
    if(apActive)WiFi.mode(WIFI_AP);
  }else{
    WiFi.setAutoReconnect(true);
    if(WiFi.status()!=WL_CONNECTED){WiFi.begin(config.wifiSsid,config.wifiPassword);staStartedAt=millis();connecting=true;}
  }
  publish();
}
static bool startWifiScan(){
  if(restartPending||saving||wifiTrial==TrialConnecting)return false;
  if(wifiScan.state==ScanRunning)return true;
  // A scan must not compete with a station association or disable AP.
  WiFi.setAutoReconnect(false);
  if(WiFi.status()!=WL_CONNECTED)WiFi.disconnect(false,false);
  WiFi.mode(apActive?WIFI_AP_STA:WIFI_STA);
  WiFi.scanDelete();wifiScan.count=0;wifiScan.state=ScanRunning;++wifiScan.generation;scanAt=millis();
  int16_t result=WiFi.scanNetworks(true,false);
  if(result!=WIFI_SCAN_RUNNING)finishWifiScan(result);
  else publish();
  return true;
}
static void scanTick(){
  int16_t result=WiFi.scanComplete();
  if(result!=WIFI_SCAN_RUNNING)finishWifiScan(result);
  else if(uint32_t(millis()-scanAt)>22000){ // SDK normally times out first
    // Stop the SDK scan before freeing its result storage.
    esp_wifi_scan_stop();finishWifiScan(WIFI_SCAN_FAILED);
  }
}
// Wait for the new router to assign an IP before persisting a candidate.
// This is asynchronous: LCD and HTTP continue working while the radio tries.
static bool requestNetwork(String ssid,String password,bool keep,bool apWanted){
  if(!storageReady||restartPending||saving||wifiTrial==TrialConnecting||wifiScan.state==ScanRunning)return false;
  Config next;
  if(!networkCandidate(next,ssid,password,keep,apWanted))return false;
  if(!next.wifiSsid[0]||
     (staConnected&&strcmp(next.wifiSsid,config.wifiSsid)==0&&strcmp(next.wifiPassword,config.wifiPassword)==0)){
    return updateNetwork(next.wifiSsid,next.wifiPassword,false,next.apWanted);
  }
  copyText(trialSsid,sizeof(trialSsid),next.wifiSsid);
  copyText(trialPass,sizeof(trialPass),next.wifiPassword);trialAP=next.apWanted;
  wifiTrial=TrialConnecting;trialRadioStarted=false;trialAt=millis();publish();return true;
}
static void failTrial(uint8_t kind){
  wifiTrial=kind;trialRadioStarted=false;memset(trialPass,0,sizeof(trialPass));
  // Restore the last saved router profile and keep recovery AP alive.
  applyNetwork();publish();
}
static void trialTick(){
  if(!trialRadioStarted){
    // Give the HTTP response a chance to reach a browser on the old WLAN.
    if(uint32_t(millis()-trialAt)<500)return;
    ensureAP();WiFi.mode(WIFI_AP_STA);WiFi.setAutoReconnect(false);
    if(mdns){MDNS.end();mdns=false;}
    WiFi.disconnect(false,false);staConnected=false;staIp[0]=0;connecting=true;
    WiFi.begin(trialSsid,trialPass);trialRadioStarted=true;trialAt=millis();publish();return;
  }
  if(WiFi.status()==WL_CONNECTED&&WiFi.SSID()==trialSsid){
    String ip=WiFi.localIP().toString();
    if(ip!="0.0.0.0"){
      staConnected=true;connecting=false;copyText(staIp,sizeof(staIp),ip.c_str());
      // Do not publish a successful connection until saving succeeds.
      if(updateNetwork(trialSsid,trialPass,false,trialAP)){
        memset(trialPass,0,sizeof(trialPass));wifiTrial=TrialIdle;trialRadioStarted=false;return;
      }
      failTrial(TrialSaveFailed);return;
    }
  }
  if(uint32_t(millis()-trialAt)>=22000)failTrial(TrialFailed);
}
static void networkTick(){
  uint32_t now=millis();
  if(restartPending){
    if(!restartWorker&&uint32_t(now-restartAt)>=1500)restartChip(); // fallback even if worker creation failed
    return;
  }
  if(wifiTrial==TrialConnecting){trialTick();return;}
  if(wifiScan.state==ScanRunning){scanTick();return;}
  bool connected=config.wifiSsid[0]&&WiFi.status()==WL_CONNECTED;
  if(connected){
    String ip=WiFi.localIP().toString();
    if(ip=="0.0.0.0")connected=false;
    else if(!staConnected||strcmp(staIp,ip.c_str())){
      copyText(staIp,24,ip.c_str());staUpAt=now;staConnected=true;connecting=false;
      if(mdns)MDNS.end();mdns=MDNS.begin("onehome");if(mdns)MDNS.addService("http","tcp",80);
    }
  }
  if(!connected){
    if(staConnected){staConnected=false;staLostAt=now;staIp[0]=0;if(mdns){MDNS.end();mdns=false;}}
    if(config.wifiSsid[0])connecting=uint32_t(now-staStartedAt)<18000;
    else connecting=false;
    if(!apActive&&uint32_t(now-staLostAt)>=8000)ensureAP();
    if(config.wifiSsid[0]&&uint32_t(now-staStartedAt)>=30000){
      WiFi.begin(config.wifiSsid,config.wifiPassword);staStartedAt=now;
    }
  }
  clockTick();
  if(config.apWanted&&!apActive)ensureAP();
  // Delay allows upgraded XIAO nodes to receive LAN settings over the setup network.
  if(!config.apWanted&&apActive&&staConnected&&uint32_t(now-staUpAt)>=15000){
    WiFi.softAPdisconnect(false);WiFi.mode(WIFI_STA);apActive=false;
  }
}
static void issueReply(ReplyKind kind,uint32_t token=0){Reply r={kind,token};xQueueSend(replies,&r,pdMS_TO_TICKS(40));}
static bool touchAuthorized(uint32_t token){
  return token&&token==touchToken&&uint32_t(millis()-touchLoginAt)<10UL*60UL*1000UL;
}
static void processTouch(const Request& r){
  if(restartPending)return;
  if(r.kind==RunScene){if(r.token==revision)runScene(r.index,SrcTouch);return;}
  if(r.kind==Control){if(r.token==revision)tileCommand(r.index,r.target,SrcTouch);return;}
  if(r.kind==StartTimer||r.kind==CancelTimer){
    bool ok=r.token==revision&&(r.kind==StartTimer?(r.target<=1&&startDeviceTimer(r.index,r.idleSeconds,r.target!=0,SrcTouch)):cancelDeviceTimer(r.index,SrcTouch));
    publish();issueReply(ok?(r.kind==StartTimer?TimerStarted:TimerCancelled):TimerRejected,r.index);return;
  }
  if(r.kind==Login){
    if(loginBlocked&&uint32_t(millis()-loginBlockedAt)<30000){issueReply(LoginRejected);return;}
    if(loginBlocked){loginBlocked=false;loginFailed=0;}
    if(!strcmp(r.user,"admin")&&!strcmp(r.password,config.adminPassword)){
      touchToken=esp_random();if(!touchToken)touchToken=1;touchLoginAt=millis();loginFailed=0;
      addEvent(EvLogin,SrcTouch);issueReply(LoginAccepted,touchToken);
    }else{
      if(++loginFailed>=5){loginBlocked=true;loginBlockedAt=millis();}
      addEvent(EvLoginFail,SrcTouch);issueReply(LoginRejected);
    }return;
  }
  if(!touchAuthorized(r.token)){issueReply(SessionExpired);return;}
  if(r.kind==Logout){touchToken=0;return;}
  if(r.kind==ScanWifi){if(!startWifiScan())issueReply(ScanRejected,r.token);return;}
  if(wifiTrial==TrialConnecting){
    if(r.kind==SaveNetwork)issueReply(NetworkRejected,r.token);
    else if(r.kind==SaveLanguage)issueReply(LanguageRejected,r.token);
    else if(r.kind==SaveClock)issueReply(ClockRejected,r.token);
    return;
  }
  if(r.kind==SaveClock){if(!updateClock(r.date,r.clock,r.idleSeconds,r.target!=0))issueReply(ClockRejected,r.token);return;}
  if(r.kind==SaveLanguage){if(!updateLanguage(r.target))issueReply(LanguageRejected,r.token);return;}
  if(r.kind==SaveNetwork){
    bool ok=requestNetwork(r.ssid,r.password,r.target!=0,r.apWanted);
    if(ok){touchLoginAt=millis();if(restartPending)issueReply(NetworkSaved,r.token);}
    else issueReply(NetworkRejected,r.token);
  }
}
static bool admin(){
  if(server.authenticate("admin",config.adminPassword))return true;
  server.requestAuthentication();return false;
}
static bool postAdmin(){
  if(!admin())return false;
  if(restartPending){server.send(503,"text/plain; charset=utf-8",W("OneHome uruchamia się ponownie. Poczekaj chwilę.","OneHome is restarting. Please wait."));return false;}
  if(wifiTrial==TrialConnecting){server.send(409,"text/plain; charset=utf-8",W("Trwa laczenie z Wi-Fi. Poczekaj.","Wi-Fi connection is in progress. Please wait."));return false;}
  if(server.arg("csrf")!=csrf){server.send(403,"text/plain",W("Nieprawidłowy token formularza","Invalid form token"));return false;}
  return true;
}
static String escaped(const char* text){
  String out;
  while(*text){switch(*text){
    case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;
    case '"':out+="&quot;";break;case '\'':out+="&#39;";break;default:out+=*text;break;
  }++text;}return out;
}
static String tokenInput(){return String("<input type='hidden' name='csrf' value='")+csrf+"'>";}
static void redirect(){server.sendHeader("Location","/",true);server.send(303,"text/plain","");}
static void restartPage(){
  server.sendHeader("Cache-Control","no-store");
  server.send(200,"text/html; charset=utf-8",H(R"OH(<!doctype html><html lang="{{pl|en-GB}}"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>OneHome — restart</title><style>body{margin:0;background:#081422;color:#eaf1fa;font:17px system-ui,Arial,sans-serif;display:grid;place-items:center;min-height:100vh}main{max-width:440px;margin:20px;padding:32px;background:#1a293e;border:1px solid #34445e;border-radius:20px}h1{font-size:25px}p{line-height:1.55;color:#aab8cf}a{display:inline-block;background:#3677f6;color:white;text-decoration:none;padding:12px 18px;border-radius:9px}</style><main><small>OneHome | by Supercode Polska</small><h1>{{Ustawienia zapisane|Settings saved}}</h1><p>{{Centrala zostanie ponownie uruchomiona. Poczekaj, aż ekran i sieć wrócą do działania.|The controller will restart. Wait for the display and network to come back online.}}</p><p>{{Jeśli zmieniłeś ustawienia Wi-Fi, sprawdź nowy adres IP na wyświetlaczu.|If you changed the Wi-Fi settings, check the new IP address on the display.}}</p><a href="/">{{Wróć do panelu po restarcie|Return to the panel after the restart}}</a></main></html>)OH"));
}
static const char* typeName(uint8_t t){return t==Light?W("Światło","Light"):t==Socket?W("Gniazdko","Socket"):W("Roleta","Blind");}
static const char* typeClass(uint8_t t){return t==Light?"light":t==Socket?"socket":"blind";}
static String hexEncode(const char* in){
  const char* digits="0123456789ABCDEF";String out;
  while(*in){uint8_t c=*in++;out+=digits[c>>4];out+=digits[c&15];}return out;
}
static bool relayId(const char* id){
  if(strlen(id)!=20||strncmp(id,"XIAO-",5)||id[17]!='-'||id[18]!='R'||id[19]<'1'||id[19]>'8')return false;
  for(int k=5;k<17;++k)if(!((id[k]>='0'&&id[k]<='9')||(id[k]>='A'&&id[k]<='F')))return false;
  return true;
}
static bool baseId(const String& id){
  if(id.length()!=17)return false;
  char channel[24];snprintf(channel,sizeof(channel),"%s-R1",id.c_str());return relayId(channel);
}
static bool parseSession(const String& s,uint32_t& result){
  if(s.length()!=8)return false;
  result=0;
  for(int i=0;i<8;++i){char c=s[i];int v=c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;if(v<0)return false;result=(result<<4)|v;}
  return result!=0;
}
static void appendProfile(String& reply){
  IPAddress remote=server.client().remoteIP();
  IPAddress local=server.client().localIP();
  if(apActive&&staConnected&&wifiTrial!=TrialConnecting&&config.wifiSsid[0]&&local[0]==192&&local[1]==168&&local[2]==4&&local[3]==1
      &&remote[0]==192&&remote[1]==168&&remote[2]==4){
    reply+="\n"+hexEncode(config.wifiSsid)+"\n"+hexEncode(config.wifiPassword)+"\n"+staIp;
  }
}
static void heartbeat8(){
  if(!server.authenticate("onehome-node",NODE_KEY)){server.requestAuthentication();return;}
  if(restartPending){server.send(200,"text/plain","8:KKKKKKKK");return;}
  const String id=server.arg("id"),state=server.arg("state"),mode=server.arg("mode");
  uint32_t session;
  if(!baseId(id)||state.length()!=8||(mode!="test"&&mode!="gpio")||!parseSession(server.arg("boot"),session)){
    server.send(400,"text/plain","Invalid relay module");return;
  }
  for(int k=0;k<8;++k)if(state[k]!='0'&&state[k]!='1'){server.send(400,"text/plain","Invalid relay state");return;}
  String reply="8:";
  for(int k=0;k<8;++k){
    char channel[24];snprintf(channel,sizeof(channel),"%s-R%d",id.c_str(),k+1);
    int i=discover(channel);
    if(i<0){reply+='K';continue;}
    observeNode(i,state[k]=='1',session,mode=="test");
    NodeState& r=runtime[i];
    reply+=r.pending<0?'K':r.pending==1?'1':'0';
  }
  appendProfile(reply);publish();server.send(200,"text/plain",reply);
}
static void heartbeat(){
  if(!server.authenticate("onehome-node",NODE_KEY)){server.requestAuthentication();return;}
  if(restartPending){server.send(200,"text/plain","KEEP");return;}
  String id=server.arg("id"),state=server.arg("state");
  if(!validId(id)||relayId(id.c_str())||(state!="0"&&state!="1")){server.send(400,"text/plain","Invalid node");return;}
  int i=discover(id);if(i<0){server.send(409,"text/plain","Node limit");return;}
  observeNode(i,state=="1",0,false);
  NodeState& r=runtime[i];
  String reply=r.pending<0?"KEEP":r.pending==1?"ON":"OFF";
  // Legacy LED nodes retain the original one-channel protocol.
  if(server.arg("v")=="2")appendProfile(reply);
  publish();server.send(200,"text/plain",reply);
}
static bool validTile(int slot){
  if(slot<0||slot>=MAX_TILES)return false;
  return config.tiles[slot].used;
}
static String controllerName(int n){
  String name=config.nodes[n];
  if(relayId(config.nodes[n])){
    name=String(W("Przekaźnik ","Relay "))+config.nodes[n][19]+" / "+config.nodes[n];
    if(online(n)&&runtime[n].simulation)name+=" [TEST]";
  }
  return name;
}
static void tileFields(String& h,const Tile& t){
  h+=H("<div class='fields'><div><label>{{Nazwa kafelka|Tile name}}</label><input name='name' required maxlength='24' value='")+escaped(t.name)+"'></div>";
  h+=H("<div><label>{{Pomieszczenie|Room}}</label><input name='room' required maxlength='24' value='")+escaped(t.room)+"'></div>";
  h+=H("<div><label>{{Typ urządzenia|Device type}}</label><select name='type'>");
  for(int k=0;k<3;++k){h+="<option value='"+String(k)+"'";if(t.type==k)h+=" selected";h+=">"+String(typeName(k))+"</option>";}
  h+=H("</select></div><div><label>{{Sterownik / kanał|Controller / channel}}</label><select name='node'><option value=''>{{Bez przypisania|Unassigned}}</option>");
  for(int n=0;n<MAX_NODES;++n)if(config.nodes[n][0]){
    h+="<option value='"+String(config.nodes[n])+"'";
    if(!strcmp(config.nodes[n],t.nodeId))h+=" selected";
    h+=">"+controllerName(n)+(online(n)?" (online)":" (offline)")+"</option>";
  }
  h+=H("</select></div><div><label>{{Kolejność (1–12)|Order (1–12)}}</label><input name='order' type='number' min='1' max='12' required value='")+String(t.order)+"'></div>";
  h+="<label class='check'><input name='visible' type='checkbox' value='1'";
  if(t.visible)h+=" checked";
  h+=H("> {{Pokaż na pulpicie|Show on dashboard}}</label></div>");
}
static String revisionInput(){return String("<input type='hidden' name='rev' value='")+revision+"'>";}
static bool revisionValid(){
  if(!server.hasArg("rev")||(uint32_t)server.arg("rev").toInt()!=revision){
    server.send(409,"text/plain; charset=utf-8",W("Konfiguracja zmieniła się. Wróć i odśwież stronę.","Configuration has changed. Go back and refresh the page."));return false;
  }return true;
}
#include "OneHomeExtraWeb.h"
#include "OneHomeActivityWeb.h"
static void webHome(){
  if(!admin())return;
  if(restartPending){restartPage();return;}
  String h;h.reserve(32000);
  h+=H(R"OH(<!doctype html><html lang="{{pl|en-GB}}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OneHome | by Supercode Polska</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#081422;color:#eaf1fa;font:15px system-ui,Arial,sans-serif}
header{background:#121d30;border-bottom:1px solid #29374d;padding:22px max(5%,calc((100vw - 1060px)/2));display:flex;align-items:center;justify-content:space-between;gap:12px}
.brand{font-size:27px;font-weight:800;letter-spacing:-.8px}.brandlockup{display:flex;align-items:center;gap:12px}.brandlockup img{width:44px;height:44px}.device-icon{width:44px;height:44px;background-color:#0b1929;border-radius:12px;background-repeat:no-repeat;background-position:center;background-size:30px;flex-shrink:0}.device-head{display:flex;gap:12px;align-items:center}.device-head strong{overflow-wrap:anywhere}.brand span{color:#5eead4}header small{display:block;color:#aab8cf;margin-top:3px}
main{max-width:1060px;margin:auto;padding:24px 18px 48px}h1{font-size:29px;margin:0 0 7px}h2{font-size:21px;margin:28px 0 14px}p{color:#a7b6cc;line-height:1.55}.sub{margin-top:4px}
nav{display:flex;gap:9px;flex-wrap:wrap;margin:20px 0}
section,.device{background:#132438;border:1px solid #263d52;border-radius:16px;padding:20px;margin-bottom:12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:12px}.device{margin:0}.device strong{font-size:19px}
.status{color:#a7b6cc;font-size:13px;font-weight:600;margin:8px 0 12px}.online{color:#5ee3a1}
.actions{display:flex;gap:10px;flex-wrap:wrap;align-items:center}button,.button{border:0;border-radius:10px;padding:11px 17px;font:inherit;font-weight:650;cursor:pointer;background:#2365c9;color:#fff;text-decoration:none}
button.secondary,.button.secondary{background:#293b57;color:#e5f0ff}button:disabled{opacity:.42;cursor:not-allowed}.danger{background:#633145;color:#ffdae3}
label{display:block;font-weight:650;font-size:13px;margin:10px 0 5px}input:not([type=checkbox]),select{border:1px solid #40526f;border-radius:10px;padding:12px;width:100%;font:inherit;background:#101b2c;color:#eaf1fa}
.fields{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:12px}.check{margin:16px 0;display:flex;align-items:center;gap:8px}.muted{color:#95a7c0;font-size:13px}.note{background:#1b3354;padding:14px;border-radius:12px;font-size:14px}.warning{background:#45371c;color:#ffdf91;padding:14px;border-radius:10px}
.row{display:flex;align-items:center;justify-content:space-between;gap:12px}.tag{padding:5px 9px;border-radius:20px;background:#213b60;color:#a7ceff;font-size:12px;font-weight:700}
footer{margin-top:32px;font-size:12px;color:#95a7c0}details summary{cursor:pointer;font-size:17px;font-weight:650}
@media(max-width:700px){.fields{grid-template-columns:1fr}header{padding:18px}}
.device-icon.light{background-image:url(')OH");h+=OneHomeAssets::lightPng;h+=R"OH(')}
.device-icon.socket{background-image:url(')OH";h+=OneHomeAssets::socketPng;h+=R"OH(')}
.device-icon.blind{background-image:url(')OH";h+=OneHomeAssets::blindPng;h+=R"OH(')}
</style></head><body><header><div class="brandlockup"><img alt="" src=")OH";h+=OneHomeAssets::markPng;h+=H(R"OH("><div><div class="brand">One<span>Home</span></div><small>by Supercode Polska</small></div></div><a class="button secondary" href="/">{{Odśwież|Refresh}}</a></header><main>
<h1>{{Panel zarządzania|Management panel}}</h1>
<nav><a class="button secondary" href="#dashboard">{{Sterowanie|Controls}}</a><a class="button secondary" href="/automation">{{Sceny i harmonogramy|Scenes and schedules}}</a><a class="button secondary" href="/timers">{{Timery|Timers}}</a><a class="button secondary" href="/history">{{Historia zdarzeń|Event history}}</a><a class="button secondary" href="/online">{{Pogoda|Weather}}</a><a class="button secondary" href="#tiles">{{Kafelki|Tiles}}</a><a class="button secondary" href="#network" onclick="scanWifi()">{{Sieć / Wi-Fi|Network / Wi-Fi}}</a><a class="button secondary" href="#account">System</a><a class="button secondary" href="#language">{{Język|Language}}</a><a class="button secondary" href="#clock">{{Zegar|Clock}}</a></nav>
)OH");
  if(!strcmp(config.adminPassword,DEFAULT_ADMIN_PASSWORD))h+=H("<p class='warning'>{{Używasz domyślnego hasła administratora. Zmień je przed podłączeniem do sieci domowej.|You are using the default administrator password. Change it before connecting to your home network.}}</p>");
  if(!persistOk)h+=H("<p class='warning'>{{Błąd zapisu konfiguracji w pamięci NVS.|Could not save configuration to NVS.}}</p>");
  h+=H("<h2 id='dashboard'>{{Sterowanie urządzeniami|Device controls}}</h2><div class='grid'>");
  int count=0;
  for(int i=0;i<MAX_TILES;++i){
    const Tile& t=config.tiles[i];if(!t.used)continue;++count;
    int n=findNode(t.nodeId);bool ready=t.type!=Blind&&online(n);
    h+="<div class='device'><div class='row'><div class='device-head'><span aria-hidden='true' class='device-icon "+String(typeClass(t.type))+"'></span><strong>"+escaped(t.name)+"</strong></div><span class='tag'>"+String(typeName(t.type))+"</span></div>";
    h+="<p class='sub'>"+escaped(t.room)+"</p><div class='status' data-status='"+String(i)+"'>";
    if(t.type==Blind)h+=W("Brak obsługi sterownika rolety","No blind controller available");
    else if(n<0)h+=W("Brak sterownika","No controller");
    else if(!ready)h+="Offline";
    else {
      if(runtime[n].simulation)h+="TEST · ";
      h+=runtime[n].pending>=0?W("Oczekuje na potwierdzenie","Awaiting confirmation"):runtime[n].on?W("Online · włączone","Online · on"):W("Online · wyłączone","Online · off");
    }
    h+="</div>";
    if(t.type!=Blind){
      h+="<form class='actions' method='post' action='/command'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(i)+"'>";
      h+="<button name='target' value='1' data-control='"+String(i)+"'";
      if(!ready||runtime[n].pending>=0)h+=" disabled";
      h+=H(">{{Włącz|Turn on}}</button><button name='target' value='0' class='secondary' data-control='")+String(i)+"'";
      if(!ready||runtime[n].pending>=0)h+=" disabled";
      h+=H(">{{Wyłącz|Turn off}}</button></form>");
      if(t.nodeId[0])h+="<p><a href='/timers#timer-"+String(i)+"'>"+String(W("Timer","Timer"))+"</a></p>";
    }else h+=H("<p class='muted'>{{Kafelek przygotowany. Sterowanie wymaga dedykowanego modułu rolety.|Tile ready. Control requires a dedicated blind controller.}}</p>");
    h+="</div>";
  }
  if(!count)h+=H("<section>{{Nie ma jeszcze kafelków. Dodaj pierwszy poniżej.|No tiles yet. Add your first one below.}}</section>");
  h+="</div>";
  if(extras.weatherEnabled)h+="<section><strong>"+String(W("Pogoda","Weather"))+"</strong><p>"+escaped(weatherSummary(weather,language==EnglishUK).c_str())+"</p><a href='/online'>"+String(W("Ustawienia pogody","Weather settings"))+"</a></section>";
  h+="<section><div class='row'><strong>"+String(W("Sceny","Scenes"))+"</strong><a href='/automation'>"+String(W("Zarzadzaj","Manage"))+"</a></div><div class='actions'>";
  for(int i=0;i<SCENE_COUNT;i++)if(extras.scenes[i].id){
    h+="<form method='post' action='/scene/run'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(i)+"'><button";
    if(!sceneReady(i))h+=" disabled";
    h+=">"+escaped(extras.scenes[i].name)+"</button></form>";
  }
  h+="</div></section>";
  h+=H("<h2 id='tiles'>{{Kafelki|Tiles}}</h2><section><details open><summary>{{Dodaj kafelek|Add tile}}</summary><form method='post' action='/tile/add'>")+tokenInput()+revisionInput();
  Tile blank={};blank.type=Light;blank.visible=1;blank.order=count<MAX_TILES?count+1:MAX_TILES;copyText(blank.room,64,W("Salon","Living room"));
  tileFields(h,blank);h+="<button type='submit'";if(count>=MAX_TILES)h+=" disabled";h+=H(">{{Dodaj kafelek|Add tile}}</button></form></details></section>");
  for(int i=0;i<MAX_TILES;++i)if(config.tiles[i].used){
    Tile& t=config.tiles[i];h+="<section><div class='row'><strong>"+escaped(t.name)+"</strong><span class='tag'>"+String(typeName(t.type))+"</span></div>";
    h+="<form method='post' action='/tile/save'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(i)+"'>";
    tileFields(h,t);h+=H("<button>{{Zapisz kafelek|Save tile}}</button></form>");
    h+="<form method='post' action='/tile/remove' style='margin-top:10px'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(i)+H("'><button class='danger' onclick='return confirm(&quot;{{Usunąć ten kafelek?|Remove this tile?}}&quot;)'>{{Usuń|Remove}}</button></form></section>");
  }
  h+=H("<section><strong>{{Wykryte moduły i kanały|Discovered modules and channels}}</strong>");
  bool any=false;for(int n=0;n<MAX_NODES;++n)if(config.nodes[n][0]){
    any=true;
    h+="<div class='row' style='margin-top:12px'><span class='muted'>"+controllerName(n)+(online(n)?" · Online":" · Offline")+"</span>";
    bool bound=false;for(int i=0;i<MAX_TILES;++i)if(config.tiles[i].used&&!strcmp(config.tiles[i].nodeId,config.nodes[n]))bound=true;
    if(!bound&&!online(n))h+="<form method='post' action='/node/remove'>"+tokenInput()+revisionInput()+"<input type='hidden' name='id' value='"+String(config.nodes[n])+H("'><button class='danger'>{{Usuń|Remove}}</button></form>");
    h+="</div>";
  }if(!any)h+=H("<p>{{Uruchom XIAO z firmware OneHome, a jego ID pojawi się po odświeżeniu.|Start the XIAO with OneHome firmware. Its ID will appear after refreshing.}}</p>");
  h+=H("<p class='muted'>{{Limit: 12 kafelków i 12 kanałów łącznie. Każdy kanał przypisz do jednego kafelka. TEST oznacza symulację bez sterowania pinami przekaźników.|Limit: 12 tiles and 12 channels in total. Assign each channel to one tile. TEST means simulation without relay GPIO control.}}</p></section>");
  h+=H("<h2 id='network'>{{Sieć / Wi-Fi|Network / Wi-Fi}}</h2><section><div class='row'><strong>{{Połączenie z routerem|Router connection}}</strong><span id='sta' class='tag'>");
  h+=staConnected?String(staIp):connecting?W("Łączenie…","Connecting…"):W("Niepołączono","Not connected");
  h+=H("</span></div><p id='wifi-connection'>");
  if(wifiTrial==TrialConnecting)h+=H("{{Łączenie z routerem…|Connecting to router…}}");
  else if(wifiTrial==TrialFailed)h+=H("{{Nie udało się połączyć. Sprawdź hasło i zasięg. Zachowano poprzednią konfigurację.|Could not connect. Check the password and signal. Previous settings kept.}}");
  else if(wifiTrial==TrialSaveFailed)h+=H("{{Błąd zapisu. Zachowano poprzednią konfigurację.|Save failed. Previous settings kept.}}");
  h+=H("</p><div class='row'><strong>{{Dostępne sieci Wi-Fi (2,4 GHz)|Available Wi-Fi networks (2.4 GHz)}}</strong><button id='wifi-rescan' class='secondary' type='button' onclick='scanWifi()'>{{Skanuj ponownie|Scan again}}</button></div><label for='wifi-list'>{{Wybierz sieć|Choose a network}}</label><select id='wifi-list' onchange='chooseWifi()'><option value=''>{{Wyszukaj sieci|Find networks}}</option></select><p class='muted' id='wifi-scan-status'></p><p>{{Adres centrali w sieci OneHome: http://192.168.4.1 (gdy AP aktywny).|Controller address on the OneHome network: http://192.168.4.1 (when the AP is active).}}</p><form id='wifi-form' method='post' action='/network'>")+tokenInput()+revisionInput();
  h+=H("<div class='fields'><div><label>{{SSID (nazwa sieci 2,4 GHz)|SSID (2.4 GHz network name)}}</label><input id='wifi-ssid' name='ssid' maxlength='32' value='")+escaped(config.wifiSsid)+"'></div>";
  h+=H("<div><label>{{Hasło Wi-Fi|Wi-Fi password}}</label><input id='wifi-password' name='password' type='password' maxlength='63' autocomplete='new-password' placeholder='{{Puste = zostaw obecne hasło|Blank = keep current password}}'></div>");
  h+="<label class='check'><input type='checkbox' name='ap' value='1'";
  if(config.apWanted)h+=" checked";h+=H("> {{Nadawaj OneHome-Setup|Broadcast OneHome-Setup}}</label></div>");
  h+=H("<label class='check'><input type='checkbox' id='wifi-clear' name='clear' value='1'> {{Wyczyść zapisane hasło Wi-Fi (sieć otwarta)|Clear saved Wi-Fi password (open network)}}</label>");
  h+=H("<p class='note'>{{AP wyłączy się dopiero po uzyskaniu adresu IP z routera i 15 sekundach stabilnego połączenia. W razie utraty LAN centrala uruchomi awaryjne Wi-Fi.|The AP switches off only after receiving an IP address from the router and maintaining a stable connection for 15 seconds. If LAN is lost, the controller starts recovery Wi-Fi.}}</p>");
  h+=H("<button id='wifi-connect'>{{Połącz i zapisz|Connect and save}}</button></form></section>");
  h+=H("<h2 id='account'>System</h2><section><div class='row'><strong>{{Informacje o centrali|Controller information}}</strong><span class='tag'>v") + String(ONEHOME_VERSION) + H("</span></div><p>{{Identyfikator uruchomienia: |Boot identifier: }}")+String(bootId)+H("<br>{{Ostatni reset: |Last reset: }}")+String(bootReason==ESP_RST_SW?W("Restart programowy (ESP_RST_SW)","Software restart (ESP_RST_SW)"):W("Inny / zasilanie","Other / power-on"))+H("<br>{{Ochrona LCD: |LCD protection: }}")+String(backlight?W("Wygaszanie podczas zapisu (RGB fabryczne)","Backlight blanked during saves (factory RGB)"):W("RGB fabryczne, bez wygaszania","Factory RGB, no blanking"))+H("<br>{{Czas pracy: |Uptime: }}<span id='uptime'>")+String(millis()/1000)+"</span> s</p></section><section><form method='post' action='/system'>"+tokenInput()+revisionInput();
  h+=H("<label>{{Nazwa domu|Home name}}</label><input name='home' maxlength='24' required value='")+escaped(config.home)+"'>";
  h+=H("<label>{{Nowe hasło administratora (opcjonalnie)|New administrator password (optional)}}</label><input name='adminNew' type='password' minlength='8' maxlength='63' autocomplete='new-password' placeholder='{{Puste = bez zmian|Blank = unchanged}}'><p class='muted'>{{Po zmianie hasła zaloguj się ponownie.|Sign in again after changing the password.}}</p><button>{{Zapisz|Save}}</button></form></section>");
  h+=H("<h2 id='language'>{{Język|Language}}</h2><section><form method='post' action='/language'>")+tokenInput()+revisionInput();
  h+=H("<label>{{Język interfejsu|Interface language}}</label><select name='language'><option value='pl'");if(language==Polish)h+=" selected";
  h+=">Polski (PL)</option><option value='en-GB'";if(language==EnglishUK)h+=" selected";
  h+=H(" >{{Angielski (Wielka Brytania)|English (United Kingdom)}}</option></select>");
  h+=H("<p class='muted'>{{Zmiana dotyczy ekranu i panelu WWW. Po zapisie centrala uruchomi się ponownie.|This changes the display and web panel. The controller will restart after saving.}}</p><button>{{Zapisz język|Save language}}</button></form></section>");
  char dateNow[11],clockNow[6];clockStrings(dateNow,clockNow);
  h+=H("<h2 id='clock'>{{Zegar i wygaszacz|Clock and screensaver}}</h2><section><p>{{Aktualna data i godzina: |Current date and time: }}<strong id='clock-live'>")+String(dateNow)+" "+clockNow+"</strong> · <span id='clock-quality'>"+clockStatusText()+"</span></p>"+H("<p class='muted'>{{Strefa: Polska (Europe/Warsaw), automatyczna zmiana czasu letniego i zimowego.|Time zone: Poland (Europe/Warsaw), automatic daylight saving changes.}}</p><form method='post' action='/clock'>")+tokenInput()+revisionInput();
  h+="<label class='check'><input type='checkbox' name='auto' value='1'";if(clockAuto)h+=" checked";
  h+=H("> {{Synchronizuj automatycznie (NTP, wymaga internetu przez domowe Wi-Fi)|Synchronize automatically (NTP, requires internet via home Wi-Fi)}}</label>");
  h+=H("<div class='fields'><div><label>{{Data|Date}}</label><input id='clock-date' type='date' name='date' min='2000-01-01' max='2099-12-31'></div><div><label>{{Godzina|Time}}</label><input id='clock-time' type='time' name='clock'></div><div><label>{{Wygaszacz po bezczynności|Screensaver after inactivity}}</label><select name='idle'>");
  const char* names[]={W("Wyłączony","Off"),W("30 sekund","30 seconds"),W("1 minuta","1 minute"),W("2 minuty","2 minutes"),W("5 minut","5 minutes")};
  for(int i=0;i<5;++i){h+="<option value='"+String(saverOptions[i])+"'";if(saverOptions[i]==saverSeconds)h+=" selected";h+=">"+String(names[i])+"</option>";}
  h+=H("</select></div></div><p class='muted'>{{Puste pola zachowują czas. Aby ustawić go ręcznie bez późniejszej korekty NTP, wyłącz synchronizację. Po utracie zasilania bez internetu czas może być orientacyjny (~).|Blank fields keep the time. For a manual setting without later NTP correction, turn off synchronization. After power loss without internet, the time may be approximate (~).}}</p><div class='actions'><button type='button' class='secondary' onclick='localClock()'>{{Użyj czasu tego urządzenia|Use this device's time}}</button><button>{{Zapisz|Save}}</button></div></form></section>");
  h+=String("<footer>OneHome ")+ONEHOME_VERSION+H(R"OH( · by Supercode Polska · {{Lokalny prototyp|Local prototype}}</footer></main>
<script>
let scannedWifi=[],wifiScanning=false;
function chooseWifi(){const list=document.querySelector('#wifi-list');if(list.value==='')return;const n=scannedWifi[Number(list.value)];if(!n)return;document.querySelector('#wifi-ssid').value=n.ssid;const pass=document.querySelector('#wifi-password');pass.value='';document.querySelector('#wifi-clear').checked=!n.secured;if(n.secured)pass.focus();}
async function scanWifi(){if(wifiScanning)return;wifiScanning=true;const b=document.querySelector('#wifi-rescan'),msg=document.querySelector('#wifi-scan-status'),list=document.querySelector('#wifi-list'),connect=document.querySelector('#wifi-connect');b.disabled=true;connect.disabled=true;list.disabled=true;msg.textContent='{{Wyszukiwanie sieci…|Searching for networks…}}';try{
const csrf=document.querySelector('#wifi-form input[name=csrf]').value;let r=await fetch('/api/wifi/scan',{method:'POST',body:new URLSearchParams({csrf}),cache:'no-store'});if(!r.ok)throw Error();let d=await r.json();for(let i=0;d.state===1&&i<30;i++){await new Promise(resolve=>setTimeout(resolve,1000));r=await fetch('/api/wifi/scan',{cache:'no-store'});if(!r.ok)throw Error();d=await r.json();}
if(d.state!==2)throw Error();scannedWifi=d.networks;list.replaceChildren(new Option('{{Wybierz sieć|Choose a network}}',''));scannedWifi.forEach((n,i)=>list.add(new Option(n.ssid+'  ·  '+n.rssi+' dBm  ·  '+(n.secured?'{{Zabezpieczona|Secured}}':'{{Otwarta|Open}}'),String(i))));msg.textContent=scannedWifi.length?'{{Wybierz sieć z listy.|Select a network from the list.}}':'{{Nie znaleziono sieci. Możesz wpisać SSID ręcznie.|No networks found. You can enter the SSID manually.}}';
}catch(e){msg.textContent='{{Skanowanie nie powiodło się. Spróbuj ponownie.|Scan failed. Try again.}}';}finally{wifiScanning=false;b.disabled=false;connect.disabled=false;list.disabled=false;}}
document.querySelector('#wifi-ssid').addEventListener('input',()=>document.querySelector('#wifi-clear').checked=false);
document.querySelector('#wifi-password').addEventListener('input',()=>{if(document.querySelector('#wifi-password').value)document.querySelector('#wifi-clear').checked=false;});
if(location.hash==='#network')scanWifi();
function localClock(){const d=new Date(),p=n=>String(n).padStart(2,'0');document.querySelector('#clock-date').value=d.getFullYear()+'-'+p(d.getMonth()+1)+'-'+p(d.getDate());document.querySelector('#clock-time').value=p(d.getHours())+':'+p(d.getMinutes())}
async function status(){try{const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)return;const d=await r.json();document.querySelector('#sta').textContent=d.wifiTrial===1||d.connecting?'{{Łączenie…|Connecting…}}':d.sta||'{{Niepołączono|Not connected}}';document.querySelector('#wifi-connection').textContent=d.wifiTrial===1?'{{Trwa łączenie z routerem…|Connecting to router…}}':d.wifiTrial===2?'{{Nie udało się połączyć. Sprawdź hasło i zasięg.|Could not connect. Check password and signal.}}':d.wifiTrial===3?'{{Błąd zapisu.|Save failed.}}':'';document.querySelector('#uptime').textContent=d.uptime;document.querySelector('#clock-live').textContent=(d.date||'---- -- --')+' '+d.clock;document.querySelector('#clock-quality').textContent=({ntp:'{{Zsynchronizowano z NTP|Synchronized with NTP}}',manual:'{{Ustawiono ręcznie|Set manually}}',approx:'{{Czas orientacyjny – ustaw lub zsynchronizuj|Approximate time – set or synchronize}}',unset:'{{Nie ustawiono czasu|Clock not set}}'})[d.clockQuality]||'';for(const n of d.tiles){for(const x of document.querySelectorAll('[data-status]'))if(x.dataset.status==n.slot){x.textContent=n.type==2?'{{Brak obsługi sterownika rolety|No blind controller available}}':!n.bound?'{{Brak sterownika|No controller}}':!n.online?'Offline':n.pending?'{{Oczekuje na potwierdzenie|Awaiting confirmation}}':n.on?'{{Online · włączone|Online · on}}':'{{Online · wyłączone|Online · off}}';if(n.online&&n.simulation)x.textContent='TEST · '+x.textContent;x.classList.toggle('online',n.online)}for(const b of document.querySelectorAll('[data-control]'))if(b.dataset.control==n.slot)b.disabled=!n.online||n.pending}}catch(e){}}
setInterval(status,1800);status();
</script></body></html>)OH");
  server.sendHeader("Cache-Control","no-store");server.send(200,"text/html; charset=utf-8",h);
}
static bool parseTile(Tile& t,int slot){
  String name=server.arg("name"),room=server.arg("room"),type=server.arg("type"),node=server.arg("node");
  name.trim();room.trim();int order=server.arg("order").toInt();
  if(!validText(name)||!validText(room)||(type!="0"&&type!="1"&&type!="2")||order<1||order>MAX_TILES)return false;
  uint8_t kind=type.toInt();if(kind==Blind)node=""; // Binary XIAO must never be treated as a shutter controller.
  if(node.length()&&findNode(node)<0)return false;
  if(node.length())for(int i=0;i<MAX_TILES;++i)if(i!=slot&&config.tiles[i].used&&node==config.tiles[i].nodeId)return false;
  t={};t.used=1;t.type=kind;t.visible=server.hasArg("visible");t.order=order;
  copyText(t.name,64,name.c_str());copyText(t.room,64,room.c_str());copyText(t.nodeId,24,node.c_str());return true;
}
static void webTile(bool add){
  if(!postAdmin()||!revisionValid())return;
  int i=-1;
  if(add){for(int k=0;k<MAX_TILES;++k)if(!config.tiles[k].used){i=k;break;}}
  else if(server.hasArg("slot"))i=server.arg("slot").toInt();
  if(i<0||i>=MAX_TILES||(!add&&!validTile(i))){server.send(400,"text/plain",W("Nieprawidłowy kafelek lub limit","Invalid tile or limit"));return;}
  Config next=config;
  if(!parseTile(next.tiles[i],i)){server.send(400,"text/plain; charset=utf-8",W("Nieprawidłowe dane. Moduł może być już przypisany.","Invalid details. The module may already be assigned."));return;}
  if(!saveConfig(next,true)){server.send(500,"text/plain",W("Nie udało się zapisać","Could not save"));return;}
  config=next;++revision;scheduleRestart();publish();restartPage();
}
static void webTileRemove(){
  if(!postAdmin()||!revisionValid()||!server.hasArg("slot"))return;
  int i=server.arg("slot").toInt();if(!validTile(i)){server.send(400,"text/plain",W("Nieprawidłowy kafelek","Invalid tile"));return;}
  Config next=config;next.tiles[i]={};
  if(!saveConfig(next,true)){server.send(500,"text/plain",W("Nie udało się zapisać","Could not save"));return;}
  config=next;++revision;scheduleRestart();publish();restartPage();
}
static void webNodeRemove(){
  if(!postAdmin()||!revisionValid())return;
  int n=findNode(server.arg("id"));
  if(n<0||online(n)){server.send(409,"text/plain",W("Moduł aktywny lub nieznany","Node online or unknown"));return;}
  for(int i=0;i<MAX_TILES;++i)if(config.tiles[i].used&&!strcmp(config.tiles[i].nodeId,config.nodes[n])){server.send(409,"text/plain",W("Moduł przypisany do kafelka","Node bound to a tile"));return;}
  Config next=config;next.nodes[n][0]=0;
  if(!saveConfig(next,true)){server.send(500,"text/plain",W("Nie udało się zapisać","Could not save"));return;}
  config=next;runtime[n]={};runtime[n].pending=-1;++revision;scheduleRestart();publish();restartPage();
}
static void webCommand(){
  if(!postAdmin()||!revisionValid()||!server.hasArg("slot"))return;
  int i=server.arg("slot").toInt();String target=server.arg("target");
  if((target!="0"&&target!="1")||!tileCommand(i,target=="1",SrcWeb)){server.send(409,"text/plain",W("Urządzenie offline lub nieobsługiwane","Device offline or unsupported"));return;}
  publish();redirect();
}
static void webNetwork(){
  if(!postAdmin()||!revisionValid())return;
  bool clear=server.hasArg("clear");String password=clear?String(""):server.arg("password");
  if(!requestNetwork(server.arg("ssid"),password,!clear,server.hasArg("ap"))){
    server.send(400,"text/plain; charset=utf-8",W("Nieprawidłowe ustawienia sieci lub błąd zapisu. Nie wyłączaj AP bez skonfigurowanego Wi-Fi.","Invalid network settings or save error. Do not disable the AP without configuring Wi-Fi."));return;
  }
  if(restartPending){restartPage();return;}
  server.sendHeader("Cache-Control","no-store");
  server.send(202,"text/html; charset=utf-8",H(R"OH(<!doctype html><html lang="{{pl|en-GB}}"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>OneHome — Wi-Fi</title><style>body{background:#081422;color:#eaf1fa;font:17px system-ui,Arial,sans-serif;max-width:540px;margin:12vh auto;padding:24px}a{color:#7ab2ff}p{line-height:1.55}</style><h1>{{Łączenie z Wi-Fi|Connecting to Wi-Fi}}</h1><p>{{OneHome sprawdza połączenie z routerem. Po uzyskaniu adresu IP zapisze ustawienia i uruchomi się ponownie.|OneHome is checking the router connection. After receiving an IP address, it will save the settings and restart.}}</p><p>{{Sprawdź ekran centrali. Jeśli przeglądarka straci połączenie, ponownie połącz się z OneHome-Setup lub nową siecią domową. W razie błędu pozostanie stara konfiguracja.|Check the controller's display. If the browser loses its connection, reconnect to OneHome-Setup or the new home network. On failure, the old configuration will remain.}}</p><a href="/#network">{{Wróć do ustawień sieci|Return to network settings}}</a></html>)OH"));
}
static String wifiJsonString(const char* value){
  String out="\"";
  while(*value){
    if(*value=='"'||*value=='\\')out+='\\';
    out+=*value++;
  }
  out+='"';return out;
}
static void webScanResults(){
  if(!admin())return;
  String json=String("{\"state\":")+String(wifiScan.state)+",\"networks\":[";
  for(int i=0;i<wifiScan.count;++i){const WifiEntry& n=wifiScan.item[i];
    if(i)json+=",";
    json+="{\"ssid\":"+wifiJsonString(n.ssid)+",\"rssi\":"+String(n.rssi)+",\"secured\":"+(n.secured?"true":"false")+"}";
  }
  json+="]}";server.sendHeader("Cache-Control","no-store");server.send(200,"application/json; charset=utf-8",json);
}
static void webScanStart(){
  if(!postAdmin())return;
  if(!startWifiScan()){server.send(409,"text/plain","Wi-Fi busy");return;}
  webScanResults();
}
static void webSystem(){
  if(!postAdmin()||!revisionValid())return;
  Config next=config;String home=server.arg("home");home.trim();String pass=server.arg("adminNew");
  if(!validText(home)||(pass.length()&&(pass.length()<8||!validText(pass)))){server.send(400,"text/plain",W("Nieprawidłowe ustawienia","Invalid settings"));return;}
  if(pass.length()){for(unsigned i=0;i<pass.length();++i)if((uint8_t)pass[i]<33||(uint8_t)pass[i]>126){server.send(400,"text/plain",W("Hasło: znaki ASCII, bez spacji","Password: ASCII, no spaces"));return;}}
  copyText(next.home,64,home.c_str());if(pass.length())copyText(next.adminPassword,64,pass.c_str());
  if(!saveConfig(next,true)){server.send(500,"text/plain",W("Nie udało się zapisać","Could not save"));return;}
  config=next;if(pass.length())touchToken=0;++revision;scheduleRestart();publish();restartPage();
}
static void webLanguage(){
  if(!postAdmin()||!revisionValid())return;
  String value=server.arg("language");
  if(value!="pl"&&value!="en-GB"){server.send(400,"text/plain; charset=utf-8",W("Nieprawidłowy język","Invalid language"));return;}
  if(!updateLanguage(value=="en-GB"?EnglishUK:Polish)){server.send(500,"text/plain; charset=utf-8",W("Błąd zapisu języka","Could not save language"));return;}
  restartPage();
}
static void webClock(){
  if(!postAdmin()||!revisionValid())return;
  String idle=server.arg("idle"),date=server.arg("date"),clock=server.arg("clock");
  if((idle!="0"&&idle!="30"&&idle!="60"&&idle!="120"&&idle!="300")||!updateClock(date.c_str(),clock.c_str(),(uint16_t)idle.toInt(),server.arg("auto")=="1")){
    server.send(400,"text/plain; charset=utf-8",W("Nieprawidłowa data, godzina lub błąd zapisu.","Invalid date, time or save error."));return;
  }
  restartPage();
}
static void webStatus(){
  if(!admin())return;
  char currentDate[11],currentClock[6];clockStrings(currentDate,currentClock);
  String json=String("{\"sta\":\"")+staIp+"\",\"wifiTrial\":"+String(wifiTrial)+",\"connecting\":"+(connecting?"true":"false")+",\"uptime\":"+String(millis()/1000)+",\"bootId\":"+String(bootId)+",\"resetReason\":"+String((int)bootReason)+",\"date\":\""+currentDate+"\",\"clock\":\""+currentClock+"\",\"clockQuality\":\""+clockStatusCode()+"\",\"tiles\":[";
  bool first=true;
  for(int i=0;i<MAX_TILES;++i)if(config.tiles[i].used){
    Tile& t=config.tiles[i];int n=findNode(t.nodeId);if(!first)json+=",";first=false;
    json+="{\"slot\":"+String(i)+",\"type\":"+String(t.type)+",\"bound\":"+(n>=0?"true":"false")+
      ",\"online\":"+(t.type!=Blind&&online(n)?"true":"false")+
      ",\"on\":"+(n>=0&&runtime[n].on?"true":"false")+
      ",\"pending\":"+(n>=0&&runtime[n].pending>=0?"true":"false")+
      ",\"simulation\":"+(n>=0&&runtime[n].simulation?"true":"false")+"}";
  }
  json+="]}";server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",json);
}
static void networkTask(void*){
  // Let the LVGL task finish drawing its first stable frame before Wi-Fi.
  vTaskDelay(pdMS_TO_TICKS(700));
  bootId=esp_random();bootReason=esp_reset_reason();
  Serial.printf("[OneHome] BOOT id=%08lx reset_reason=%d\n",(unsigned long)bootId,(int)bootReason);
  WiFi.persistent(false); // keep OneHome settings in our own NVS blob
  loadConfig();
  Serial.println("[OneHome] NVS loaded");
  snprintf(csrf,sizeof(csrf),"%08lx%08lx%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random());
  applyNetwork();
  Serial.println("[OneHome] Wi-Fi initialized");
  server.on("/",HTTP_GET,webHome);
  server.on("/tile/add",HTTP_POST,[](){webTile(true);});
  server.on("/tile/save",HTTP_POST,[](){webTile(false);});
  server.on("/tile/remove",HTTP_POST,webTileRemove);
  server.on("/node/remove",HTTP_POST,webNodeRemove);
  server.on("/command",HTTP_POST,webCommand);
  server.on("/network",HTTP_POST,webNetwork);
  server.on("/api/wifi/scan",HTTP_GET,webScanResults);
  server.on("/api/wifi/scan",HTTP_POST,webScanStart);
  server.on("/system",HTTP_POST,webSystem);
  server.on("/language",HTTP_POST,webLanguage);
  server.on("/clock",HTTP_POST,webClock);
  server.on("/api/status",HTTP_GET,webStatus);
  server.on("/automation",HTTP_GET,webAutomation);
  server.on("/scene/save",HTTP_POST,webSceneSave);
  server.on("/scene/remove",HTTP_POST,webSceneRemove);
  server.on("/scene/run",HTTP_POST,webSceneRun);
  server.on("/schedule/save",HTTP_POST,webScheduleSave);
  server.on("/schedule/remove",HTTP_POST,webScheduleRemove);
  server.on("/online",HTTP_GET,webOnlinePage);
  server.on("/api/online",HTTP_GET,webOnlineStatus);
  server.on("/weather/save",HTTP_POST,webWeatherSave);
  server.on("/history",HTTP_GET,webHistory);
  server.on("/history.csv",HTTP_GET,webHistoryCsv);
  server.on("/history/clear",HTTP_POST,webHistoryClear);
  server.on("/timers",HTTP_GET,webTimers);
  server.on("/api/timers",HTTP_GET,webTimerStatus);
  server.on("/timer/start",HTTP_POST,webTimerStart);
  server.on("/timer/cancel",HTTP_POST,webTimerCancel);
  server.on("/api/node",HTTP_POST,heartbeat);
  server.on("/api/node8",HTTP_POST,heartbeat8);
  server.onNotFound([](){server.send(404,"text/plain","Not found");});
  server.begin();publish();Serial.println("[OneHome] HTTP ready");
  uint32_t last=millis();
  for(;;){
    if(restartPending){networkTick();vTaskDelay(pdMS_TO_TICKS(20));continue;}
    server.handleClient();Request r;
    while(!restartPending&&xQueueReceive(requests,&r,0)==pdTRUE)processTouch(r);
    networkTick();onlineTick();scheduleTick();timerTick();if(uint32_t(millis()-last)>=300){last=millis();publish();}
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// LVGL UI. Only LVGL's own task accesses these objects.
static constexpr uint32_t BG=0x081422,CARD=0x132438,EDGE=0x263D52,HEADER=0x0C1C2C;
static constexpr uint32_t TEXT=0xF5F7FB,MUTED=0x9EABC1,BLUE=0x2365C9,GREEN=0x5EEAD4,AMBER=0xFBBF24;
static Snapshot screenData={};
static const char* U(const char* pl,const char* en){return screenData.language==EnglishUK?en:pl;}
static lv_obj_t *root=nullptr,*body=nullptr,*topTitle=nullptr,*topInfo=nullptr,*gearLabel=nullptr;
static lv_obj_t *cardObj[MAX_TILES]={},*tileState[MAX_TILES]={},*tilePower[MAX_TILES]={},*tileAction[MAX_TILES]={};
static lv_obj_t *loginOverlay=nullptr,*loginModal=nullptr;
static lv_obj_t *tileTimerText[MAX_TILES]={},*tileMenuButton[MAX_TILES]={};
static lv_obj_t *deviceMenuOverlay=nullptr,*deviceMenuTimer=nullptr,*deviceMenuInfo=nullptr;
static uint8_t deviceMenuSlot=255;
static lv_obj_t *timerOverlay=nullptr,*timerLive=nullptr,*timerMessage=nullptr,*timerStartBtn=nullptr,*timerCancelBtn=nullptr;
static lv_obj_t *timerChoices[6]={},*timerActions[2]={};
static constexpr uint16_t timerPresets[]={1,5,10,15,30,60};
static uint16_t selectedTimerMinutes=10;
static uint8_t selectedTimerSlot=255,selectedTimerAction=0;
static bool timerBusy=false;
static uint32_t timerRequestedAt=0;
static lv_obj_t *topDate=nullptr,*topClock=nullptr,*saverOverlay=nullptr,*saverDate=nullptr,*saverColon=nullptr,*saverDigits[4]={};
static int lastDigit[4]={-1,-1,-1,-1};
static uint8_t lastWifiVisual=255;
static lv_obj_t *dateInput=nullptr,*clockInput=nullptr,*clockMessage=nullptr,*clockSave=nullptr,*clockAutoSwitch=nullptr,*saverChoice[5]={};
static uint16_t selectedSaver=60;
static uint8_t tileVisual[MAX_TILES];
static bool dashboardDirty=true;
static lv_obj_t *weatherTop=nullptr,*weatherDetail=nullptr,*saverWeather=nullptr,*sceneButtons[SCENE_COUNT]={};
static lv_obj_t *keyboard=nullptr,*loginUser=nullptr,*loginPass=nullptr,*loginMessage=nullptr,*loginButton=nullptr,*restartOverlay=nullptr;
static lv_obj_t *netList=nullptr,*scanButton=nullptr,*scanMessage=nullptr;
static uint32_t renderedScan=UINT32_MAX;
static uint8_t renderedTrial=255;
static char selectedWifi[33];static bool selectedWifiOpen=false;
static lv_obj_t *netSsid=nullptr,*netPass=nullptr,*netSwitch=nullptr,*netStatus=nullptr,*netAP=nullptr,*netMessage=nullptr,*netSave=nullptr;
static lv_obj_t *wwwIP=nullptr,*wwwAP=nullptr;
static lv_obj_t *langChoice[2]={},*langMessage=nullptr,*langSave=nullptr;
static uint8_t selectedLanguage=Polish;
static bool settings=false,uiReady=false;
static uint8_t settingsTab=0;
static uint32_t uiToken=0,uiLoginAt=0;

static const lv_font_t* font(int size){
#if LV_FONT_MONTSERRAT_32
  if(size>=32)return &lv_font_montserrat_32;
#endif
#if LV_FONT_MONTSERRAT_28
  if(size>=28)return &lv_font_montserrat_28;
#endif
#if LV_FONT_MONTSERRAT_24
  if(size>=24)return &lv_font_montserrat_24;
#endif
#if LV_FONT_MONTSERRAT_20
  if(size>=20)return &lv_font_montserrat_20;
#endif
#if LV_FONT_MONTSERRAT_18
  if(size>=18)return &lv_font_montserrat_18;
#endif
#if LV_FONT_MONTSERRAT_16
  if(size>=16)return &lv_font_montserrat_16;
#endif
  (void)size;return LV_FONT_DEFAULT;
}
static String screenText(const char* text){
  String out;
  const char* accents[]={"ą","ć","ę","ł","ń","ó","ś","ź","ż","Ą","Ć","Ę","Ł","Ń","Ó","Ś","Ź","Ż"};
  const char mapped[]="acelnoszzACELNOSZZ";
  while(*text){
    bool match=false;
    for(int i=0;i<18;++i)if(strncmp(text,accents[i],2)==0){out+=mapped[i];text+=2;match=true;break;}
    if(match)continue;
    unsigned char c=(unsigned char)*text++;
    if(c<128)out+=(char)c;else if((c&0xC0)!=0x80)out+='?';
  }return out;
}
static lv_obj_t* block(lv_obj_t* parent,int x,int y,int w,int h,uint32_t color,int radius=14,bool border=true){
  lv_obj_t* o=lv_obj_create(parent);lv_obj_remove_style_all(o);
  lv_obj_set_size(o,w,h);lv_obj_set_pos(o,x,y);lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
  lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);lv_obj_set_style_radius(o,radius,0);
  lv_obj_set_style_border_width(o,border?1:0,0);lv_obj_set_style_border_color(o,lv_color_hex(EDGE),0);
  lv_obj_set_style_pad_all(o,0,0);lv_obj_clear_flag(o,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_SCROLL_ON_FOCUS));return o;
}
static lv_obj_t* label(lv_obj_t* parent,const char* value,int x,int y,int w,uint32_t color=TEXT,int size=16){
  lv_obj_t* o=lv_label_create(parent);lv_label_set_text(o,value);
  lv_obj_set_pos(o,x,y);if(w>0)lv_obj_set_width(o,w);
  lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_font(o,font(size),0);
  lv_obj_set_height(o,lv_font_get_line_height(font(size))+3);
  lv_obj_set_style_text_color(o,lv_color_hex(color),0);return o;
}
static lv_obj_t* button(lv_obj_t* parent,const char* value,int x,int y,int w,int h,uint32_t color,lv_event_cb_t event=nullptr,intptr_t arg=0,lv_obj_t** outLabel=nullptr){
  lv_obj_t* o=lv_btn_create(parent);lv_obj_remove_style_all(o);
  lv_obj_set_size(o,w,h);lv_obj_set_pos(o,x,y);
  lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);lv_obj_set_style_radius(o,11,0);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
  lv_obj_set_style_bg_color(o,lv_color_hex(0x28374A),LV_PART_MAIN|LV_STATE_DISABLED);
  lv_obj_set_style_opa(o,LV_OPA_70,LV_PART_MAIN|LV_STATE_PRESSED);
  lv_obj_t* t=lv_label_create(o);lv_label_set_text(t,value);
  lv_obj_set_style_text_color(t,lv_color_hex(TEXT),0);lv_obj_set_style_text_font(t,font(16),0);lv_obj_center(t);
  if(outLabel)*outLabel=t;
  if(event)lv_obj_add_event_cb(o,event,LV_EVENT_CLICKED,reinterpret_cast<void*>(arg));return o;
}
static lv_obj_t* image(lv_obj_t* parent,const lv_img_dsc_t* src,int x,int y,uint32_t color){
  lv_obj_t* img=lv_img_create(parent);lv_img_set_src(img,src);
  lv_obj_set_pos(img,x,y);lv_obj_set_style_img_recolor(img,lv_color_hex(color),0);
  lv_obj_set_style_img_recolor_opa(img,LV_OPA_COVER,0);
  lv_obj_clear_flag(img,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE));return img;
}
static void setLabel(lv_obj_t* o,const char* value){if(o&&strcmp(lv_label_get_text(o),value))lv_label_set_text(o,value);}
static void enabled(lv_obj_t* o,bool value){
  if(!o)return;
  if(value&&lv_obj_has_state(o,LV_STATE_DISABLED))lv_obj_clear_state(o,LV_STATE_DISABLED);
  else if(!value&&!lv_obj_has_state(o,LV_STATE_DISABLED))lv_obj_add_state(o,LV_STATE_DISABLED);
}
static void refreshWeatherUI(){
  const WeatherView& w=screenData.weather;
  char top[128],detail[180];
  if(w.hasData){
    snprintf(top,sizeof(top),"%s  %.1f C  |  %s%s",screenText(w.city).c_str(),double(w.temp10)/10,weatherDescription(w.code,screenData.language==EnglishUK),w.state==WeatherStale?" (~)":"");
    snprintf(detail,sizeof(detail),"%s %.0f/%.0f C  |  %s %.0f/%.0f C",U("Dzis","Today"),double(w.lo10[0])/10,double(w.hi10[0])/10,U("Jutro","Tomorrow"),double(w.lo10[1])/10,double(w.hi10[1])/10);
  }else{
    snprintf(top,sizeof(top),"%s  |  %s",screenText(w.city).c_str(),w.state==WeatherError?U("Pogoda niedostepna","Weather unavailable"):U("Oczekiwanie na pogode","Waiting for weather"));
    snprintf(detail,sizeof(detail),"%s",U("Wymaga internetu i poprawnego zegara","Internet and a valid clock required"));
  }
  setLabel(weatherTop,top);setLabel(weatherDetail,detail);
  if(saverWeather){String summary=w.state==WeatherOff?String(""):String(top);setLabel(saverWeather,summary.c_str());}
  for(int i=0;i<SCENE_COUNT;i++)enabled(sceneButtons[i],screenData.scenes[i].ready);
}
static void refreshHeader(){
  String title=settings?U("Ustawienia","Settings"):screenText(screenData.home[0]&&strcmp(screenData.home,"Moj dom")?screenData.home:U("Moj dom","My home"));
  setLabel(topTitle,title.c_str());
  setLabel(gearLabel,settings?U(LV_SYMBOL_CLOSE "  Zamknij",LV_SYMBOL_CLOSE "  Close"):U(LV_SYMBOL_SETTINGS "  Ustawienia",LV_SYMBOL_SETTINGS "  Settings"));
  uint8_t visual=screenData.staConnected?2:screenData.apActive?1:0;
  if(topInfo&&visual!=lastWifiVisual){
    lv_obj_set_style_text_color(topInfo,lv_color_hex(visual==2?GREEN:visual==1?TEXT:MUTED),0);
    lastWifiVisual=visual;
  }
  char date[11],clock[6];clockStrings(date,clock);setLabel(topClock,clock);
  char formatted[12]="--.--.----";
  if(date[0])snprintf(formatted,sizeof(formatted),U("%s%.2s.%.2s.%.4s","%s%.2s/%.2s/%.4s"),clockQuality.load()==ClockApproximate?"~":"",date+8,date+5,date);
  setLabel(topDate,formatted);refreshWeatherUI();
}
static String screenTimerStatus(const TileView& v){
  if(v.timerActive)return String(v.timerOn?U("ON za ","ON in "):U("OFF za ","OFF in "))+timeRemaining(v.timerRemaining);
  return "";
}
static void refreshTile(int i){
  if(!tileState[i])return;
  TileView& v=screenData.tile[i];bool blind=v.tile.type==Blind;
  const char* status=blind?U("Brak modulu rolety","No blind controller"):!v.tile.nodeId[0]?U("Bez sterownika","No controller"):!v.online?"Offline":v.pending?U("Wysylanie...","Sending..."):v.on?U("WLACZONE","ON"):U("WYLACZONE","OFF");
  uint8_t visual=(v.online?1:0)|(v.on?2:0)|(v.pending?4:0)|(uiReady?8:0)|(v.tile.nodeId[0]?16:0)|(v.simulation?32:0);
  if(tileTimerText[i])setLabel(tileTimerText[i],screenTimerStatus(v).c_str());
  enabled(tileMenuButton[i],uiReady);
  if(visual==tileVisual[i])return;
  tileVisual[i]=visual;
  String stateText=v.simulation&&v.online?String("TEST / ")+status:String(status);
  setLabel(tileState[i],stateText.c_str());
  lv_obj_set_style_text_color(tileState[i],lv_color_hex(v.online&&v.on?GREEN:!v.online?AMBER:MUTED),0);
  lv_obj_set_style_bg_color(cardObj[i],lv_color_hex(v.online&&v.on?0x133C39:CARD),0);
  if(tilePower[i]){
    setLabel(tileAction[i],v.on?U(LV_SYMBOL_POWER "  WYLACZ",LV_SYMBOL_POWER "  TURN OFF"):U(LV_SYMBOL_POWER "  WLACZ",LV_SYMBOL_POWER "  TURN ON"));
    lv_obj_set_style_bg_color(tilePower[i],lv_color_hex(v.on?0x275B58:BLUE),0);
    enabled(tilePower[i],uiReady&&!blind&&v.online&&!v.pending);
  }
}
static void touchControl(lv_event_t* e){
  int i=(int)reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
  if(i<0||i>=MAX_TILES||!uiReady||screenData.restarting)return;
  TileView& v=screenData.tile[i];if(!v.online||v.pending||v.tile.type==Blind)return;
  Request r={};r.kind=Control;r.index=i;r.target=!v.on;r.token=screenData.revision;
  if(xQueueSend(requests,&r,0)==pdTRUE){v.pending=true;refreshTile(i);}
}
static void touchScene(lv_event_t* e){
  int i=(int)reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
  if(!uiReady||screenData.restarting||i<0||i>=SCENE_COUNT||!screenData.scenes[i].ready)return;
  Request r={};r.kind=RunScene;r.index=i;r.token=screenData.revision;xQueueSend(requests,&r,0);
}
static void closeTimerModal(){
  if(timerOverlay)lv_obj_del(timerOverlay);
  timerOverlay=timerLive=timerMessage=timerStartBtn=timerCancelBtn=nullptr;
  for(auto& o:timerChoices)o=nullptr;for(auto& o:timerActions)o=nullptr;
  selectedTimerSlot=255;timerBusy=false;
}
static void closeTimerEvent(lv_event_t*){closeTimerModal();}
static void refreshTimerModal(){
  if(!timerOverlay||selectedTimerSlot>=MAX_TILES)return;
  const TileView& v=screenData.tile[selectedTimerSlot];
  if(!v.tile.used||v.tile.type==Blind||!v.tile.nodeId[0]){closeTimerModal();return;}
  if(timerBusy&&uint32_t(millis()-timerRequestedAt)>4000){timerBusy=false;setLabel(timerMessage,U("Sprawdz stan timera.","Check timer status."));}
  String text=v.timerActive?screenTimerStatus(v):String(v.online?U("Brak aktywnego timera","No active timer"):U("Urzadzenie offline","Device offline"));
  setLabel(timerLive,text.c_str());
  enabled(timerStartBtn,!timerBusy&&!v.timerActive&&v.online&&!v.pending&&uiReady);
  enabled(timerCancelBtn,!timerBusy&&v.timerActive&&uiReady);
  for(auto* o:timerChoices)enabled(o,!timerBusy&&!v.timerActive);
  for(auto* o:timerActions)enabled(o,!timerBusy&&!v.timerActive);
}
static void chooseTimerMinutes(lv_event_t* e){
  int i=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  if(i<0||i>=6||timerBusy||selectedTimerSlot>=MAX_TILES||screenData.tile[selectedTimerSlot].timerActive)return;
  selectedTimerMinutes=timerPresets[i];
  for(int k=0;k<6;++k)lv_obj_set_style_bg_color(timerChoices[k],lv_color_hex(i==k?BLUE:0x273650),0);
}
static void chooseTimerAction(lv_event_t* e){
  int i=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  if(i<0||i>1||timerBusy||selectedTimerSlot>=MAX_TILES||screenData.tile[selectedTimerSlot].timerActive)return;
  selectedTimerAction=uint8_t(i);
  for(int k=0;k<2;++k)lv_obj_set_style_bg_color(timerActions[k],lv_color_hex(i==k?BLUE:0x273650),0);
}
static void requestTimerEvent(lv_event_t* e){
  bool cancel=reinterpret_cast<intptr_t>(lv_event_get_user_data(e))!=0;
  if(!timerOverlay||!uiReady||timerBusy||selectedTimerSlot>=MAX_TILES||screenData.restarting||screenData.saving)return;
  const TileView& v=screenData.tile[selectedTimerSlot];
  if(cancel?!v.timerActive:(v.timerActive||!v.online||v.pending))return;
  Request r={};r.kind=cancel?CancelTimer:StartTimer;r.index=selectedTimerSlot;r.target=selectedTimerAction;r.idleSeconds=selectedTimerMinutes;r.token=screenData.revision;
  if(xQueueSend(requests,&r,0)==pdTRUE){
    timerBusy=true;timerRequestedAt=millis();setLabel(timerMessage,U("Przetwarzanie...","Processing..."));refreshTimerModal();
  }else setLabel(timerMessage,U("Centrala zajeta. Sprobuj ponownie.","Controller busy. Try again."));
}
static void closeDeviceMenu(){
  if(deviceMenuOverlay)lv_obj_del(deviceMenuOverlay);
  deviceMenuOverlay=deviceMenuTimer=deviceMenuInfo=nullptr;deviceMenuSlot=255;
}
static void closeDeviceMenuEvent(lv_event_t*){closeDeviceMenu();}
static void openTimer(lv_event_t* e){
  int i=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  if(i<0||i>=MAX_TILES||!uiReady||settings||loginOverlay||restartOverlay||saverOverlay||screenData.restarting||screenData.saving)return;
  const TileView& v=screenData.tile[i];
  if(!v.tile.used||v.tile.type==Blind||!v.tile.nodeId[0])return;
  closeDeviceMenu();closeTimerModal();
  selectedTimerSlot=uint8_t(i);selectedTimerMinutes=10;selectedTimerAction=0;
  timerOverlay=block(root,0,0,800,480,0x081422,0,false);lv_obj_add_flag(timerOverlay,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* modal=block(timerOverlay,90,54,620,372,CARD,18);
  String title=String("Timer: ")+screenText(v.tile.name);
  label(modal,title.c_str(),20,15,505,TEXT,24);
  button(modal,LV_SYMBOL_CLOSE,547,9,53,43,0x273650,closeTimerEvent);
  timerLive=label(modal,"",20,64,580,GREEN,22);
  label(modal,U("Czas od teraz","Time from now"),20,101,580,MUTED,16);
  for(int k=0;k<6;++k){
    String text=String(timerPresets[k])+" min";
    timerChoices[k]=button(modal,text.c_str(),20+(k%3)*194,126+(k/3)*45,184,39,k==2?BLUE:0x273650,chooseTimerMinutes,k);
  }
  label(modal,U("Po uplywie czasu","When elapsed"),20,218,580,MUTED,16);
  timerActions[0]=button(modal,U("WYLACZ","TURN OFF"),20,243,285,41,BLUE,chooseTimerAction,0);
  timerActions[1]=button(modal,U("WLACZ","TURN ON"),315,243,285,41,0x273650,chooseTimerAction,1);
  timerMessage=label(modal,U("Restart anuluje timer.","Restart cancels the timer."),20,289,580,MUTED,14);
  timerStartBtn=button(modal,U("URUCHOM","START"),20,318,285,44,BLUE,requestTimerEvent,0);
  timerCancelBtn=button(modal,U("ANULUJ TIMER","CANCEL TIMER"),315,318,285,44,0x873A44,requestTimerEvent,1);
  lv_obj_move_foreground(timerOverlay);refreshTimerModal();
}
static void refreshDeviceMenu(){
  if(!deviceMenuOverlay||deviceMenuSlot>=MAX_TILES)return;
  const TileView& v=screenData.tile[deviceMenuSlot];
  if(!v.tile.used||!v.tile.visible){closeDeviceMenu();return;}
  bool available=v.tile.type!=Blind&&v.tile.nodeId[0];
  enabled(deviceMenuTimer,available&&uiReady);
  String info;
  if(!available)info=U("Timer wymaga przypisanego przekaznika.","Timer requires an assigned relay.");
  else if(v.timerActive)info=screenTimerStatus(v);
  else if(!v.online)info=U("Urzadzenie offline","Device offline");
  setLabel(deviceMenuInfo,info.c_str());
}
static void openDeviceMenu(lv_event_t* e){
  int i=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  if(i<0||i>=MAX_TILES||!uiReady||settings||loginOverlay||restartOverlay||saverOverlay||screenData.restarting||screenData.saving)return;
  const TileView& v=screenData.tile[i];
  if(!v.tile.used||!v.tile.visible)return;
  closeDeviceMenu();closeTimerModal();deviceMenuSlot=uint8_t(i);
  deviceMenuOverlay=block(root,0,0,800,480,BG,0,false);
  lv_obj_set_style_bg_opa(deviceMenuOverlay,LV_OPA_70,0);
  lv_obj_add_flag(deviceMenuOverlay,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* menu=block(deviceMenuOverlay,183,148,434,184,CARD,18);
  label(menu,screenText(v.tile.name).c_str(),18,16,342,TEXT,23);
  button(menu,LV_SYMBOL_CLOSE,373,9,47,43,0x273650,closeDeviceMenuEvent);
  deviceMenuTimer=button(menu,"Timer",18,63,398,55,BLUE,openTimer,i);
  deviceMenuInfo=label(menu,"",18,131,398,MUTED,14);
  lv_obj_move_foreground(deviceMenuOverlay);refreshDeviceMenu();
}
static lv_obj_t* moreButton(lv_obj_t* parent,int slot){
  // Three actual circles (not a font glyph): reliable on LVGL's built-in fonts.
  lv_obj_t* more=button(parent,"",198,9,34,32,0x273650,openDeviceMenu,slot);
  for(int j=0;j<3;++j){
    auto* dot=block(more,15,6+j*8,4,4,TEXT,2,false);
    lv_obj_clear_flag(dot,LV_OBJ_FLAG_CLICKABLE);
  }
  return more;
}
static void drawTile(int i,int x,int y){
  TileView& v=screenData.tile[i];Tile& t=v.tile;
  lv_obj_t* o=block(body,x,y,244,154,CARD,16);cardObj[i]=o;
  uint32_t accent=t.type==Light?0xFBBF24:t.type==Socket?0x68A8FF:0xC3A6FF;
  lv_obj_t* glyph=block(o,12,12,46,46,0x0A1929,12,false);
  image(glyph,t.type==Light?&OneHomeAssets::light:t.type==Socket?&OneHomeAssets::socket:&OneHomeAssets::blind,7,7,accent);
  label(o,screenText(t.name).c_str(),68,13,125,TEXT,20);
  label(o,screenText(t.room).c_str(),68,39,125,MUTED,14);
  tileMenuButton[i]=moreButton(o,i);
  tileState[i]=label(o,"Offline",13,82,218,MUTED,14);
  if(t.type!=Blind){
    tileTimerText[i]=label(o,"",13,60,218,AMBER,14);
    tilePower[i]=button(o,U(LV_SYMBOL_POWER "  WLACZ",LV_SYMBOL_POWER "  TURN ON"),13,106,218,38,BLUE,touchControl,i,&tileAction[i]);
  }else label(o,U("Sterowanie niedostepne","Control unavailable"),13,115,218,MUTED,14);
  tileVisual[i]=0xFF;
  refreshTile(i);
}
static void cleanKeyboard(){
  if(keyboard){lv_keyboard_set_textarea(keyboard,nullptr);lv_obj_del(keyboard);keyboard=nullptr;}
}
static void clearSettingsRefs(){
  netSsid=netPass=netSwitch=netStatus=netAP=netMessage=netSave=nullptr;
  netList=scanButton=scanMessage=nullptr;renderedScan=UINT32_MAX;renderedTrial=255;selectedWifi[0]=0;selectedWifiOpen=false;
  wwwIP=wwwAP=nullptr;langChoice[0]=langChoice[1]=langMessage=langSave=nullptr;
  dateInput=clockInput=clockMessage=clockSave=clockAutoSwitch=nullptr;for(auto& o:saverChoice)o=nullptr;
  weatherTop=weatherDetail=nullptr;for(auto& b:sceneButtons)b=nullptr;
}
static void drawDashboard(){
  dashboardDirty=false;
  closeDeviceMenu();closeTimerModal();cleanKeyboard();clearSettingsRefs();
  for(int i=0;i<MAX_TILES;++i)cardObj[i]=tileState[i]=tilePower[i]=tileAction[i]=tileTimerText[i]=tileMenuButton[i]=nullptr;
  lv_obj_clean(body);lv_obj_scroll_to_y(body,0,LV_ANIM_OFF);lv_obj_add_flag(body,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(body,LV_DIR_VER);lv_obj_set_scrollbar_mode(body,LV_SCROLLBAR_MODE_AUTO);
  int slots[MAX_TILES],count=0;
  for(int i=0;i<MAX_TILES;++i)if(screenData.tile[i].tile.used&&screenData.tile[i].tile.visible)slots[count++]=i;
  for(int i=1;i<count;++i){int v=slots[i],j=i-1;while(j>=0&&screenData.tile[slots[j]].tile.order>screenData.tile[v].tile.order){slots[j+1]=slots[j];--j;}slots[j+1]=v;}
  int offset=4;
  if(screenData.weather.state!=WeatherOff){
    auto* weatherCard=block(body,0,offset,754,76,CARD,14,false);
    weatherTop=label(weatherCard,"",16,10,720,TEXT,20);
    weatherDetail=label(weatherCard,"",16,42,720,MUTED,14);
    offset+=86;
  }
  int nscene=0;
  for(auto& sc:screenData.scenes)if(sc.id)nscene++;
  if(nscene){
    label(body,U("Sceny","Scenes"),3,offset,740,MUTED,16);offset+=25;
    int pos=0;const char* icons[]={LV_SYMBOL_LIST,LV_SYMBOL_BELL,LV_SYMBOL_HOME,LV_SYMBOL_POWER};
    for(int i=0;i<SCENE_COUNT;i++)if(screenData.scenes[i].id){
      const SceneView& sc=screenData.scenes[i];String name=String(icons[sc.icon<=3?sc.icon:0])+" "+screenText(sc.name);
      sceneButtons[i]=button(body,name.c_str(),(pos%3)*255,offset+(pos/3)*54,244,46,0x293B57,touchScene,i);++pos;
    }
    offset+=((nscene+2)/3)*54+4;
  }
  for(int k=0;k<count;++k)drawTile(slots[k],(k%3)*255,offset+(k/3)*165);
  if(!count){
    if(offset==4)lv_obj_clear_flag(body,LV_OBJ_FLAG_SCROLLABLE);
    image(body,screenData.language==EnglishUK?&OneHomeClockAssets::emptyEN:&OneHomeClockAssets::emptyPL,215,offset+135,MUTED);
  }
  refreshHeader();
}
// The LVGL keyboard has its own default alignment. Anchor it to the
// bottom of its parent explicitly; never add a positive y offset.
static void loginLayout(bool keyboardShown){
  if(!loginModal)return;
  lv_obj_set_size(loginModal,620,224);
  if(keyboardShown)lv_obj_align(loginModal,LV_ALIGN_TOP_MID,0,20); // centered above system keyboard
  else lv_obj_center(loginModal);
}
static void keyboardFinished(lv_event_t*){
  if(keyboard){lv_obj_add_flag(keyboard,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keyboard,nullptr);}
  if(loginOverlay)loginLayout(false);
}
static void showFullKeyboard(lv_obj_t* target){
  if(!keyboard||!target||restartOverlay)return;
  if(loginOverlay)loginLayout(true);
  lv_keyboard_set_mode(keyboard,(target==dateInput||target==clockInput)?LV_KEYBOARD_MODE_NUMBER:LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(keyboard,target);
  lv_obj_align(keyboard,LV_ALIGN_BOTTOM_MID,0,0);
  lv_obj_clear_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(keyboard);
}
static void focusInput(lv_event_t* e){showFullKeyboard(lv_event_get_target(e));}
static void makeKeyboard(lv_obj_t* parent,lv_obj_t* target,bool show){
  keyboard=lv_keyboard_create(parent);
  lv_obj_set_size(keyboard,800,208);
  lv_obj_clear_flag(keyboard,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_SCROLL_ON_FOCUS));
  lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_align(keyboard,LV_ALIGN_BOTTOM_MID,0,0);
  lv_keyboard_set_textarea(keyboard,target);
  lv_obj_add_event_cb(keyboard,keyboardFinished,LV_EVENT_READY,nullptr);
  lv_obj_add_event_cb(keyboard,keyboardFinished,LV_EVENT_CANCEL,nullptr);
  lv_obj_move_foreground(keyboard);
  if(show)showFullKeyboard(target);
  else lv_obj_add_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
}
static lv_obj_t* input(lv_obj_t* parent,int x,int y,int w,const char* text,const char* placeholder,bool password,int max){
  lv_obj_t* ta=lv_textarea_create(parent);lv_obj_set_pos(ta,x,y);lv_obj_set_size(ta,w,43);
  lv_textarea_set_one_line(ta,true);lv_textarea_set_max_length(ta,max);
  lv_textarea_set_password_mode(ta,password);lv_textarea_set_text(ta,text);
  lv_textarea_set_placeholder_text(ta,placeholder);
  lv_obj_set_style_text_color(ta,lv_color_hex(TEXT),0);lv_obj_set_style_text_font(ta,font(18),0);
  lv_obj_set_style_bg_color(ta,lv_color_hex(0x101A29),0);
  lv_obj_set_style_border_color(ta,lv_color_hex(EDGE),0);lv_obj_set_style_radius(ta,9,0);
  lv_obj_clear_flag(ta,LV_OBJ_FLAG_SCROLL_ON_FOCUS);
  lv_obj_add_event_cb(ta,focusInput,LV_EVENT_CLICKED,nullptr);
  lv_obj_add_event_cb(ta,focusInput,LV_EVENT_FOCUSED,nullptr);
  return ta;
}
static void closeLogin(){
  cleanKeyboard();
  if(loginOverlay){lv_obj_del(loginOverlay);loginOverlay=nullptr;}
  loginModal=nullptr;loginUser=loginPass=loginMessage=loginButton=nullptr;
}
static void loginCancel(lv_event_t*){closeLogin();drawDashboard();}
static void loginSubmit(lv_event_t*){
  if(screenData.restarting)return;
  if(!uiReady){setLabel(loginMessage,U("Usluga sieciowa nie jest gotowa.","Network service is not ready."));return;}
  if(!lv_textarea_get_text(loginPass)[0]){setLabel(loginMessage,U("Wpisz haslo.","Enter your password."));return;}
  Request r={};r.kind=Login;
  copyText(r.user,sizeof(r.user),lv_textarea_get_text(loginUser));
  copyText(r.password,sizeof(r.password),lv_textarea_get_text(loginPass));
  if(xQueueSend(requests,&r,0)==pdTRUE){setLabel(loginMessage,U("Sprawdzanie...","Checking..."));enabled(loginButton,false);}
}
static void showLogin(){
  if(loginOverlay||restartOverlay||screenData.restarting)return;
  loginOverlay=block(root,0,0,800,480,0x081422,0,false);
  lv_obj_add_flag(loginOverlay,LV_OBJ_FLAG_CLICKABLE);
  loginModal=block(loginOverlay,0,0,620,224,CARD,20);
  image(loginModal,&OneHomeAssets::lock,20,13,GREEN);
  label(loginModal,U("Logowanie administratora","Administrator sign-in"),62,17,538,TEXT,24);
  label(loginModal,U("Login","Username"),20,57,278,MUTED,16);label(loginModal,U("Haslo","Password"),322,57,278,MUTED,16);
  loginUser=input(loginModal,20,80,278,"admin",U("Uzytkownik","Username"),false,23);
  loginPass=input(loginModal,322,80,278,"",U("Haslo","Password"),true,63);
  loginButton=button(loginModal,U("ZALOGUJ","SIGN IN"),20,139,282,46,BLUE,loginSubmit);
  button(loginModal,U("ANULUJ","CANCEL"),318,139,282,46,0x2B3C52,loginCancel);
  loginMessage=label(loginModal,U("Wprowadz haslo.","Enter your password."),20,195,580,MUTED,14);
  makeKeyboard(loginOverlay,loginPass,true);
  lv_obj_add_state(loginPass,LV_STATE_FOCUSED);
  lv_obj_move_foreground(keyboard);
}
static void chooseWifiEvent(lv_event_t* e){
  int i=(int)reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
  if(!netSsid||!netPass||screenData.wifi.state!=ScanReady||screenData.wifiTrial==TrialConnecting||i<0||i>=screenData.wifi.count)return;
  const WifiEntry& n=screenData.wifi.item[i];copyText(selectedWifi,sizeof(selectedWifi),n.ssid);selectedWifiOpen=!n.secured;
  lv_textarea_set_text(netSsid,n.ssid);lv_textarea_set_text(netPass,"");
  setLabel(netMessage,n.secured?U("Wpisz haslo, potem wybierz POLACZ.","Enter the password, then select CONNECT."):U("Siec otwarta. Wybierz POLACZ.","Open network. Select CONNECT."));
  if(n.secured)showFullKeyboard(netPass);
  else if(keyboard){lv_obj_add_flag(keyboard,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keyboard,nullptr);}
}
static void requestScanEvent(lv_event_t*){
  if(!uiReady||!uiToken||!netList||screenData.restarting||screenData.saving||screenData.wifiTrial==TrialConnecting)return;
  Request q={};q.kind=ScanWifi;q.token=uiToken;
  if(xQueueSend(requests,&q,0)==pdTRUE){
    setLabel(scanMessage,U("Wyszukiwanie sieci...","Searching for networks..."));enabled(scanButton,false);enabled(netSave,false);
  }else setLabel(scanMessage,U("Sprobuj ponownie.","Try again."));
}
static void renderWifiList(){
  if(!netList||renderedScan==screenData.wifi.generation)return;
  renderedScan=screenData.wifi.generation;lv_obj_clean(netList);lv_obj_scroll_to_y(netList,0,LV_ANIM_OFF);
  const WifiScanView& v=screenData.wifi;
  enabled(scanButton,v.state!=ScanRunning&&screenData.wifiTrial!=TrialConnecting);
  enabled(netSave,v.state!=ScanRunning&&screenData.wifiTrial!=TrialConnecting);
  if(v.state!=ScanReady||!v.count){
    const char* text=v.state==ScanRunning?U("Wyszukiwanie sieci...","Searching for networks..."):
      v.state==ScanFailed?U("Blad skanowania. Ponow.","Scan failed. Try again."):
      v.state==ScanReady?U("Nie znaleziono sieci.","No networks found."):U("Wyszukaj sieci Wi-Fi.","Find Wi-Fi networks.");
    setLabel(scanMessage,text);return;
  }
  setLabel(scanMessage,U("Wybierz siec z listy.","Choose a network from the list."));
  for(int i=0;i<v.count;++i){
    const WifiEntry& n=v.item[i];
    auto* row=button(netList,"",0,i*49,342,45,0x20354D,chooseWifiEvent,i);
    label(row,LV_SYMBOL_WIFI,8,12,24,GREEN,16);
    label(row,screenText(n.ssid).c_str(),36,4,296,TEXT,16);
    char info[64];snprintf(info,sizeof(info),"%d dBm  /  %s",(int)n.rssi,n.secured?U("Haslo","Secured"):U("Otwarta","Open"));
    label(row,info,36,24,296,MUTED,14);
  }
}
static void refreshNetworkUI(){
  String sta=screenData.staConnected?String("LAN: ")+screenData.staIp:
    screenData.connecting?String(U("LAN: laczenie z routerem...","LAN: connecting to router...")):String(U("LAN: brak polaczenia","LAN: not connected"));
  String ap=screenData.apActive?(screenData.apWanted?"AP: OneHome-Setup  /  192.168.4.1":U("AP: tryb awaryjny / oczekiwanie","AP: recovery mode / waiting")):
     U("AP: wylaczone","AP: disabled");
  if(screenData.wifiTrial==TrialConnecting)sta=String(U("Laczenie: ","Connecting: "))+screenText(screenData.trialSsid);
  setLabel(netStatus,sta.c_str());setLabel(netAP,ap.c_str());
  renderWifiList();
  if(netList&&renderedTrial!=screenData.wifiTrial){
    renderedTrial=screenData.wifiTrial;
    bool busy=renderedTrial==TrialConnecting;
    enabled(netSave,!busy&&screenData.wifi.state!=ScanRunning);
    enabled(scanButton,!busy&&screenData.wifi.state!=ScanRunning);
    if(busy)setLabel(netMessage,U("Sprawdzanie polaczenia z routerem...","Checking router connection..."));
    else if(renderedTrial==TrialFailed)setLabel(netMessage,U("Blad polaczenia. Sprawdz haslo.","Connection failed. Check password."));
    else if(renderedTrial==TrialSaveFailed)setLabel(netMessage,U("Blad zapisu. Zachowano ustawienia.","Save failed. Previous settings kept."));
  }
  String web=screenData.staConnected?String("http://")+screenData.staIp:String(U("LAN: brak adresu IP","LAN: no IP address"));
  setLabel(wwwIP,web.c_str());setLabel(wwwAP,screenData.apActive?"http://192.168.4.1 (OneHome-Setup)":U("Siec OneHome-Setup wylaczona","OneHome-Setup is disabled"));
}
static void saveNetEvent(lv_event_t*){
  if(screenData.restarting||screenData.saving||screenData.wifiTrial==TrialConnecting||screenData.wifi.state==ScanRunning)return;
  const char* ssid=lv_textarea_get_text(netSsid);const char* pass=lv_textarea_get_text(netPass);
  if(strlen(ssid)>32||strlen(pass)>63){setLabel(netMessage,U("Za dlugie dane Wi-Fi.","Wi-Fi details too long."));return;}
  if(!uiToken){setLabel(netMessage,U("Zaloguj sie ponownie.","Please sign in again."));return;}
  if(selectedWifi[0]&&!selectedWifiOpen&&!strcmp(selectedWifi,ssid)&&!pass[0]&&
     (strcmp(screenData.ssid,ssid)||!screenData.hasWifiPassword)){
    setLabel(netMessage,U("Wpisz haslo do tej sieci.","Enter the network password."));showFullKeyboard(netPass);return;
  }
  Request r={};r.kind=SaveNetwork;r.token=uiToken;
  r.apWanted=lv_obj_has_state(netSwitch,LV_STATE_CHECKED);
  r.target=!(selectedWifiOpen&&!strcmp(selectedWifi,ssid));
  copyText(r.ssid,sizeof(r.ssid),ssid);copyText(r.password,sizeof(r.password),pass);
  if(xQueueSend(requests,&r,0)==pdTRUE){setLabel(netMessage,U("Laczenie...","Connecting..."));enabled(netSave,false);enabled(scanButton,false);if(keyboard)lv_obj_add_flag(keyboard,LV_OBJ_FLAG_HIDDEN);}
}
static void drawSettings();
static void tabEvent(lv_event_t* e){
  if(screenData.restarting)return;
  uint8_t tab=(uint8_t)reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
  if(tab<5&&tab!=settingsTab){settingsTab=tab;drawSettings();}
}
static void selectLanguage(lv_event_t* e){
  uint8_t value=(uint8_t)reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
  if(value>EnglishUK||screenData.restarting)return;
  selectedLanguage=value;
  for(uint8_t i=0;i<2;++i)if(langChoice[i])lv_obj_set_style_bg_color(langChoice[i],lv_color_hex(i==value?BLUE:0x273650),0);
}
static void saveLanguageEvent(lv_event_t*){
  if(screenData.restarting||!uiToken||!uiReady)return;
  Request r={};r.kind=SaveLanguage;r.token=uiToken;r.target=selectedLanguage;
  if(xQueueSend(requests,&r,0)==pdTRUE){setLabel(langMessage,U("Zapisywanie...","Saving..."));enabled(langSave,false);enabled(langChoice[0],false);enabled(langChoice[1],false);}
}
static void selectSaver(lv_event_t* e){
  int i=(int)reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
  if(i<0||i>=5||screenData.restarting||screenData.saving)return;
  selectedSaver=saverOptions[i];
  for(int k=0;k<5;++k)if(saverChoice[k])lv_obj_set_style_bg_color(saverChoice[k],lv_color_hex(i==k?BLUE:0x273650),0);
}
static void saveClockEvent(lv_event_t*){
  if(screenData.restarting||screenData.saving||!uiToken||!uiReady)return;
  Request r={};r.kind=SaveClock;r.token=uiToken;r.idleSeconds=selectedSaver;r.target=lv_obj_has_state(clockAutoSwitch,LV_STATE_CHECKED);
  copyText(r.date,sizeof(r.date),lv_textarea_get_text(dateInput));
  copyText(r.clock,sizeof(r.clock),lv_textarea_get_text(clockInput));
  if(xQueueSend(requests,&r,0)==pdTRUE){
    setLabel(clockMessage,U("Zapisywanie...","Saving..."));enabled(clockSave,false);
    if(keyboard)lv_obj_add_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
  }
}
static void drawSettings(){
  closeDeviceMenu();closeTimerModal();cleanKeyboard();clearSettingsRefs();
  for(int i=0;i<MAX_TILES;++i)cardObj[i]=tileState[i]=tilePower[i]=tileAction[i]=tileTimerText[i]=tileMenuButton[i]=nullptr;
  lv_obj_clean(body);lv_obj_scroll_to_y(body,0,LV_ANIM_OFF);lv_obj_clear_flag(body,LV_OBJ_FLAG_SCROLLABLE);
  const char* tabs[]={U("Wi-Fi","Wi-Fi"),"WWW",U("Kafelki","Tiles"),U("Jezyk","Language"),U("Zegar","Clock")};
  for(int i=0;i<5;i++)button(body,tabs[i],i*152,4,146,48,settingsTab==i?BLUE:0x273650,tabEvent,i);
  lv_obj_t* p=block(body,0,64,754,302,CARD,17);
  if(settingsTab==0){
    label(p,U("Dostepne sieci","Available networks"),12,13,220,TEXT,18);
    scanButton=button(p,U(LV_SYMBOL_REFRESH "  Skanuj",LV_SYMBOL_REFRESH "  Scan"),238,8,122,36,0x293B57,requestScanEvent);
    netList=block(p,12,52,350,196,0x0D1D2D,10,false);
    lv_obj_add_flag(netList,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(netList,LV_DIR_VER);lv_obj_set_scrollbar_mode(netList,LV_SCROLLBAR_MODE_AUTO);
    scanMessage=label(p,U("Wyszukiwanie sieci...","Searching for networks..."),12,260,350,MUTED,14);
    netSsid=input(p,383,10,354,screenData.ssid,U("SSID / recznie","SSID / manual"),false,32);
    netPass=input(p,383,73,354,"",U("Haslo Wi-Fi","Wi-Fi password"),true,63);
    label(p,U("Haslo (puste: bez zmian dla zapisanej sieci)","Password (blank: keep saved password)"),383,53,354,MUTED,14);
    netSave=button(p,U("POLACZ I ZAPISZ","CONNECT AND SAVE"),383,124,354,45,BLUE,saveNetEvent);
    label(p,U("Nadawaj siec OneHome","Broadcast OneHome Wi-Fi"),383,186,270,TEXT,16);
    netSwitch=lv_switch_create(p);lv_obj_set_size(netSwitch,58,32);lv_obj_set_pos(netSwitch,679,178);
    if(screenData.apWanted)lv_obj_add_state(netSwitch,LV_STATE_CHECKED);
    netStatus=label(p,U("LAN: brak polaczenia","LAN: not connected"),383,221,354,TEXT,16);
    netAP=label(p,"AP: ...",383,243,354,MUTED,14);
    netMessage=label(p,U("Wybierz siec lub wpisz SSID.","Select a network or enter an SSID."),383,273,354,MUTED,14);
    makeKeyboard(root,netPass,false);
  }else if(settingsTab==1){
    label(p,U("Panel administracyjny WWW","Web administration"),20,20,710,TEXT,24);
    label(p,U("Adres w domowej sieci Wi-Fi:","Address on your home Wi-Fi:"),20,70,710,MUTED,16);
    wwwIP=label(p,U("LAN: brak adresu IP","LAN: no IP address"),20,101,710,0x7AB2FF,24);
    label(p,U("Adres w sieci OneHome:","Address on the OneHome network:"),20,157,710,MUTED,16);
    wwwAP=label(p,"http://192.168.4.1",20,188,710,0x7AB2FF,20);
    label(p,U("Zaloguj sie w przegladarce. Login: admin","Sign in using a browser. Username: admin"),20,251,710,MUTED,16);
  }else if(settingsTab==2){
    label(p,U("Konfiguracja kafelkow","Tile configuration"),20,22,710,TEXT,24);
    label(p,U("Otworz panel WWW i wybierz zakladke Kafelki.","Open the web panel and select Tiles."),20,73,710,MUTED,16);
    label(p,U("Dodawaj swiatla, gniazdka i rolety.","Add lights, sockets and blinds."),20,110,710,MUTED,16);
    label(p,U("Nadaj nazwe, wybierz pomieszczenie i przypisz modul.","Choose a name, room and controller."),20,147,710,MUTED,16);
    label(p,U("Zmiany beda widoczne po ponownym uruchomieniu.","Changes take effect after restart."),20,184,710,MUTED,16);
    label(p,(String("OneHome ")+ONEHOME_VERSION+" | by Supercode Polska").c_str(),20,252,710,MUTED,14);
  }else if(settingsTab==3){
    selectedLanguage=screenData.language;
    label(p,U("Jezyk systemu","System language"),20,20,714,TEXT,24);
    label(p,U("Wybierz jezyk ekranu i panelu WWW.","Choose a language for the display and web panel."),20,60,714,MUTED,16);
    langChoice[0]=button(p,"Polski (PL)",20,103,350,55,selectedLanguage==Polish?BLUE:0x273650,selectLanguage,Polish);
    langChoice[1]=button(p,U("Angielski (Wielka Brytania)","English (United Kingdom)"),384,103,350,55,selectedLanguage==EnglishUK?BLUE:0x273650,selectLanguage,EnglishUK);
    langMessage=label(p,U("Po zapisie centrala uruchomi sie ponownie.","The controller will restart after saving."),20,185,714,MUTED,16);
    langSave=button(p,U("ZAPISZ JEZYK","SAVE LANGUAGE"),20,232,714,48,BLUE,saveLanguageEvent);
  }else if(settingsTab==4){
    char d[11],c[6];clockStrings(d,c);selectedSaver=screenData.saverSeconds;
    label(p,U("Data (RRRRMMDD)","Date (YYYYMMDD)"),16,9,350,MUTED,16);
    label(p,U("Godzina (GGMM)","Time (HHMM)"),386,9,350,MUTED,16);
    dateInput=input(p,16,30,350,"",d[0]?d:"RRRRMMDD",false,10);
    clockInput=input(p,386,30,350,"",strcmp(c,"--:--")?c:"GGMM",false,5);
    label(p,U("Automatyczna synchronizacja NTP (internet)","Automatic NTP synchronization (internet)"),16,88,620,TEXT,16);
    clockAutoSwitch=lv_switch_create(p);lv_obj_set_size(clockAutoSwitch,58,32);lv_obj_set_pos(clockAutoSwitch,678,81);
    if(screenData.clockAuto)lv_obj_add_state(clockAutoSwitch,LV_STATE_CHECKED);
    label(p,U("Wygaszacz po bezczynnosci","Screensaver after inactivity"),16,123,720,TEXT,18);
    const char* names[]={U("Wylaczony","Off"),"30 s","1 min","2 min","5 min"};
    for(int k=0;k<5;++k)saverChoice[k]=button(p,names[k],16+k*145,150,134,37,selectedSaver==saverOptions[k]?BLUE:0x273650,selectSaver,k);
    label(p,U("Recznie: wpisz cyfry, wylacz NTP. Puste pola: bez zmian.","Manual: enter digits, disable NTP. Blank fields: no change."),16,194,720,MUTED,14);
    clockMessage=label(p,U("Strefa: Polska. Po zapisie OneHome uruchomi sie ponownie.","Zone: Poland. OneHome will restart after saving."),16,218,720,MUTED,14);
    clockSave=button(p,U("ZAPISZ","SAVE"),16,248,720,42,BLUE,saveClockEvent);
    makeKeyboard(root,dateInput,false);
  }
  refreshHeader();refreshNetworkUI();
  if(settingsTab==0&&screenData.wifiTrial!=TrialConnecting&&screenData.wifi.state!=ScanRunning)requestScanEvent(nullptr);
}
static void exitSettings(){
  if(uiToken&&uiReady){Request r={};r.kind=Logout;r.token=uiToken;xQueueSend(requests,&r,0);}
  uiToken=0;settings=false;drawDashboard();
}
static void gearEvent(lv_event_t*){
  if(screenData.restarting)return;
  if(settings)exitSettings();else showLogin();
}
// Optical glyph bounds measured from OneHomeClockAssets.h alpha masks.
// Keep the original font and height; lay out only the visible ink with
// consistent spacing. The transparent borders may overlap harmlessly.
static constexpr uint8_t clockInkLeft[]={18, 33, 17, 17, 16, 17, 17, 21, 18, 16, 22, 18};
static constexpr uint8_t clockInkWidth[]={73, 33, 74, 71, 76, 75, 76, 64, 72, 76, 65, 14};
static constexpr int clockDigitGap=8,clockColonGap=12,clockLineY=105;
static void clockGlyphPositions(const int (&digits)[4],int (&positions)[5]){
  const int glyphs[]={digits[0],digits[1],11,digits[2],digits[3]};
  const int gaps[]={clockDigitGap,clockColonGap,clockColonGap,clockDigitGap};
  int total=0;
  for(int i=0;i<5;++i){total+=clockInkWidth[glyphs[i]];if(i<4)total+=gaps[i];}
  int x=(800-total)/2;
  for(int i=0;i<5;++i){
    positions[i]=x-clockInkLeft[glyphs[i]];
    x+=clockInkWidth[glyphs[i]];if(i<4)x+=gaps[i];
  }
}
static void updateSaver(){
  if(!saverOverlay)return;
  char date[11],clock[6];clockStrings(date,clock);
  const int positions[]={0,1,3,4};
  int digits[4];bool layoutChanged=false;
  for(int i=0;i<4;++i){
    char c=clock[positions[i]];
    digits[i]=c>='0'&&c<='9'?c-'0':10;
    if(lastDigit[i]!=digits[i]){
      lv_img_set_src(saverDigits[i],OneHomeClockAssets::digits[digits[i]]);
      lastDigit[i]=digits[i];layoutChanged=true;
    }
  }
  if(layoutChanged){
    int x[5];clockGlyphPositions(digits,x);
    lv_obj_set_pos(saverDigits[0],x[0],clockLineY);
    lv_obj_set_pos(saverDigits[1],x[1],clockLineY);
    lv_obj_set_pos(saverColon,x[2],clockLineY);
    lv_obj_set_pos(saverDigits[2],x[3],clockLineY);
    lv_obj_set_pos(saverDigits[3],x[4],clockLineY);
  }
  char line[80];tm t={};
  if(clockParts(t)){
    const char* pl[]={"Niedziela","Poniedzialek","Wtorek","Sroda","Czwartek","Piatek","Sobota"};
    const char* en[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    snprintf(line,sizeof(line),U("%s, %02d.%02d.%04d%s","%s, %02d/%02d/%04d%s"),screenData.language==EnglishUK?en[t.tm_wday]:pl[t.tm_wday],t.tm_mday,t.tm_mon+1,t.tm_year+1900,clockQuality.load()==ClockApproximate?" (~)":"");
  }else copyText(line,sizeof(line),U("Ustaw date i godzine","Set date and time"));
  setLabel(saverDate,line);refreshWeatherUI();
}
static void hideSaver(){
  if(saverOverlay){lv_obj_del(saverOverlay);saverOverlay=saverDate=saverWeather=saverColon=nullptr;for(auto& d:saverDigits)d=nullptr;}
}
static void wakeSaver(lv_event_t*){
  hideSaver();
  lv_disp_trig_activity(lv_disp_get_default());
  if(dashboardDirty)drawDashboard();
  else{for(int i=0;i<MAX_TILES;++i)refreshTile(i);refreshHeader();}
}
static void showSaver(){
  if(saverOverlay||restartOverlay||settings||loginOverlay||timerOverlay||deviceMenuOverlay)return;
  saverOverlay=block(root,0,0,800,480,0x000000,0,false);
  lv_obj_add_flag(saverOverlay,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(saverOverlay,wakeSaver,LV_EVENT_CLICKED,nullptr);
  for(int i=0;i<4;++i){saverDigits[i]=image(saverOverlay,OneHomeClockAssets::digits[10],0,clockLineY,TEXT);lastDigit[i]=-1;}
  saverColon=image(saverOverlay,&OneHomeClockAssets::colon,0,clockLineY,TEXT);
  saverDate=label(saverOverlay,"",0,300,800,TEXT,32);
  lv_obj_set_style_text_align(saverDate,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_clear_flag(saverDate,LV_OBJ_FLAG_CLICKABLE);
  saverWeather=label(saverOverlay,"",0,371,800,MUTED,20);lv_obj_set_style_text_align(saverWeather,LV_TEXT_ALIGN_CENTER,0);lv_obj_clear_flag(saverWeather,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_move_foreground(saverOverlay);updateSaver();refreshWeatherUI();
}
static void showRestart(){
  if(restartOverlay)return;
  hideSaver();closeDeviceMenu();closeTimerModal();
  restartOverlay=block(root,0,0,800,480,BG,0,false);
  lv_obj_add_flag(restartOverlay,LV_OBJ_FLAG_CLICKABLE);
  image(restartOverlay,&OneHomeAssets::mark,300,146,GREEN);
  image(restartOverlay,&OneHomeAssets::word,356,151,TEXT);
  auto* a=label(restartOverlay,U("Zapisywanie ustawien...","Saving settings..."),20,230,760,TEXT,24);
  lv_obj_set_style_text_align(a,LV_TEXT_ALIGN_CENTER,0);
  auto* b=label(restartOverlay,U("Urzadzenie zostanie ponownie uruchomione.","The device will restart."),20,274,760,MUTED,20);
  lv_obj_set_style_text_align(b,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_move_foreground(restartOverlay);
}
static void screenTick(lv_timer_t*){
  if(screenData.restarting)return;
  Snapshot next;
  if(xQueueReceive(snapshots,&next,0)==pdTRUE){
    if(next.restarting||next.saving){screenData=next;showRestart();return;}
    if(restartOverlay){lv_obj_del(restartOverlay);restartOverlay=nullptr;}
    if(next.language!=screenData.language||(next.weather.state==WeatherOff)!=(screenData.weather.state==WeatherOff))dashboardDirty=true;
    for(int i=0;i<SCENE_COUNT;i++)if(next.scenes[i].id!=screenData.scenes[i].id||strcmp(next.scenes[i].name,screenData.scenes[i].name)||next.scenes[i].icon!=screenData.scenes[i].icon)dashboardDirty=true;
    for(int i=0;i<MAX_TILES;++i)if(memcmp(&screenData.tile[i].tile,&next.tile[i].tile,sizeof(Tile)))dashboardDirty=true;
    screenData=next;
    if(!saverOverlay){
      if(!settings&&!loginOverlay&&dashboardDirty)drawDashboard();
      else if(settings){refreshNetworkUI();}
      else for(int i=0;i<MAX_TILES;++i)refreshTile(i);
    }
  }
  if(screenData.restarting||screenData.saving)return;
  if(saverOverlay)updateSaver();
  else {
    refreshHeader();refreshDeviceMenu();refreshTimerModal();
    if(!settings&&!loginOverlay&&!timerOverlay&&!deviceMenuOverlay&&screenData.saverSeconds&&lv_disp_get_inactive_time(lv_disp_get_default())>=uint32_t(screenData.saverSeconds)*1000UL)showSaver();
  }
  Reply r;
  while(xQueueReceive(replies,&r,0)==pdTRUE){
    if(r.kind==LoginAccepted){
      if(loginOverlay){closeLogin();settings=true;settingsTab=0;uiToken=r.token;uiLoginAt=millis();drawSettings();}
      else {Request q={};q.kind=Logout;q.token=r.token;xQueueSend(requests,&q,0);}
    }else if(r.kind==LoginRejected){
      if(loginOverlay){setLabel(loginMessage,U("Nieprawidlowe dane lub chwilowa blokada.","Incorrect credentials or temporarily locked."));enabled(loginButton,true);}
    }else if(r.kind==NetworkSaved){
      if(settings){uiLoginAt=millis();setLabel(netMessage,U("Zapisano. OneHome uruchomi sie ponownie.","Saved. OneHome will restart."));enabled(netSave,false);}
    }else if(r.kind==NetworkRejected){
      if(settings){setLabel(netMessage,U("Blad danych lub Wi-Fi jest zajete.","Invalid details or Wi-Fi is busy."));enabled(netSave,true);enabled(scanButton,true);}
    }else if(r.kind==ScanRejected){
      if(settings&&settingsTab==0){setLabel(scanMessage,U("Wi-Fi zajete. Sprobuj ponownie.","Wi-Fi busy. Try again."));enabled(scanButton,true);enabled(netSave,true);}
    }else if(r.kind==LanguageRejected){
      if(settings&&settingsTab==3){setLabel(langMessage,U("Nie udalo sie zapisac jezyka.","Could not save language."));enabled(langSave,true);enabled(langChoice[0],true);enabled(langChoice[1],true);}
    }else if(r.kind==ClockRejected){
      if(settings&&settingsTab==4){setLabel(clockMessage,U("Bledna data, godzina lub blad zapisu.","Invalid date, time or save error."));enabled(clockSave,true);}
    }else if(r.kind==TimerStarted||r.kind==TimerCancelled||r.kind==TimerRejected){
      if(timerOverlay&&r.token==selectedTimerSlot&&timerBusy){
        timerBusy=false;
        setLabel(timerMessage,r.kind==TimerStarted?U("Timer uruchomiony.","Timer started."):r.kind==TimerCancelled?U("Timer anulowany.","Timer cancelled."):U("Nie udalo sie. Sprawdz urzadzenie.","Could not complete. Check device."));
        refreshTimerModal();
      }
    }else if(r.kind==SessionExpired&&settings){exitSettings();showLogin();}
  }
  if(settings&&uint32_t(millis()-uiLoginAt)>=10UL*60UL*1000UL)exitSettings();
}
// Two separate, static phases. No dashboard behind the logo, no Wi-Fi or
// flash work during the logo phase, and no RGB/PCLK/DMA modifications.
static void startDashboard(lv_timer_t*){
  // Read only the locale before drawing. No Flash write and no Wi-Fi yet.
  screenData.saverSeconds=60;screenData.clockAuto=true;screenData.weather.state=WeatherOff;
  if(preferences.begin("onehome",true)){screenData.language=readLanguage(preferences);screenData.saverSeconds=readSaver(preferences);preferences.end();}
  lv_obj_clean(root);
  lv_obj_t* top=block(root,0,0,800,80,HEADER,0,false);
  topInfo=label(top,LV_SYMBOL_WIFI,15,12,28,MUTED,16);
  lv_obj_set_style_text_align(topInfo,LV_TEXT_ALIGN_CENTER,0);
  topClock=label(top,"--:--",49,12,58,TEXT,16);
  topDate=label(top,"--.--.----",111,12,126,MUTED,16);
  topTitle=label(top,U("Moj dom","My home"),18,40,246,TEXT,20);
  image(top,&OneHomeAssets::mark,284,17,GREEN);
  image(top,&OneHomeAssets::word,336,11,TEXT);
  label(top,"by Supercode Polska",338,49,190,MUTED,14);
  lastWifiVisual=255;
  button(top,U(LV_SYMBOL_SETTINGS "  Ustawienia",LV_SYMBOL_SETTINGS "  Settings"),617,14,166,52,BLUE,gearEvent,0,&gearLabel);
  lv_obj_set_style_text_font(gearLabel,font(18),0);
  body=block(root,20,89,760,391,BG,0,false);
  snapshots=xQueueCreate(1,sizeof(Snapshot));requests=xQueueCreate(8,sizeof(Request));replies=xQueueCreate(4,sizeof(Reply));
  uiReady=snapshots&&requests&&replies;
  drawDashboard();lv_disp_trig_activity(lv_disp_get_default());
  Serial.println("[OneHome] UI ready (dashboard, original RGB timing)");
  if(uiReady){
    uiReady=xTaskCreate(networkTask,"OneHome",14336,nullptr,1,nullptr)==pdPASS;
    if(uiReady)lv_timer_create(screenTick,200,nullptr);
  }
  if(!uiReady)Serial.println("[OneHome] Network start failed");
}
#ifndef ONEHOME_STARTUP_LOGO_MS
#define ONEHOME_STARTUP_LOGO_MS 1500
#endif
static constexpr uint32_t STARTUP_LOGO_MS=ONEHOME_STARTUP_LOGO_MS;
static void start(){
  root=lv_scr_act();lv_obj_clean(root);
  lv_obj_set_style_bg_color(root,lv_color_hex(BG),0);lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
  lv_obj_clear_flag(root,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_SCROLL_ON_FOCUS));
  uiReady=false;
  if(STARTUP_LOGO_MS==0){startDashboard(nullptr);return;}
  // The logo is the only content on the active screen during this phase.
  image(root,&OneHomeAssets::mark,300,195,GREEN);
  image(root,&OneHomeAssets::word,356,199,TEXT);
  lv_obj_t* credit=label(root,"by Supercode Polska",200,251,400,MUTED,18);
  lv_obj_set_style_text_align(credit,LV_TEXT_ALIGN_CENTER,0);
  Serial.println("[OneHome] Startup logo");
  // LVGL runs this callback under the same UI task as the existing timers.
  // Do not block setup()/LVGL with delay(). Run once, then start the normal UI.
  lv_timer_t* boot=lv_timer_create(startDashboard,STARTUP_LOGO_MS,nullptr);
  if(boot)lv_timer_set_repeat_count(boot,1);
  else startDashboard(nullptr); // never leave the device stuck at a logo
}

// Waveshare: optional backlight blackout on save only. No RGB timing changes.
// Both start() and start(board) are supported.
template<class BoardT> static void start(BoardT* board){
  if(board){
    static BoardT* displayBoard=board;
    if(board->getBacklight())backlight=[](bool on){auto* b=displayBoard->getBacklight();if(b){if(on)b->on();else b->off();}};
  }
  start();
}
} // namespace OneHome
