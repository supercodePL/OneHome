#pragma once
static constexpr int SCENE_COUNT=6, SCHEDULE_COUNT=12, SCENE_ACTIONS=12;
static constexpr const char* ONEHOME_VERSION="0.6.1";
struct SceneAction {char node[24];uint8_t on;};
struct Scene {uint32_t id;char name[25];uint8_t icon,count;SceneAction action[SCENE_ACTIONS];};
struct Schedule {uint32_t id,sceneId;char node[24];uint16_t minute;uint8_t days,on,enabled;};
struct ExtraConfig {
  uint32_t magic,nextId;
  Scene scenes[SCENE_COUNT];Schedule schedules[SCHEDULE_COUNT];
  char city[33];float lat,lon;uint8_t weatherEnabled;
};
enum WeatherState:uint8_t {WeatherOff,WeatherWaiting,WeatherFresh,WeatherStale,WeatherError};
struct WeatherView {uint8_t state;bool hasData;char city[33];int16_t temp10,lo10[2],hi10[2];uint8_t code,dayCode[2];uint32_t fetched;};
struct SceneView {uint32_t id;char name[25];uint8_t icon;bool ready;};
