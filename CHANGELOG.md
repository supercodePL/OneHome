# Historia wydań

## 0.6.1-beta.1 — pierwsza publiczna beta

Oparte na prototypie centrali 0.6.1 i mostku/sterowniku przekaźników 0.4.1.

### Funkcje
- Konfigurowalny pulpit 7" i panel WWW.
- Sterowanie 8 kanałami przekaźników przez Wi-Fi i UART.
- Skanowanie sieci Wi-Fi, AP i sieć domowa.
- Sceny, harmonogramy, timery i historia zdarzeń z eksportem CSV.
- Zegar, wygaszacz, pogoda i języki PL/EN-GB.

### Poprawki z 0.6.1
- Poprawione odstępy i wyśrodkowanie cyfr zegara wygaszacza.
- Menu trzech kropek na kafelku otwiera ustawienia timera; przywrócona pełna szerokość przycisku włącz/wyłącz.

### Przygotowanie publikacji
- Połączono źródła panelu, XIAO i Arduino UNO w jednym repozytorium.
- Wspólne hasła prototypowe zastąpiono lokalną konfiguracją instalacji.
- Dodano szablony konfiguracji, generator, instrukcje, licencję i informacje o zależnościach.
- Nie zawiera pełnego przykładu producenta ani gotowych binariów.

### Znane ograniczenia
- Beta, wymaga testów na konkretnej konfiguracji sprzętowej.
- Sieć lokalna HTTP bez szyfrowania; brak bezpiecznego zdalnego dostępu.
- Rolety: tylko reprezentacja w interfejsie.
- Brak OTA, Loxone i zarządzania energią.
- Timery nie przetrwają restartu; historia w RTC ma limit 48 wpisów.
