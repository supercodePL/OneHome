// Network-task owned history. RTC RAM avoids live flash writes on the RGB panel.
enum EventKind:uint8_t {
  EvBoot,EvRestart,EvWifiUp,EvWifiDown,EvModuleUp,EvModuleDown,
  EvRequestOn,EvRequestOff,EvConfirmedOn,EvConfirmedOff,EvReportedOn,EvReportedOff,
  EvUnconfirmed,EvSceneRun,EvSceneSkip,EvScheduleRun,EvScheduleSkip,
  EvTimerOn,EvTimerOff,EvTimerCancel,EvTimerRestart,EvTimerRun,EvTimerSkip,
  EvLogin,EvLoginFail,EvClockSync,EvCleared,EvKindCount
};
enum EventSource:uint8_t {SrcSystem,SrcWeb,SrcTouch,SrcScene,SrcSchedule,SrcTimer,SrcModule,SrcCount};
static constexpr uint32_t HISTORY_MAGIC=0x4F484C36;
static constexpr int HISTORY_LIMIT=48;
struct HistoryEntry {
  uint32_t epoch,uptime;
  uint16_t detail; // timer duration in minutes or TEST flag for relay events
  uint8_t kind,source,quality;
  char subject[64];
};
struct HistoryStore {
  uint32_t magic;
  uint8_t next,count;
  HistoryEntry entries[HISTORY_LIMIT];
};
static_assert(sizeof(HistoryStore)<=4096,"History must fit in a small RTC-memory budget");
RTC_NOINIT_ATTR static HistoryStore historyStore;
static bool historyReady=false,historyWifiUp=false,historyOnline[MAX_NODES]={};
static uint8_t historyClockQuality=ClockUnknown;
static uint8_t pendingSource[MAX_NODES]={};
static void addEvent(EventKind kind,EventSource source,const char* subject="",uint16_t detail=0){
  if(!historyReady)return;
  HistoryEntry e={};e.kind=kind;e.source=source;e.detail=detail;e.uptime=millis()/1000;
  e.quality=clockQuality.load();time_t now=time(nullptr);
  if(e.quality!=ClockUnknown&&validClockEpoch(now))e.epoch=uint32_t(now);
  else e.quality=ClockUnknown;
  copyText(e.subject,sizeof(e.subject),subject);
  historyStore.entries[historyStore.next]=e;
  historyStore.next=uint8_t((historyStore.next+1)%HISTORY_LIMIT);
  if(historyStore.count<HISTORY_LIMIT)++historyStore.count;
}
static void initHistory(){
  if(esp_reset_reason()!=ESP_RST_SW||historyStore.magic!=HISTORY_MAGIC||
     historyStore.next>=HISTORY_LIMIT||historyStore.count>HISTORY_LIMIT){
    historyStore={};historyStore.magic=HISTORY_MAGIC;
  }else{
    // Reject malformed retained records rather than reading arbitrary RTC bytes.
    for(int k=0;k<historyStore.count;++k){
      const HistoryEntry& e=historyStore.entries[(historyStore.next+HISTORY_LIMIT-1-k)%HISTORY_LIMIT];
      if(e.kind>=EvKindCount||e.source>=SrcCount||e.quality>ClockNetwork||e.subject[63]){
        historyStore={};historyStore.magic=HISTORY_MAGIC;break;
      }
    }
  }
  historyReady=true;historyWifiUp=false;historyClockQuality=clockQuality.load();
  memset(historyOnline,0,sizeof(historyOnline));memset(pendingSource,0,sizeof(pendingSource));
  addEvent(EvBoot,SrcSystem,"OneHome",uint16_t(esp_reset_reason()));
}
static const HistoryEntry& historyNewest(int index){
  return historyStore.entries[(historyStore.next+HISTORY_LIMIT-1-index)%HISTORY_LIMIT];
}
static const char* nodeLabel(int n){
  if(n<0||n>=MAX_NODES)return "";
  for(const Tile& t:config.tiles)if(t.used&&t.name[0]&&!strcmp(t.nodeId,config.nodes[n]))return t.name;
  return config.nodes[n];
}
static bool relayId(const char* id);
static bool sameHistoryModule(int a,int b){
  if(!config.nodes[a][0]||!config.nodes[b][0])return false;
  return a==b||(relayId(config.nodes[a])&&relayId(config.nodes[b])&&!strncmp(config.nodes[a],config.nodes[b],17));
}
static void historyTick(){
  if(!historyReady)return;
  uint8_t q=clockQuality.load();
  if(q==ClockNetwork&&historyClockQuality!=ClockNetwork)addEvent(EvClockSync,SrcSystem);
  historyClockQuality=q;
  if(historyWifiUp!=staConnected){
    historyWifiUp=staConnected;addEvent(staConnected?EvWifiUp:EvWifiDown,SrcSystem);
  }
  bool handled[MAX_NODES]={};
  for(int i=0;i<MAX_NODES;++i){
    if(handled[i]||!config.nodes[i][0])continue;
    bool was=false,now=false;
    for(int j=i;j<MAX_NODES;++j)if(sameHistoryModule(i,j)){
      handled[j]=true;was|=historyOnline[j];now|=online(j);
    }
    if(was!=now){
      char module[24];copyText(module,sizeof(module),config.nodes[i]);
      if(relayId(module))module[17]=0;
      addEvent(now?EvModuleUp:EvModuleDown,SrcModule,module);
    }
  }
  for(int i=0;i<MAX_NODES;++i)historyOnline[i]=online(i);
}
static void losePending(int n){
  if(runtime[n].pending<0)return;
  addEvent(EvUnconfirmed,EventSource(pendingSource[n]),nodeLabel(n),runtime[n].simulation);
  runtime[n].pending=-1;
}
static void observeNode(int n,bool on,uint32_t session,bool sim){
  NodeState& r=runtime[n];
  bool continuous=online(n)&&r.session==session&&r.simulation==sim;
  bool changed=continuous&&r.on!=on;
  if(!continuous||(r.pending>=0&&uint32_t(millis()-r.sentAt)>10000))losePending(n);
  r.session=session;r.simulation=sim;r.seen=true;r.lastSeen=millis();r.on=on;
  if(r.pending>=0&&r.on==(r.pending==1)){
    addEvent(on?EvConfirmedOn:EvConfirmedOff,EventSource(pendingSource[n]),nodeLabel(n),sim);
    r.pending=-1;
  }else if(changed)addEvent(on?EvReportedOn:EvReportedOff,SrcModule,nodeLabel(n),sim);
}
