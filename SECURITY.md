# Bezpieczeństwo / Security

OneHome jest projektem beta. Brak gwarancji zgodności z wymogami bezpieczeństwa produktów i instalacji.

## Zasady instalacji
- Zawsze generuj własne hasła i klucz modułu. Nie publikuj `OneHomeLocalConfig.h`, zrzutów NVS, binariów ani prywatnych logów.
- Jeżeli używano starszych prototypów, zmień stare hasło administratora, hasło AP i klucz modułu (w centrali oraz mostkach).
- WWW i komunikacja HTTP z modułami nie zapewniają poufności: HTTP Basic Auth oraz dane konfiguracyjne mogą zostać odczytane w sieci. Kodowanie szesnastkowe profilu Wi-Fi nie jest szyfrowaniem. Używaj zaufanej, odizolowanej sieci. Nie przekierowuj portów, nie wystawiaj panelu do internetu.
- Nie traktuj programowego timeoutu, timera lub logicznych potwierdzeń jako niezależnego sprzętowego zabezpieczenia.
- Pamięć flash nie jest automatycznie szyfrowana przez ten projekt. Nie włączaj nieodwracalnych zabezpieczeń eFuse bez odpowiedniego procesu i testów.

## Zgłaszanie podatności
Jeśli repozytorium ma włączone prywatne zgłaszanie podatności, użyj GitHub Security → Report a vulnerability. W przeciwnym razie poproś opiekuna projektu o prywatny kanał kontaktu, bez publikowania szczegółów umożliwiających wykorzystanie luki.

Podaj wersję, sprzęt, konfigurację bez sekretów, kroki odtworzenia oraz wpływ. Nie zamieszczaj haseł, kluczy, prywatnych adresów ani pełnych zrzutów pamięci w Issues lub Pull Requests.

No guaranteed response or maintenance schedule is currently provided.
