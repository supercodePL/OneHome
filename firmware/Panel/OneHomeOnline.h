// Included inside namespace OneHome. The network task owns models; a single
// short-lived worker performs HTTPS, so normal heartbeats never wait on TLS.
struct OnlineInput {float lat,lon;};
struct OnlineResult {bool error;WeatherView weather;};
static OnlineInput onlineInput={};
static OnlineResult onlineResult={};
static std::atomic<bool> onlineFinished{false};
static bool jobActive=false;
static WeatherView weather={};
static uint32_t weatherAttemptAt=0;
static bool weatherAttempted=false;
static bool goodClock(){return clockQuality.load()>=ClockManual&&validClockEpoch(time(nullptr));}
static bool onlineNetworkReady(){return staConnected&&goodClock()&&wifiTrial!=TrialConnecting&&wifiScan.state!=ScanRunning;}
static const char* weatherDescription(uint8_t c,bool en){
  if(c==0)return en?"Clear sky":"Bezchmurnie";
  if(c<=2)return en?"Partly cloudy":"Czesciowe zachmurzenie";
  if(c==3)return en?"Overcast":"Pochmurno";
  if(c<=48)return en?"Fog":"Mgla";
  if(c<=57)return en?"Drizzle":"Mzawka";
  if(c<=67)return en?"Rain":"Deszcz";
  if(c<=77)return en?"Snow":"Snieg";
  if(c<=82)return en?"Rain showers":"Przelotny deszcz";
  if(c<=86)return en?"Snow showers":"Przelotny snieg";
  return en?"Thunderstorm":"Burza";
}
static void setupHttps(HTTPClient& http,WiFiClientSecure& client){
  client.setCACert(ONEHOME_ROOT_CAS);
  http.setConnectTimeout(7000);http.setTimeout(10000);http.useHTTP10(true);
}
// Bounded small HTTPS response, avoiding redirects and unbounded getString().
static int getText(const String& url,char* out,size_t capacity,size_t& received){
  received=0;WiFiClientSecure client;HTTPClient http;setupHttps(http,client);
  if(!http.begin(client,url))return -1;
  int code=http.GET();
  if(code!=200){http.end();return code;}
  int length=http.getSize();
  if(length==0||length>int(capacity-1)){http.end();return -1;}
  auto* stream=http.getStreamPtr();if(!stream){http.end();return -1;}
  uint32_t begin=millis(),last=begin;bool ok=true;
  while(length<0||received<size_t(length)){
    int avail=stream->available();
    if(avail>0){
      size_t n=size_t(avail);if(length>=0&&n>size_t(length)-received)n=size_t(length)-received;
      if(n>capacity-1-received){ok=false;break;}
      int r=stream->read(reinterpret_cast<uint8_t*>(out)+received,n);
      if(r>0){received+=size_t(r);last=millis();}
    }else if(!http.connected())break;
    if(uint32_t(millis()-last)>12000||uint32_t(millis()-begin)>30000){ok=false;break;}
    delay(2);
  }
  http.end();out[received]=0;
  return ok&&received&&((length<0)||received==size_t(length))?200:-1;
}
static const char* field(const char* object,const char* end,const char* name){
  char key[64];snprintf(key,sizeof(key),"\"%s\"",name);
  const char* p=strstr(object,key);if(!p||p>=end)return nullptr;p+=strlen(key);
  while(p<end&&isspace(uint8_t(*p)))++p;
  if(p>=end||*p++!=':')return nullptr;
  while(p<end&&isspace(uint8_t(*p)))++p;
  return p<end?p:nullptr;
}
static bool number(const char*& p,const char* end,float& f){
  if(!p||p>=end)return false;char* next=nullptr;f=strtof(p,&next);
  if(next==p||next>end||!isfinite(f)||f<-150||f>150)return false;p=next;
  while(p<end&&isspace(uint8_t(*p)))++p;
  return p==end||*p==','||*p==']'||*p=='}';
}
static bool pairValues(const char* p,const char* end,float (&out)[2]){
  if(!p||*p++!='[')return false;
  if(!number(p,end,out[0])||p>=end||*p++!=','||!number(p,end,out[1]))return false;
  return p<end&&*p==']';
}
static bool validWeatherCode(float f){return f>=0&&f<=99&&int(f)==f;}
static bool parseWeather(const char* text,WeatherView& w){
  const char* b=field(text,text+strlen(text),"current");if(!b||*b!='{')return false;
  const char* e=strchr(b,'}');if(!e)return false;
  const char* p=field(b,e,"temperature_2m");float temp,code;
  if(!number(p,e,temp))return false;p=field(b,e,"weather_code");
  if(!number(p,e,code)||!validWeatherCode(code))return false;
  b=field(text,text+strlen(text),"daily");if(!b||*b!='{')return false;e=strchr(b,'}');if(!e)return false;
  float lo[2],hi[2],codes[2];
  if(!pairValues(field(b,e,"temperature_2m_min"),e,lo)||!pairValues(field(b,e,"temperature_2m_max"),e,hi)||
     !pairValues(field(b,e,"weather_code"),e,codes))return false;
  w.temp10=int16_t(lroundf(temp*10));w.code=uint8_t(code);
  for(int i=0;i<2;++i){if(lo[i]>hi[i]||!validWeatherCode(codes[i]))return false;w.lo10[i]=int16_t(lroundf(lo[i]*10));w.hi10[i]=int16_t(lroundf(hi[i]*10));w.dayCode[i]=uint8_t(codes[i]);}
  return true;
}
static void fetchWeather(OnlineResult& result){
  char url[420];
  snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=Europe%%2FWarsaw&forecast_days=2",double(onlineInput.lat),double(onlineInput.lon));
  char* body=new(std::nothrow) char[8192];if(!body){result.error=true;return;}
  size_t n=0;if(getText(url,body,8192,n)!=200||!parseWeather(body,result.weather))result.error=true;
  delete[] body;
}
static void onlineWorker(void*){
  fetchWeather(onlineResult);
  onlineFinished.store(true);vTaskDelete(nullptr);
}
static bool startOnline(){
  if(jobActive)return false;
  onlineInput={extras.lat,extras.lon};
  onlineResult={};onlineFinished.store(false);jobActive=true;
  if(xTaskCreate(onlineWorker,"OH-weather",16384,nullptr,1,nullptr)!=pdPASS){jobActive=false;return false;}
  return true;
}
static void onlineTick(){
  if(jobActive&&onlineFinished.load()){
    jobActive=false;const OnlineResult& r=onlineResult;
    if(r.error){weather.state=weather.hasData?WeatherStale:WeatherError;}
    else {weather=r.weather;copyText(weather.city,sizeof(weather.city),extras.city);weather.fetched=millis();weather.hasData=true;weather.state=WeatherFresh;}
  }
  if(!extras.weatherEnabled){weather.state=WeatherOff;return;}
  if(!weather.city[0])copyText(weather.city,sizeof(weather.city),extras.city);
  if(weather.hasData&&(!staConnected||uint32_t(millis()-weather.fetched)>90UL*60000))weather.state=WeatherStale;
  if(!weather.hasData&&weather.state==WeatherOff)weather.state=WeatherWaiting;
  uint32_t now=millis(),interval=weather.state==WeatherFresh?30UL*60000:5UL*60000;
  if(!jobActive&&!saving&&!restartPending&&onlineNetworkReady()&&(!weatherAttempted||uint32_t(now-weatherAttemptAt)>=interval)){
    weatherAttempted=true;weatherAttemptAt=now;
    if(!startOnline())weather.state=weather.hasData?WeatherStale:WeatherError;
  }
}
static void copyOnlineView(Snapshot& s){
  s.weather=weather;
  if(!s.weather.city[0])copyText(s.weather.city,sizeof(s.weather.city),extras.city);
  if(!extras.weatherEnabled)s.weather.state=WeatherOff;
  else if(s.weather.state==WeatherOff)s.weather.state=WeatherWaiting;
  for(int i=0;i<SCENE_COUNT;++i){s.scenes[i].id=extras.scenes[i].id;s.scenes[i].icon=extras.scenes[i].icon;s.scenes[i].ready=sceneReady(i);copyText(s.scenes[i].name,sizeof(s.scenes[i].name),extras.scenes[i].name);}
}
