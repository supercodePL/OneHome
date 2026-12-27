// Included after authenticated web/form helpers and extraPage().
// All log and timer endpoints are local and require user authentication;
// every mutation also requires CSRF and a current configuration revision.
static const char* eventText(uint8_t kind){
  switch(kind){
    case EvBoot:return W("Uruchomiono centralę","Controller started");
    case EvRestart:return W("Zapisano ustawienia – restart","Settings saved – restart");
    case EvWifiUp:return W("Połączono z siecią Wi-Fi","Connected to Wi-Fi");
    case EvWifiDown:return W("Utracono łączność Wi-Fi","Wi-Fi connection lost");
    case EvModuleUp:return W("Moduł online","Module online");
    case EvModuleDown:return W("Moduł offline","Module offline");
    case EvRequestOn:return W("Polecenie włączenia","On command");
    case EvRequestOff:return W("Polecenie wyłączenia","Off command");
    case EvConfirmedOn:return W("Moduł potwierdził włączenie","Module confirmed on");
    case EvConfirmedOff:return W("Moduł potwierdził wyłączenie","Module confirmed off");
    case EvReportedOn:return W("Moduł zgłosił włączenie","Module reported on");
    case EvReportedOff:return W("Moduł zgłosił wyłączenie","Module reported off");
    case EvUnconfirmed:return W("Brak potwierdzenia polecenia","Command not confirmed");
    case EvSceneRun:return W("Uruchomiono scenę","Scene started");
    case EvSceneSkip:return W("Nie uruchomiono sceny","Scene skipped");
    case EvScheduleRun:return W("Wykonano harmonogram – polecenie","Schedule command issued");
    case EvScheduleSkip:return W("Pominięto harmonogram","Schedule skipped");
    case EvTimerOn:return W("Ustawiono timer włączenia","On timer started");
    case EvTimerOff:return W("Ustawiono timer wyłączenia","Off timer started");
    case EvTimerCancel:return W("Anulowano timer","Timer cancelled");
    case EvTimerRestart:return W("Anulowano timer przed restartem","Timer cancelled before restart");
    case EvTimerRun:return W("Upłynął timer – polecenie","Timer elapsed – command issued");
    case EvTimerSkip:return W("Pominięto timer – niedostępne urządzenie","Timer skipped – device unavailable");
    case EvLogin:return W("Zalogowano na ekranie","Touchscreen sign-in");
    case EvLoginFail:return W("Nieudane logowanie na ekranie","Touchscreen sign-in failed");
    case EvClockSync:return W("Zsynchronizowano zegar","Clock synchronized");
    case EvCleared:return W("Wyczyszczono historię","History cleared");
    default:return "";
  }
}
static const char* eventSource(uint8_t source){
  switch(source){
    case SrcWeb:return "WWW";
    case SrcTouch:return W("Ekran","Touchscreen");
    case SrcScene:return W("Scena","Scene");
    case SrcSchedule:return W("Harmonogram","Schedule");
    case SrcTimer:return "Timer";
    case SrcModule:return W("Moduł","Module");
    default:return W("System","System");
  }
}
static uint8_t eventCategory(uint8_t kind){
  if(kind>=EvWifiUp&&kind<=EvModuleDown)return 1;
  if(kind>=EvRequestOn&&kind<=EvUnconfirmed)return 2;
  if(kind>=EvSceneRun&&kind<=EvTimerSkip)return 3;
  return 0;
}
static const char* eventCategoryText(uint8_t cat){
  switch(cat){case 1:return W("Łączność","Connectivity");case 2:return W("Sterowanie","Controls");case 3:return W("Automatyka","Automation");default:return "System";}
}
static bool eventWarning(uint8_t kind){
  return kind==EvWifiDown||kind==EvModuleDown||kind==EvUnconfirmed||kind==EvSceneSkip||
    kind==EvScheduleSkip||kind==EvTimerSkip||kind==EvLoginFail;
}
static String eventTime(const HistoryEntry& e){
  char out[48];
  if(e.epoch&&validClockEpoch(e.epoch)){
    time_t epoch=e.epoch;tm local={};char date[24];
    if(localtime_r(&epoch,&local)&&strftime(date,sizeof(date),"%d.%m.%Y %H:%M:%S",&local)){
      snprintf(out,sizeof(out),"%s%s",e.quality==ClockApproximate?"~ ":"",date);return out;
    }
  }
  snprintf(out,sizeof(out),"+%lu s (%s)",(unsigned long)e.uptime,W("od startu","since boot"));return out;
}
static String eventDevice(const HistoryEntry& e){
  String result=e.subject;
  if(e.kind>=EvRequestOn&&e.kind<=EvUnconfirmed&&e.detail)result+=" [TEST]";
  if((e.kind==EvTimerOn||e.kind==EvTimerOff)&&e.detail)result+=" · "+String(e.detail)+" min";
  return result;
}
static void webHistory(){
  if(!admin())return;if(restartPending){restartPage();return;}
  String h=extraPage(W("Historia zdarzeń","Event history"));
  h.reserve(17000);
  h+=H(R"OH(<style>.log-tools{display:flex;flex-wrap:wrap;gap:12px;align-items:end}.log-tools>div{flex:1;min-width:170px}.log-scroll{overflow:auto}.log-table{width:100%;border-collapse:collapse;font-size:14px}.log-table td,.log-table th{text-align:left;padding:13px 10px;border-bottom:1px solid #263d52;vertical-align:top}.log-table td:first-child{white-space:nowrap}.log-table td{overflow-wrap:anywhere}.log-table .warn{color:#ffd88a}.log-table tr[hidden]{display:none}.log-action{padding:9px 14px;display:inline-block;border:1px solid #40526f;border-radius:9px;text-decoration:none}.log-tools form{margin:0}</style><section><div class='row'><div><strong>{{Ostatnie zdarzenia|Recent events}}</strong><p class='muted'>)OH")+String(historyStore.count)+"/"+String(HISTORY_LIMIT)+H(R"OH( · {{Najnowsze na górze|Newest first}}</p></div><div class='row'><a class='log-action' href='/history'>{{Odśwież|Refresh}}</a><a class='log-action' href='/history.csv'>{{Eksport CSV|Export CSV}}</a></div></div><div class='log-tools'><div><label>{{Kategoria|Category}}</label><select id='log-filter'><option value=''>{{Wszystkie|All}}</option>)OH");
  for(int i=0;i<4;i++)h+="<option value='"+String(i)+"'>"+eventCategoryText(i)+"</option>";
  h+=H(R"OH(</select></div><div><label>{{Szukaj|Search}}</label><input id='log-search' type='search' placeholder='{{Urządzenie lub zdarzenie|Device or event}}'></div></div><div class='log-scroll'><table class='log-table'><thead><tr><th>{{Data i czas|Date and time}}</th><th>{{Zdarzenie|Event}}</th><th>{{Urządzenie / szczegóły|Device / details}}</th><th>{{Źródło|Source}}</th></tr></thead><tbody>)OH");
  for(int i=0;i<historyStore.count;++i){
    const HistoryEntry& e=historyNewest(i);
    h+="<tr data-cat='"+String(eventCategory(e.kind))+"'><td>"+escaped(eventTime(e).c_str())+"</td><td class='"+(eventWarning(e.kind)?"warn":"")+"'>"+escaped(eventText(e.kind))+"</td><td>"+escaped(eventDevice(e).c_str())+"</td><td>"+escaped(eventSource(e.source))+"</td></tr>";
  }
  h+=H("</tbody></table></div><p id='log-empty' class='muted' hidden>{{Brak pasujących zdarzeń.|No matching events.}}</p><p class='muted'>{{Ostatnie 48 zdarzeń w pamięci RTC. Zachowywane przy zwykłym restarcie programowym, nie po odłączeniu zasilania. ~ oznacza czas orientacyjny.|The last 48 events are held in RTC memory. Retained across normal software restarts, not power loss. ~ marks approximate time.}}</p></section><section><form method='post' action='/history/clear'>")+tokenInput()+revisionInput()+H("<button class='danger' onclick='return confirm(&quot;{{Wyczyścić historię?|Clear event history?}}&quot;)'>{{Wyczyść historię|Clear history}}</button></form></section>");
  h+=R"OH(<script>const rows=[...document.querySelectorAll('.log-table tbody tr')],f=document.getElementById('log-filter'),q=document.getElementById('log-search');function filter(){let n=0;for(let r of rows){r.hidden=(f.value!==''&&r.dataset.cat!==f.value)||!r.textContent.toLowerCase().includes(q.value.toLowerCase());if(!r.hidden)n++}document.getElementById('log-empty').hidden=!!n}f.onchange=filter;q.oninput=filter;filter();</script></main></html>)OH";
  server.sendHeader("Cache-Control","no-store");server.send(200,"text/html; charset=utf-8",h);
}
// Quote every CSV cell, double quotes; guard spreadsheet formulas even for
// user-defined tile names beginning with '=', '+', '-' or '@'.
static String csvCell(const String& value){
  String result="\"";const char* start=value.c_str();while(*start==' '||*start=='\t')++start;
  if(*start=='='||*start=='+'||*start=='-'||*start=='@')result+='\'';
  for(const char* p=value.c_str();*p;++p){if(*p=='"')result+='"';result+=*p;}
  result+='"';return result;
}
static void webHistoryCsv(){
  if(!admin())return;if(restartPending){restartPage();return;}
  String csv="\xEF\xBB\xBF";csv.reserve(12000);
  csv+=language==EnglishUK?"Date and time;Event;Details;Source;Category\r\n":"Data i czas;Zdarzenie;Szczegóły;Źródło;Kategoria\r\n";
  for(int i=0;i<historyStore.count;++i){
    const auto& e=historyNewest(i);
    csv+=csvCell(eventTime(e))+";"+csvCell(String(eventText(e.kind)))+";"+csvCell(eventDevice(e))+";"+csvCell(String(eventSource(e.source)))+";"+csvCell(String(eventCategoryText(eventCategory(e.kind))))+"\r\n";
  }
  server.sendHeader("Cache-Control","no-store");server.sendHeader("Content-Disposition","attachment; filename=onehome-history.csv");
  server.send(200,"text/csv; charset=utf-8",csv);
}
static void webHistoryClear(){
  if(!postAdmin()||!revisionValid())return;
  historyStore.next=historyStore.count=0;memset(historyStore.entries,0,sizeof(historyStore.entries));
  go("/history");
}
static String timeRemaining(uint32_t seconds){
  char b[14];snprintf(b,sizeof(b),"%02lu:%02lu:%02lu",(unsigned long)(seconds/3600),(unsigned long)((seconds/60)%60),(unsigned long)(seconds%60));return b;
}
static bool timerAvailable(int i){
  int n=timerNode(i);return n>=0&&online(n)&&runtime[n].pending<0&&!restartPending&&!saving;
}
static String timerStatus(int slot){
  const DeviceTimer* t=activeTileTimer(slot);
  if(t)return String(t->on?W("Włączenie za ","On in "):W("Wyłączenie za ","Off in "))+timeRemaining(timerSeconds(*t));
  return timerAvailable(slot)?String(W("Brak aktywnego timera","No active timer")):String(W("Urządzenie niedostępne","Device unavailable"));
}
static void webTimers(){
  if(!admin())return;if(restartPending){restartPage();return;}
  String h=extraPage(W("Timery","Timers"));
  h+=H(R"OH(<style>.timer-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:12px}.timer-card{margin:0}.timer-card h2{margin:0;overflow-wrap:anywhere}.timer-state{font-size:21px;font-weight:700;color:#5eead4;font-variant-numeric:tabular-nums}.timer-card .muted{margin:4px 0}.timer-card .grid{grid-template-columns:1fr 1fr}.timer-card button{width:100%}.timer-card form{margin-top:8px}</style><p>{{Ustaw jednorazowe włączenie lub wyłączenie urządzenia. Timery działają lokalnie, bez internetu i nie wymagają poprawnego zegara. Restart centrali je anuluje. Nie są zabezpieczeniem sprzętowym.|Set a one-time on/off action. Timers run locally, without internet or a valid clock. Controller restart cancels them. They are not hardware safety controls.}}</p><div class='timer-grid'>)OH");
  int count=0;
  for(int i=0;i<MAX_TILES;++i){
    const Tile& t=config.tiles[i];if(!t.used||t.type==Blind||!t.nodeId[0])continue;++count;
    bool active=activeTileTimer(i),ready=timerAvailable(i);
    h+="<section class='timer-card' id='timer-"+String(i)+"'><h2>"+escaped(t.name)+"</h2><p class='muted'>"+escaped(t.room)+"</p><p class='timer-state' data-timer-state='"+String(i)+"'>"+escaped(timerStatus(i).c_str())+"</p><form method='post' action='/timer/start'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(i)+"'>";
    h+=H("<div class='grid'><div><label>{{Czas (min)|Time (min)}}</label><input type='number' name='minutes' min='1' max='1440' value='10' required></div><div><label>{{Po upływie czasu|When elapsed}}</label><select name='on'><option value='0'>{{Wyłącz|Turn off}}</option><option value='1'>{{Włącz|Turn on}}</option></select></div></div><button data-timer-start='")+String(i)+"'";
    if(active||!ready)h+=" disabled";
    h+=H(">{{Uruchom timer|Start timer}}</button></form><form method='post' action='/timer/cancel'>")+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(i)+"'><button class='danger' data-timer-cancel='"+String(i)+"'";
    if(!active)h+=" disabled";
    h+=H(">{{Anuluj timer|Cancel timer}}</button></form></section>");
  }
  if(!count)h+=H("<section>{{Brak przypisanych urządzeń. Dodaj światło lub gniazdko i przypisz moduł.|No assigned devices. Add a light or socket and assign a controller.}}</section>");
  h+=R"OH(</div><script>async function tick(){try{let r=await fetch('/api/timers',{cache:'no-store'});if(!r.ok)return;for(let t of await r.json()){let s=document.querySelector('[data-timer-state="'+t.slot+'"]'),a=document.querySelector('[data-timer-start="'+t.slot+'"]'),c=document.querySelector('[data-timer-cancel="'+t.slot+'"]');if(s)s.textContent=t.status;if(a)a.disabled=!t.ready||t.active;if(c)c.disabled=!t.active}}catch(e){}}tick();setInterval(tick,1000);</script></main></html>)OH";
  server.sendHeader("Cache-Control","no-store");server.send(200,"text/html; charset=utf-8",h);
}
static void webTimerStatus(){
  if(!admin())return;
  String j="[";bool first=true;
  for(int i=0;i<MAX_TILES;++i){
    const Tile& t=config.tiles[i];if(!t.used||t.type==Blind||!t.nodeId[0])continue;
    if(!first)j+=",";first=false;
    const DeviceTimer* a=activeTileTimer(i);
    j+="{\"slot\":"+String(i)+",\"active\":"+(a?"true":"false")+",\"ready\":"+(timerAvailable(i)?"true":"false")+",\"remaining\":"+String(a?timerSeconds(*a):0)+",\"status\":"+jsonString(timerStatus(i).c_str())+"}";
  }
  j+="]";server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",j);
}
static void webTimerStart(){
  if(!postAdmin()||!revisionValid())return;int i;uint32_t m=0;String on=server.arg("on");
  if(!slotArg("slot",MAX_TILES,i)||!parsePositive(server.arg("minutes").c_str(),m)||m>TIMER_MAX_MINUTES||(on!="0"&&on!="1")){
    badExtra("Nieprawidłowy timer (1–1440 minut).","Invalid timer (1–1440 minutes).");return;
  }
  if(!startDeviceTimer(i,uint16_t(m),on=="1",SrcWeb)){badExtra("Urządzenie niedostępne lub ma już aktywny timer.","Device unavailable or timer already active.",409);return;}
  publish();go("/timers");
}
static void webTimerCancel(){
  if(!postAdmin()||!revisionValid())return;int i;
  if(!slotArg("slot",MAX_TILES,i)||!cancelDeviceTimer(i,SrcWeb)){badExtra("Brak aktywnego timera.","No active timer.",409);return;}
  publish();go("/timers");
}
