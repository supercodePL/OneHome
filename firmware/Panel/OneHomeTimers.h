// One transient, one-shot timer per assigned binary channel. Monotonic time,
// never wall-clock time; restart cancels every timer, with no deferred replay.
static constexpr uint16_t TIMER_MAX_MINUTES=1440;
struct DeviceTimer {
  bool active,on,simulation;
  uint32_t started,duration,session;
  char node[24],name[64];
};
static DeviceTimer timers[MAX_NODES]={};
static void resetTimers(){memset(timers,0,sizeof(timers));}
static uint32_t timerSeconds(const DeviceTimer& t){
  if(!t.active)return 0;
  uint32_t elapsed=uint32_t(millis()-t.started);
  return elapsed>=t.duration?0:(t.duration-elapsed+999)/1000;
}
static int timerNode(int tile){
  if(tile<0||tile>=MAX_TILES)return -1;
  const Tile& t=config.tiles[tile];
  return t.used&&t.type!=Blind&&t.nodeId[0]?findNode(t.nodeId):-1;
}
static const DeviceTimer* activeTileTimer(int tile){
  int n=timerNode(tile);return n>=0&&timers[n].active&&!strcmp(timers[n].node,config.nodes[n])?&timers[n]:nullptr;
}
static bool startDeviceTimer(int tile,uint16_t minutes,bool on,EventSource source){
  int n=timerNode(tile);
  if(n<0||restartPending||saving||!minutes||minutes>TIMER_MAX_MINUTES||!online(n)||runtime[n].pending>=0||timers[n].active)return false;
  DeviceTimer& t=timers[n];t={};t.active=true;t.on=on;t.started=millis();t.duration=uint32_t(minutes)*60000UL;
  t.simulation=runtime[n].simulation;t.session=runtime[n].session;
  copyText(t.node,sizeof(t.node),config.nodes[n]);copyText(t.name,sizeof(t.name),nodeLabel(n));
  addEvent(on?EvTimerOn:EvTimerOff,source,t.name,minutes);
  return true;
}
static bool cancelDeviceTimer(int tile,EventSource source){
  int n=timerNode(tile);if(n<0||!activeTileTimer(tile))return false;
  addEvent(EvTimerCancel,source,timers[n].name);timers[n]={};return true;
}
static void cancelTimersForRestart(){
  for(auto& t:timers)if(t.active){addEvent(EvTimerRestart,SrcSystem,t.name);t={};}
}
static void timerTick(){
  if(restartPending||saving)return;
  for(int n=0;n<MAX_NODES;++n){
    DeviceTimer& t=timers[n];if(!t.active)continue;
    bool valid=!strcmp(t.node,config.nodes[n])&&nodeIsAssigned(t.node);
    // Session or TEST/live mode change must never replay a timer on different hardware.
    if(!valid||(online(n)&&(runtime[n].session!=t.session||runtime[n].simulation!=t.simulation))){
      addEvent(EvTimerSkip,SrcTimer,t.name);t={};continue;
    }
    if(uint32_t(millis()-t.started)<t.duration)continue;
    bool ok=online(n)&&runtime[n].pending<0&&setCommand(n,t.on,SrcTimer);
    addEvent(ok?EvTimerRun:EvTimerSkip,SrcTimer,t.name);t={};
  }
}
