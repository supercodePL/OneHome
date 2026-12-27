# Funkcje i ograniczenia OneHome 0.6.1

## Timery
- Na kafelku światła lub gniazdka naciśnij trzy kropki w prawym
  górnym rogu, następnie wybierz Timer.
  Wybierz 1, 5, 10, 15, 30 lub 60 minut, działanie po upływie
  czasu (domyślnie WYŁĄCZ), a następnie URUCHOM.
  Na kafelku i w oknie timera widać odliczanie HH:MM:SS.
  Aktywny timer można anulować z tego samego okna.
- W WWW -> Timery można ustawić dowolny całkowity czas 1–1440 min,
  uruchomić i anulować timer. Widok odświeża stan co sekundę.
  Link na każdym przypisanym kafelku prowadzi do odpowiedniego timera.
- Jeden aktywny timer na przypisany kanał. Aby zmienić timer,
  najpierw go anuluj. Timery działają jednorazowo, niezależnie od
  synchronizacji zegara i dostępu do internetu. Ręczne przełączenie
  urządzenia nie anuluje timera; w razie potrzeby anuluj go jawnie.
- Nie wykonują poleceń, gdy kanał jest offline, oczekuje na potwierdzenie,
  został odpięty, zmieniła się sesja modułu lub tryb TEST/GPIO.
  Pominiętego timera nie ponawia się po powrocie modułu.
  Po upływie czasu centrala wysyła zwykłe polecenie przekaźnika;
  dopiero odpowiedź modułu potwierdza jego stan. Nie ma pomiaru obciążenia.
- Start i anulowanie timera nie zapisują flash i nie restartują ESP32.
  Zapis ustawień (np. zmiana Wi-Fi) nadal powoduje prawdziwy restart.
  Restart centrali lub utrata jej zasilania anuluje aktywne timery.
  Timer nie jest awaryjnym wyłącznikiem ani sprzętowym zabezpieczeniem.

## Historia zdarzeń
- Dostępna wyłącznie w uwierzytelnionym panelu WWW -> Historia zdarzeń.
- Najnowsze na górze; data i godzina (przy braku zegara czas od startu),
  opis zdarzenia, urządzenie / szczegóły i źródło.
- Zdarzenia: uruchomienie, restart po zapisie, Wi-Fi, moduły online/offline,
  polecenia włączenia/wyłączenia, potwierdzenia lub brak potwierdzenia,
  zmiany zgłoszone przez moduł, sceny, harmonogramy, timery,
  logowanie na ekranie i synchronizacja zegara.
  Nie jest to pełny audyt HTTP; nie zapisuje wszystkich żądań WWW,
  nie loguje haseł, tokenów ani kluczy.
- Filtr kategorii, wyszukiwanie tekstowe, odświeżanie przyciskiem,
  eksport CSV (UTF-8, separator średnik) i czyszczenie historii.
- Ostatnie 48 wpisów na zasadzie pierścienia: nowe zastępują najstarsze.
  Użyto niewielkiego bufora RTC RAM zamiast zapisu flash przy każdym
  zdarzeniu, żeby ograniczyć wpływ na ekran RGB i zużycie pamięci.
  Przewidziano zachowanie historii przy zwykłym resecie programowym;
  po zaniku zasilania lub innym typie resetu historia jest zerowana.
  Nie ma zapisu na SD w tym wydaniu. Eksport pozwala zachować kopię.
  Znak ~ oznacza czas orientacyjny. Pełny test retencji wymaga płytki.

## Pogoda
- WWW -> Pogoda. Wybierz miasto lub podaj współrzędne; zapisz.
  Dane wymagają domowej sieci Wi-Fi z dostępem do internetu i
  prawidłowej daty/godziny. Po zapisaniu ustawień centrala restartuje się.
- Odświeżanie co 30 minut (po błędzie ponowna próba co 5 minut).
  Ostatnie dane po utracie łączności oznaczane są jako nieaktualne.
  Możesz całkowicie wyłączyć pogodę.
- Dane: Open-Meteo, https://open-meteo.com/ , CC BY 4.0
  https://creativecommons.org/licenses/by/4.0/ .
  Przetworzone na lokalne opisy/temperatury/prognozę.
  Informacja o źródle w zwijanej sekcji WWW, nie na pulpicie LCD.
  Bezpłatne API tylko do użytku niekomercyjnego; w produkcie komercyjnym
  potrzebna odpowiednia licencja/API lub własny serwer.
  https://open-meteo.com/en/terms

## Sceny i harmonogramy
- WWW -> Sceny i harmonogramy. Najpierw dodaj kafelki i przypisz do
  kanałów przekaźników. Scena ma nazwę, ikonę i akcje WŁĄCZ/WYŁĄCZ/
  BEZ ZMIAN. Do 6 scen. Uruchom z WWW lub ekranu dotykowego.
- Scena nie startuje, gdy docelowe urządzenie jest offline lub czeka
  na potwierdzenie. Fizyczne kanały potwierdzają niezależnie.
- Harmonogram: godzina, dni tygodnia, urządzenie ON/OFF lub scena.
  Maks. 12 harmonogramów. Działa lokalnie, jeśli zegar jest pewny.
  Pomija zdarzenia podczas restartu, skoku zegara lub offline.
  Nie nadrabia zaległych poleceń; pomija pierwszą minutę po starcie.
- Rolety na razie są reprezentacją w interfejsie; nie steruj silnikiem
  dwukierunkowym bez odpowiedniego sterownika i blokady kierunków.
- Lokalnego panelu HTTP nie wystawiaj bezpośrednio do internetu.
  Zmień domyślne hasło administratora.

## Poza zakresem wydania
- OTA, Loxone ani zarządzania energią (zgodnie z ustaleniami).

