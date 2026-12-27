# Instalacja OneHome 0.6.1

Przed zmianami zrób kopię działających szkiców i zanotuj ustawienia Arduino IDE. Ten pakiet publiczny ma lokalne hasła i parametry UART, dlatego nie jest aktualizacją typu „podmień pliki” dla istniejącej instalacji.

## 1. Konfiguracja prywatna

Otwórz terminal w katalogu repozytorium. Na Windows:

```powershell
py -3 tools/configure.py
```

Na Linux / macOS:

```sh
python3 tools/configure.py
```

Skrypt tworzy po jednym pliku `OneHomeLocalConfig.h` w każdym z trzech katalogów firmware. Zapamiętaj wygenerowane hasło Wi-Fi i administratora. Nie publikuj ich ani plików konfiguracji. Generator nie nadpisuje istniejących plików.

Domyślny UART jest skonfigurowany jak w archiwalnym mostku 0.4.1: 9600 baud, XIAO RX GPIO44 (D7), TX GPIO43 (D6). Jeżeli instalacja używa innych sprawdzonych parametrów, podaj je przed generowaniem (numery GPIO, nie numery D):

```powershell
py -3 tools/configure.py --help
```

Można również skopiować szablony `OneHomeLocalConfig.example.h` i zmienić nazwy kopii na `OneHomeLocalConfig.h`. Hasła AP (8–63 znaków), klucz modułu (24–63 znaki) muszą być identyczne w Panelu i XIAO; hasło admina (12–63 znaki) znajduje się wyłącznie w Panelu. Wybierz trudne do odgadnięcia wartości. Nie używaj starych publicznie udostępnionych haseł. Parametry UART muszą pasować do obu płytek i okablowania.

## 2. Centrala LCD — ESP32-S3-Touch-LCD-7

1. Zainstaluj Arduino IDE oraz pakiet płytek ESP32 według [dokumentacji Waveshare](https://docs.waveshare.com/ESP32-S3-Touch-LCD-7/Arduino/Arduino-LVGL-Demo).
2. Z [oficjalnego repozytorium producenta](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-7) pobierz pakiet przykładów wraz z odpowiednimi bibliotekami, zgodnie z instrukcją właściwą dla rewizji płytki. Przykład Arduino LVGL 8 może znajdować się w `examples/Arduino/examples/09_lvgl_v8_demo/`. Rozpakuj archiwa bibliotek; użyj zgodnej wersji LVGL 8.4.x.
3. Najpierw skompiluj, wgraj i sprawdź oryginalny przykład (dotyk, ekran i PSRAM). Kod OneHome korzysta z jego inicjalizacji. Zachowaj działające ustawienia wyświetlacza i płyty: nie zmieniaj w ciemno timingów RGB, rozmiaru flash, partycji ani sterownika. PSRAM ma być włączona. W aktualizacji istniejącej instalacji nie włączaj kasowania flash.
4. Do katalogu działającego szkicu skopiuj jedenaście właściwych nagłówków OneHome z `firmware/Panel/` oraz wygenerowany prywatny `OneHomeLocalConfig.h`. Nie kopiuj pliku przykładowego zamiast lokalnego.
5. W pliku `.ino` dopisz po nagłówkach:

```cpp
#include "OneHomePanel.h"
```

6. W istniejącej sekcji chronionej blokadą LVGL zastąp wywołanie `lv_demo_widgets();` przez:

```cpp
OneHome::start(board);
```

Jeżeli w zgodnej wersji przykładu nie ma wskaźnika `board` używanego przez adapter, użyj `OneHome::start();`. Zachowaj inicjalizację LCD, dotyku i LVGL oraz dotychczasowe wywołania lock/unlock. Nie zastępuj całego pliku .ino tym fragmentem. Nie uruchamiaj równolegle oryginalnego demo LVGL.

7. Wgraj szkic przez port USB właściwy dla płytki. Po resecie powinien pojawić się ekran startowy OneHome i pulpit.

## 3. Mostek i sterownik przekaźników

- Otwórz `firmware/OneHome_XIAO/OneHome_XIAO.ino` w Arduino IDE. Wybierz płytkę XIAO ESP32S3, włącz USB CDC On Boot i wybierz port XIAO. Wgraj kod.
- Otwórz `firmware/OneHome_UNO/OneHome_UNO.ino`. Wybierz Arduino Uno (R3 / ATmega328P), wybierz port UNO i wgraj kod.
- Nagłówki UART i lokalnej konfiguracji muszą pozostać obok swoich szkiców. Programuj oddzielnie, przy odłączonym UART i module przekaźników. Po wyłączeniu zasilania wykonaj połączenia opisane w [SPRZET.md](SPRZET.md).

Monitory szeregowe: 115200 baud. Prędkość UART między płytkami jest oddzielna. Domyślna konfiguracja nie jest gwarancją zgodności z okablowaniem wcześniej ręcznie modyfikowanej instalacji.

## 4. Pierwsze uruchomienie

1. Połącz komputer lub telefon z siecią OneHome-Setup używając wygenerowanego hasła. Otwórz http://192.168.4.1/ w przeglądarce.
2. Zaloguj się jako **admin** z wygenerowanym hasłem. W ustawieniach możesz podłączyć centralę do odizolowanej sieci domowej. Po zapisie centrala uruchomi się ponownie.
3. W WWW dodaj kafelek i przypisz do wykrytego identyfikatora kanału R1–R8. Testuj przełączenie bez obciążeń, sprawdź stan online oraz reakcję na utratę komunikacji.
4. Sprawdź datę, godzinę, język, sceny, harmonogramy i timery. Przy wyłączonym internecie sieciowa pogoda nie działa.

## 5. Migracja istniejącej instalacji

Generator tworzy nowe dane AP oraz klucz węzła: centralę i wszystkie mostki trzeba zaktualizować zgodnie. Zapisany administrator i konfiguracja sieci w NVS nie są automatycznie nadpisywane przez generator. Zmień dotychczasowe hasło admina w ustawieniach; hasła sieci i klucze z poprzednich prototypów uznaj za nieprywatne. Nie kasuj pamięci flash, jeżeli chcesz zachować obecną konfigurację. Migrację przeprowadzaj po wykonaniu kopii i przy odłączonych obciążeniach. Nie publikuj zrzutów NVS, plików konfiguracji, binariów ani logów z sekretami.

Zobacz [SECURITY.md](../SECURITY.md) oraz [FUNKCJE.md](FUNKCJE.md).
