// Included after the existing HTML/auth helpers, before webHome().
static void go(const char* url){server.sendHeader("Location",url,true);server.send(303,"text/plain","");}
static void badExtra(const char* pl,const char* en,int code=400){server.send(code,"text/plain; charset=utf-8",W(pl,en));}
static bool parsePositive(const char* s,uint32_t& result){
  if(!*s)return false;result=0;
  while(*s){if(*s<'0'||*s>'9'||result>429496729u||(result==429496729u&&*s>'5'))return false;result=result*10u+unsigned(*s++-'0');}
  return result>0;
}
static bool slotArg(const String& key,int limit,int& slot){
  String v=server.arg(key);if(!v.length()||v.length()>2)return false;
  slot=0;for(unsigned i=0;i<v.length();i++){if(v[i]<'0'||v[i]>'9')return false;slot=slot*10+v[i]-'0';}
  return slot>=0&&slot<limit;
}
static String extraPage(const char* title){
  String h=H(R"OH(<!doctype html><html lang="{{pl|en-GB}}"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>OneHome</title><style>*{box-sizing:border-box}body{margin:0;background:#081422;color:#eaf1fa;font:15px system-ui,Arial,sans-serif}main{max-width:920px;margin:auto;padding:20px}a{color:#8fbeff}section,details{background:#132438;border:1px solid #263d52;border-radius:14px;padding:16px;margin:12px 0}summary{cursor:pointer;font-weight:700}h1{font-size:28px}h2{font-size:20px}.row{display:flex;flex-wrap:wrap;gap:12px;align-items:center;justify-content:space-between}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:10px}label{display:block;margin:10px 0 4px}input:not([type=checkbox]),select{width:100%;padding:10px;border-radius:9px;background:#101b2c;color:#fff;border:1px solid #40526f;font:inherit}button{border:0;border-radius:9px;padding:10px 15px;background:#2365c9;color:white;font:inherit;font-weight:650;margin-top:8px;cursor:pointer}button:disabled{opacity:.45;cursor:default}.danger{background:#873a44}.muted{color:#a7b6cc}.checks{display:flex;gap:14px;flex-wrap:wrap}.checks label{margin:0}.tag{color:#5eead4}p{line-height:1.55}.notice{color:#ffd88a}</style><main><p><a href="/">← OneHome</a> · by Supercode Polska</p><h1>)OH");
  h+=title;h+="</h1>";return h;
}
static const char* sceneIcon(uint8_t icon){switch(icon){case 1:return W("Powiadomienie","Notification");case 2:return W("Dom","Home");case 3:return W("Zasilanie","Power");default:return W("Scena","Scene");}}
static void sceneForm(String& h,int slot){
  const Scene& s=extras.scenes[slot];
  h+="<details";if(!s.id)h+=" open";h+="><summary>"+(s.id?escaped(s.name):String(W("Dodaj scenę","Add scene")))+"</summary>";
  h+="<form method='post' action='/scene/save'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(slot)+"'>";
  h+=H("<div class='grid'><div><label>{{Nazwa|Name}}</label><input name='name' maxlength='24' required value='")+escaped(s.name)+"'></div>";
  h+=H("<div><label>{{Ikona|Icon}}</label><select name='icon'>");
  for(int i=0;i<4;i++){h+="<option value='"+String(i)+"'";if(s.icon==i)h+=" selected";h+=">"+String(sceneIcon(i))+"</option>";}
  h+="</select></div></div><div class='grid'>";
  for(int i=0;i<MAX_TILES;i++){
    const Tile& t=config.tiles[i];if(!t.used||t.type==Blind||!t.nodeId[0])continue;
    int action=0;for(int a=0;a<s.count;a++)if(!strcmp(s.action[a].node,t.nodeId))action=s.action[a].on?2:1;
    h+="<div><label>"+escaped(t.name)+" · "+escaped(t.room)+"</label><select name='a"+String(i)+"'>";
    for(int a=0;a<3;a++){h+="<option value='"+String(a)+"'";if(action==a)h+=" selected";h+=">"+String(a==0?W("Bez zmian","Keep"):a==1?W("Wyłącz","Off"):W("Włącz","On"))+"</option>";}h+="</select></div>";
  }
  h+=H("</div><button>{{Zapisz scenę|Save scene}}</button></form>");
  if(s.id){
    h+="<div class='row'><form method='post' action='/scene/run'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(slot)+H("'><button");
    if(!sceneReady(slot))h+=" disabled";
    h+=H(">{{Uruchom scenę|Run scene}}</button></form>");
    h+="<form method='post' action='/scene/remove'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(slot)+H("'><button class='danger' onclick='return confirm(&quot;{{Usunąć scenę?|Remove scene?}}&quot;)'>{{Usuń|Remove}}</button></form></div>");
  }
  h+="</details>";
}
static void targetOptions(String& h,const Schedule& s){
  h+=H("<option value=''>{{Wybierz cel|Choose target}}</option>");
  for(const Tile& t:config.tiles)if(t.used&&t.type!=Blind&&t.nodeId[0]){
    h+="<option value='n:"+escaped(t.nodeId)+"'";if(!s.sceneId&&!strcmp(t.nodeId,s.node))h+=" selected";
    h+=">"+escaped(t.name)+" · "+escaped(t.room)+"</option>";
  }
  for(const Scene& scene:extras.scenes)if(scene.id){
    h+="<option value='s:"+String(scene.id)+"'";if(scene.id==s.sceneId)h+=" selected";
    h+=">"+String(W("Scena: ","Scene: "))+escaped(scene.name)+"</option>";
  }
}
static void scheduleForm(String& h,int slot){
  const Schedule& s=extras.schedules[slot];char hm[6];snprintf(hm,sizeof(hm),"%02u:%02u",s.id?s.minute/60:7,s.id?s.minute%60:0);
  h+="<details";if(!s.id)h+=" open";h+="><summary>";
  h+=s.id?(String(hm)+(s.enabled?W(" · Aktywny"," · Enabled"):W(" · Wyłączony"," · Disabled"))):String(W("Dodaj harmonogram","Add schedule"));h+="</summary>";
  h+="<form method='post' action='/schedule/save'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(slot)+"'>";
  h+=H("<div class='grid'><div><label>{{Godzina|Time}}</label><input type='time' name='time' required value='")+String(hm)+"'></div>";
  h+=H("<div><label>{{Urządzenie lub scena|Device or scene}}</label><select name='target' required>");targetOptions(h,s);
  h+=H("</select></div><div><label>{{Dla urządzenia|For a device}}</label><select name='on'><option value='1'");
  if(!s.id||s.on)h+=" selected";h+=H(">{{Włącz|Turn on}}</option><option value='0'");if(s.id&&!s.on)h+=" selected";h+=H(">{{Wyłącz|Turn off}}</option></select></div></div>");
  const char* daysPL[]={"Nd","Pn","Wt","Śr","Cz","Pt","So"};const char* daysEN[]={"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  h+=H("<label>{{Dni tygodnia|Days of week}}</label><div class='checks'>");
  for(int d=1;d<=7;d++){int k=d%7;h+="<label><input type='checkbox' name='d"+String(k)+"' value='1'";if(!s.id||(s.days&(1<<k)))h+=" checked";h+="> "+String(language==EnglishUK?daysEN[k]:daysPL[k])+"</label>";}
  h+=H("</div><label><input name='enabled' value='1' type='checkbox'");if(!s.id||s.enabled)h+=" checked";
  h+=H("> {{Harmonogram aktywny|Schedule enabled}}</label><button>{{Zapisz harmonogram|Save schedule}}</button></form>");
  if(s.id)h+="<form method='post' action='/schedule/remove'>"+tokenInput()+revisionInput()+"<input type='hidden' name='slot' value='"+String(slot)+H("'><button class='danger' onclick='return confirm(&quot;{{Usunąć harmonogram?|Remove schedule?}}&quot;)'>{{Usuń|Remove}}</button></form>");
  h+="</details>";
}
static void webAutomation(){
  if(!admin())return;if(restartPending){restartPage();return;}
  String h=extraPage(W("Sceny i harmonogramy","Scenes and schedules"));h.reserve(24000);
  h+=H("<section><p>{{Sceny wysyłają polecenia do wybranych kanałów. Jeśli któryś jest offline lub oczekuje na potwierdzenie, scena nie jest uruchamiana.|Scenes command selected channels. If any is offline or awaiting confirmation, the scene is not started.}}</p><p>{{Harmonogramy wymagają pewnego zegara. Pomijają zdarzenia podczas restartu, utraty łączności z urządzeniem lub skoku czasu; nie wykonują zaległych poleceń.|Schedules require a valid clock. Events during restart, device outages or clock jumps are skipped; no catch-up commands.}}</p><p class='muted'>")+String(clockStatusText())+"</p></section>";
  h+=H("<h2>{{Sceny|Scenes}}</h2>");int freeSlot=-1;
  for(int i=0;i<SCENE_COUNT;i++)if(extras.scenes[i].id)sceneForm(h,i);else if(freeSlot<0)freeSlot=i;
  if(freeSlot>=0)sceneForm(h,freeSlot);else h+=H("<p>{{Osiągnięto limit 6 scen.|Limit of 6 scenes reached.}}</p>");
  h+=H("<h2>{{Harmonogramy|Schedules}}</h2>");freeSlot=-1;
  for(int i=0;i<SCHEDULE_COUNT;i++)if(extras.schedules[i].id)scheduleForm(h,i);else if(freeSlot<0)freeSlot=i;
  if(freeSlot>=0)scheduleForm(h,freeSlot);else h+=H("<p>{{Osiągnięto limit 12 harmonogramów.|Limit of 12 schedules reached.}}</p>");
  h+="</main></html>";server.sendHeader("Cache-Control","no-store");server.send(200,"text/html; charset=utf-8",h);
}
static void commitExtra(const ExtraConfig& next){
  if(!saveExtras(next)){badExtra("Nie udało się zapisać ustawień.","Settings could not be saved.",500);return;}
  scheduleRestart();publish();restartPage();
}
static void webSceneSave(){
  if(!postAdmin()||!revisionValid())return;
  int i,icon;String name=server.arg("name");name.trim();
  if(!slotArg("slot",SCENE_COUNT,i)||!slotArg("icon",4,icon)||!validText(name,24)){badExtra("Nieprawidłowa scena.","Invalid scene.");return;}
  ExtraConfig next=extras;Scene s={};s.id=next.scenes[i].id;
  if(!s.id){if(next.nextId==UINT32_MAX){badExtra("Limit identyfikatorów.","ID limit.");return;}s.id=next.nextId++;}
  copyText(s.name,sizeof(s.name),name.c_str());s.icon=uint8_t(icon);
  for(int k=0;k<MAX_TILES;k++){
    String key=String("a")+String(k);if(!server.hasArg(key))continue;
    String action=server.arg(key);if(action=="0")continue;
    const Tile& t=config.tiles[k];
    if((action!="1"&&action!="2")||!t.used||t.type==Blind||!t.nodeId[0]||!validId(t.nodeId)||s.count>=SCENE_ACTIONS){badExtra("Nieprawidłowe działanie sceny.","Invalid scene action.");return;}
    copyText(s.action[s.count].node,24,t.nodeId);s.action[s.count++].on=action=="2";
  }
  if(!s.count){badExtra("Wybierz co najmniej jedno działanie.","Select at least one action.");return;}
  next.scenes[i]=s;commitExtra(next);
}
static void webSceneRemove(){
  if(!postAdmin()||!revisionValid())return;int i;
  if(!slotArg("slot",SCENE_COUNT,i)||!extras.scenes[i].id){badExtra("Nieznana scena.","Unknown scene.");return;}
  for(const Schedule& s:extras.schedules)if(s.id&&s.sceneId==extras.scenes[i].id){badExtra("Najpierw usuń lub zmień harmonogramy tej sceny.","Remove or change this scene's schedules first.",409);return;}
  ExtraConfig next=extras;next.scenes[i]={};commitExtra(next);
}
static void webSceneRun(){
  if(!postAdmin()||!revisionValid())return;int i;
  if(!slotArg("slot",SCENE_COUNT,i)||!runScene(i,SrcWeb)){badExtra("Scena niedostępna. Sprawdź kanały.","Scene unavailable. Check channels.",409);return;}
  publish();go("/automation");
}
static void webScheduleSave(){
  if(!postAdmin()||!revisionValid())return;
  int i;String hm=server.arg("time"),target=server.arg("target"),on=server.arg("on");
  if(!slotArg("slot",SCHEDULE_COUNT,i)||hm.length()!=5||hm[2]!=':'||!numberAt(hm.c_str(),2)||!numberAt(hm.c_str()+3,2)||(on!="0"&&on!="1")){
    badExtra("Nieprawidłowy harmonogram.","Invalid schedule.");return;}
  int hour=atoi(hm.c_str()),minute=atoi(hm.c_str()+3);
  if(hour>23||minute>59){badExtra("Nieprawidłowa godzina.","Invalid time.");return;}
  ExtraConfig next=extras;Schedule s={};if(next.nextId==UINT32_MAX){badExtra("Limit identyfikatorów.","ID limit.");return;}
  s.id=next.nextId++;s.minute=hour*60+minute;s.enabled=server.arg("enabled")=="1";s.on=on=="1";
  for(int d=0;d<7;d++)if(server.arg(String("d")+String(d))=="1")s.days|=1u<<d;
  bool valid=false;
  if(target.length()>2&&target[1]==':'){
    if(target[0]=='s'){uint32_t id;int slot;if(parsePositive(target.c_str()+2,id)&&sceneById(id,slot)){s.sceneId=id;valid=true;}}
    else if(target[0]=='n'&&validId(target.substring(2))&&nodeIsAssigned(target.c_str()+2)){copyText(s.node,24,target.c_str()+2);valid=true;}
  }
  if(!s.days||!valid){badExtra("Wybierz dni i prawidłowy cel.","Select days and a valid target.");return;}
  next.schedules[i]=s;commitExtra(next);
}
static void webScheduleRemove(){
  if(!postAdmin()||!revisionValid())return;int i;
  if(!slotArg("slot",SCHEDULE_COUNT,i)||!extras.schedules[i].id){badExtra("Nieznany harmonogram.","Unknown schedule.");return;}
  ExtraConfig next=extras;next.schedules[i]={};commitExtra(next);
}
static bool coord(const String& s,float& value){char* end=nullptr;value=strtof(s.c_str(),&end);return s.length()&&end!=s.c_str()&&!*end&&isfinite(value);}
static void webWeatherSave(){
  if(!postAdmin()||!revisionValid())return;
  ExtraConfig next=extras;String city=server.arg("city");city.trim();
  if(!validText(city,32)||!coord(server.arg("lat"),next.lat)||!coord(server.arg("lon"),next.lon)||!validPlace(next.lat,next.lon)){
    badExtra("Podaj miejscowość i prawidłowe współrzędne.","Enter a city and valid coordinates.");return;}
  copyText(next.city,sizeof(next.city),city.c_str());next.weatherEnabled=server.arg("enabled")=="1";commitExtra(next);
}
static String jsonString(const char* t){
  String s="\"";for(;*t;++t){if(*t=='"'||*t=='\\')s+='\\';if(uint8_t(*t)>=32)s+=*t;else s+=' ';}s+='"';return s;
}
static String weatherSummary(const WeatherView& w,bool en){
  if(w.state==WeatherOff)return en?"Weather disabled":"Pogoda wyłączona";
  if(!w.hasData)return w.state==WeatherError?(en?"Weather unavailable":"Pogoda niedostępna"):(en?"Waiting for internet and clock":"Oczekiwanie na internet i zegar");
  char b[180];snprintf(b,sizeof(b),"%s %.1f C · %s · %s %.0f/%.0f C · %s %.0f/%.0f C%s",w.city,double(w.temp10)/10,weatherDescription(w.code,en),en?"Today":"Dziś",double(w.lo10[0])/10,double(w.hi10[0])/10,en?"Tomorrow":"Jutro",double(w.lo10[1])/10,double(w.hi10[1])/10,w.state==WeatherStale?(en?" (old data)":" (dane nieaktualne)"):"");
  return b;
}
static void webOnlineStatus(){
  if(!admin())return;
  String j="{\"weather\":"+jsonString(weatherSummary(weather,language==EnglishUK).c_str())+"}";
  server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",j);
}
static void webOnlinePage(){
  if(!admin())return;if(restartPending){restartPage();return;}
  String h=extraPage(W("Pogoda","Weather"));
  h+=H("<section><h2>{{Pogoda|Weather}}</h2><p id='weather-live'>")+escaped(weatherSummary(weather,language==EnglishUK).c_str())+H("</p><form method='post' action='/weather/save'>")+tokenInput()+revisionInput();
  h+=H("<label>{{Miejscowość|City}}</label><select id='preset'><option value=''>{{Wybierz lub wpisz własną|Choose or enter your own}}</option><option value='Warszawa|52.2297|21.0122'>Warszawa</option><option value='Kraków|50.0647|19.9450'>Kraków</option><option value='Gdańsk|54.3520|18.6466'>Gdańsk</option><option value='Wrocław|51.1079|17.0385'>Wrocław</option><option value='Poznań|52.4064|16.9252'>Poznań</option><option value='Łódź|51.7592|19.4560'>Łódź</option></select><input name='city' id='city' maxlength='32' required value='")+escaped(extras.city)+"'>";
  char lat[20],lon[20];snprintf(lat,sizeof(lat),"%.4f",double(extras.lat));snprintf(lon,sizeof(lon),"%.4f",double(extras.lon));
  h+=H("<div class='grid'><div><label>{{Szerokość geograficzna|Latitude}}</label><input id='lat' name='lat' type='number' min='-90' max='90' step='any' required value='")+String(lat)+H("'></div><div><label>{{Długość geograficzna|Longitude}}</label><input id='lon' name='lon' type='number' min='-180' max='180' step='any' required value='")+String(lon)+"'></div></div>";
  h+=H("<label><input type='checkbox' name='enabled' value='1'");if(extras.weatherEnabled)h+=" checked";h+=H("> {{Wyświetl pogodę na centrali|Show weather on controller}}</label><button>{{Zapisz|Save}}</button></form><p class='muted'>{{Odświeżanie co 30 minut. Wymaga dostępu do internetu.|Refresh every 30 minutes. Internet required.}}</p></section>");
  h+=H("<details><summary>{{Źródło i licencja danych|Data source and licence}}</summary><p>{{Dane pogodowe: |Weather data: }}<a href='https://open-meteo.com/'>Open-Meteo</a> · <a href='https://creativecommons.org/licenses/by/4.0/'>CC BY 4.0</a>. {{Dane zostały przetworzone na lokalny opis, temperatury i prognozę. Bezpłatne API służy wyłącznie do użytku niekomercyjnego.|Data have been adapted into localised descriptions, temperatures and forecasts. Free API for non-commercial use only.}}</p></details>");
  h+=R"OH(<script>document.getElementById('preset').onchange=e=>{if(!e.target.value)return;let [c,a,b]=e.target.value.split('|');document.getElementById('city').value=c;document.getElementById('lat').value=a;document.getElementById('lon').value=b};async function tick(){try{let r=await fetch('/api/online',{cache:'no-store'});if(!r.ok)return;let d=await r.json();document.getElementById('weather-live').textContent=d.weather}catch(e){}}tick();setInterval(tick,1000);</script></main></html>)OH";
  server.sendHeader("Cache-Control","no-store");server.send(200,"text/html; charset=utf-8",h);
}
