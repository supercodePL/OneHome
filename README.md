<p align="center">
  <img src="assets/OneHome-logo.png" alt="OneHome by Supercode Polska" width="360">
</p>

<h1 align="center">OneHome</h1>
<p align="center">Lokalna automatyka domowa na ESP32-S3 · by Supercode Polska</p>

**0.6.1 — pierwsza publiczna beta** · [English](README.en.md)

OneHome to eksperymentalny, otwartoźródłowy system automatyki domowej. Pozwala zarządzać oświetleniem i gniazdkami z dotykowego panelu 7" oraz konfigurować instalację z przeglądarki. Centrala działa lokalnie i nie wymaga konta w chmurze. Internet jest potrzebny do usług takich jak pogoda i automatyczna synchronizacja godziny.

## Funkcje

- Dotykowy pulpit z konfigurowalnymi kafelkami świateł, gniazdek i reprezentacją rolet.
- Panel administracyjny WWW: konfiguracja kafelków, przypisywanie modułów i ustawienia.
- Sterowanie ośmioma kanałami przekaźników przez XIAO ESP32S3 i Arduino UNO R3.
- Tryb własnego punktu dostępowego oraz połączenie z domową siecią Wi-Fi, ze skanowaniem sieci.
- Do 12 kafelków i 12 identyfikatorów kanałów w konfiguracji.
- Do 6 scen oraz 12 harmonogramów.
- Jednorazowe timery (1–1440 min z WWW) i ostatnie 48 zdarzeń w historii WWW, z eksportem CSV.
- Zegar, data, synchronizacja sieciowa, ręczne ustawianie i wygaszacz z godziną i datą.
- Pogoda, opcjonalnie, przy dostępie do internetu.
- Interfejs po polsku i angielsku (UK).

## Architektura

```mermaid
flowchart LR
    WWW["Przeglądarka / WWW"] <-->|"Wi-Fi / HTTP"| HUB["ESP32-S3-Touch-LCD-7<br/>OneHome"]
    HUB <-->|"Wi-Fi / HTTP"| XIAO["XIAO ESP32S3"]
    XIAO <-->|"UART · CRC8"| UNO["Arduino UNO R3"]
    UNO --> RELAYS["8 wyjść przekaźnikowych"]
```

## Wymagania

- Waveshare **ESP32-S3-Touch-LCD-7**, Arduino IDE i właściwe biblioteki producenta.
- **LVGL 8.4.x**, nie LVGL 9.
- Seeed Studio **XIAO ESP32S3** i **Arduino UNO R3** (ATmega328P).
- Moduł 8 przekaźników z wejściami zgodnymi z UNO, aktywnymi stanem niskim.
- Odpowiednie zasilanie 5 V oraz konwerter poziomów logicznych 3,3 V / 5 V do UART.
- Python 3 (opcjonalny, do wygenerowania lokalnej konfiguracji).

## Instalacja

1. Pobierz repozytorium lub archiwum kodu z Releases.
2. Przeczytaj [instrukcję instalacji](docs/INSTALACJA.md) i [opis sprzętu](docs/SPRZET.md).
3. Wygeneruj lokalne hasła i konfigurację poleceniem `python tools/configure.py` lub uzupełnij szablony ręcznie.
4. Pobierz oficjalny przykład Arduino dla panelu Waveshare. Dodaj do **działającego** szkicu nagłówki z `firmware/Panel` zgodnie z instrukcją.
5. Wgraj osobno szkice XIAO i UNO. Połącz płytki zgodnie z dokumentacją i sprawdź komunikację bez obciążenia.
6. Po uruchomieniu połącz się z siecią `OneHome-Setup`, wejdź na `http://192.168.4.1/` i zaloguj się jako `admin` hasłem instalacji.

**Ważne:** kod centrali jest rozszerzeniem oficjalnego przykładu Waveshare, a nie samodzielnym szkicem Arduino. Pliki producenta należy pobrać oddzielnie. Grafiki LCD są już osadzone w nagłówkach — nie wymagają karty SD.

## Zawartość repozytorium

| Katalog / plik | Zawartość |
| --- | --- |
| `firmware/Panel/` | Kod interfejsu dotykowego, WWW, konfiguracji i automatyzacji |
| `firmware/OneHome_XIAO/` | Most Wi-Fi – UART |
| `firmware/OneHome_UNO/` | Sterownik ośmiu wyjść przekaźników |
| `assets/` | Logo i ikony projektu |
| `docs/` | Instalacja, połączenia i ograniczenia funkcji |
| `tools/configure.py` | Generator prywatnej konfiguracji instalacji |
| [CHANGELOG.md](CHANGELOG.md) | Historia pierwszego publicznego wydania |
| [SECURITY.md](SECURITY.md) | Zasady bezpieczeństwa i zgłaszania podatności |

## Status projektu

OneHome jest prototypem w fazie beta, nie gotowym ani certyfikowanym systemem bezpieczeństwa. Publiczna paczka wywodzi się z panelu 0.6.1 i szkiców komunikacyjnych 0.4.1. Każda instalacja wymaga własnej konfiguracji. Publiczną paczkę sprawdzono w testach z atrapami; nie skompilowano jej docelowym toolchainem ani nie uruchomiono na fizycznych płytkach. [Zakres testów](docs/TESTY.md). Rolety są na razie reprezentacją interfejsu; nie obsługują sterowania silnikami. Aktualizacji OTA, integracji audio Loxone i zarządzania energią nie ma w tym wydaniu.

Nie wystawiaj interfejsu HTTP do internetu. Testuj wyłącznie na niskim napięciu, bez podłączania 230 V. Timery i programowy mechanizm wyłączania wyjść nie są sprzętowymi zabezpieczeniami.

## Rozwój i licencja

Zapraszamy do zgłaszania błędów i propozycji w Issues oraz do nadsyłania Pull Requests. Zobacz [CONTRIBUTING.md](CONTRIBUTING.md).

Oryginalny kod i dokumentacja projektu: [MIT](LICENSE). Nazwa i logo OneHome / Supercode Polska nie są automatycznie licencją na użycie oznaczeń marki. Biblioteki, czcionka i dane zewnętrzne podlegają własnym warunkom — [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

**Projekt rozwijany przez Supercode Polska.**
