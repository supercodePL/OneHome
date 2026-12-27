// Included inside namespace OneHome, after the existing node command helpers.
static constexpr uint32_t EXTRA_MAGIC=0x4F483530, RUN_MAGIC=0x4F485235;
static ExtraConfig extras={};
struct RunMarker {uint32_t id,day;};
struct RetainedRuns {uint32_t magic;RunMarker run[SCHEDULE_COUNT];};
RTC_NOINIT_ATTR static RetainedRuns retainedRuns;
static int64_t lastScheduleMinute=-1;
static bool validPlace(float lat,float lon){return isfinite(lat)&&isfinite(lon)&&lat>=-90&&lat<=90&&lon>=-180&&lon<=180;}
static bool nodeIsAssigned(const char* id){
  if(!id[0])return false;
  for(const Tile& t:config.tiles)if(t.used&&t.type!=Blind&&!strcmp(t.nodeId,id))return true;
  return false;
}
static bool sceneById(uint32_t id,int& slot){if(id)for(int i=0;i<SCENE_COUNT;i++)if(extras.scenes[i].id==id){slot=i;return true;}return false;}
static void loadExtras(){
  extras={};extras.magic=EXTRA_MAGIC;extras.nextId=1;
  copyText(extras.city,sizeof(extras.city),"Warszawa");extras.lat=52.2297f;extras.lon=21.0122f;extras.weatherEnabled=1;
  if(storageReady&&preferences.getBytesLength("extra50")==sizeof(extras)){
    ExtraConfig e={};
    if(preferences.getBytes("extra50",&e,sizeof(e))==sizeof(e)&&e.magic==EXTRA_MAGIC&&e.nextId&&validPlace(e.lat,e.lon)&&e.weatherEnabled<=1){
      e.city[32]=0;
      for(Scene& s:e.scenes){s.name[24]=0;if(s.count>SCENE_ACTIONS||s.icon>3)s={};for(auto& a:s.action){a.node[23]=0;if(a.on>1)s.id=0;}}
      for(Schedule& s:e.schedules){s.node[23]=0;if(s.minute>=1440||s.days>127||!s.days||s.on>1||s.enabled>1)s={};}
      extras=e;
    }
  }
  if(esp_reset_reason()==ESP_RST_POWERON||retainedRuns.magic!=RUN_MAGIC){retainedRuns={};retainedRuns.magic=RUN_MAGIC;}
  lastScheduleMinute=-1;
}
static bool saveExtras(const ExtraConfig& next){
  if(!storageReady||restartPending)return false;
  beginConfigSave();persistOk=preferences.putBytes("extra50",&next,sizeof(next))==sizeof(next);
  if(!persistOk){cancelConfigSave();return false;}
  extras=next;++revision;return true;
}
// Preflight all scene targets; relays still confirm independently.
// No commands are queued to stale, unsupported or offline devices.
static bool sceneReady(int i){
  if(i<0||i>=SCENE_COUNT||!extras.scenes[i].id||restartPending)return false;
  const Scene& s=extras.scenes[i];
  if(!s.count||s.count>SCENE_ACTIONS)return false;
  for(int j=0;j<s.count;++j){
    const SceneAction& a=s.action[j];int n=findNode(a.node);
    if(!nodeIsAssigned(a.node)||!online(n)||runtime[n].pending>=0)return false;
  }
  return true;
}
static bool runScene(int i,EventSource source=SrcSystem){
  if(!sceneReady(i)){
    if(i>=0&&i<SCENE_COUNT&&extras.scenes[i].id)addEvent(EvSceneSkip,source,extras.scenes[i].name);
    return false;
  }
  const Scene& s=extras.scenes[i];
  for(int j=0;j<s.count;++j)setCommand(findNode(s.action[j].node),s.action[j].on,source==SrcSchedule?SrcSchedule:SrcScene);
  addEvent(EvSceneRun,source,s.name);return true;
}
static void scheduleTick(){
  if(saving||restartPending||clockQuality.load()<ClockManual){lastScheduleMinute=-1;return;}
  time_t now=time(nullptr);tm t={};if(!localtime_r(&now,&t)||t.tm_year<100||t.tm_year>199){lastScheduleMinute=-1;return;}
  int64_t minute=int64_t(now)/60;
  if(lastScheduleMinute==minute)return;
  bool next=lastScheduleMinute>=0&&minute==lastScheduleMinute+1;lastScheduleMinute=minute;
  if(!next)return; // boot or NTP jump: never replay previous/missed events
  uint32_t day=uint32_t(t.tm_year+1900)*366u+t.tm_yday;
  for(int i=0;i<SCHEDULE_COUNT;++i){
    const Schedule& s=extras.schedules[i];RunMarker& marker=retainedRuns.run[i];
    if(!s.id||!s.enabled||!(s.days&(1u<<t.tm_wday))||s.minute!=t.tm_hour*60+t.tm_min)continue;
    if(marker.id==s.id&&marker.day>=day)continue; // no second firing on the repeated autumn hour
    marker.id=s.id;marker.day=day; // missed/offline actions are skipped, never queued for later
    bool ok=false;
    char target[64]="";
    if(s.sceneId){int slot;if(sceneById(s.sceneId,slot)){copyText(target,sizeof(target),extras.scenes[slot].name);ok=runScene(slot,SrcSchedule);}}
    else {int n=findNode(s.node);copyText(target,sizeof(target),n>=0?nodeLabel(n):s.node);if(nodeIsAssigned(s.node)&&online(n)&&runtime[n].pending<0)ok=setCommand(n,s.on,SrcSchedule);}
    addEvent(ok?EvScheduleRun:EvScheduleSkip,SrcSchedule,target);
    Serial.printf("[OneHome] Schedule %lu: %s\n",(unsigned long)s.id,ok?"queued":"skipped");
  }
}
