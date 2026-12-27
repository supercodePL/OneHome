# Sprzęt i połączenia

**Prototyp niskonapięciowy, wyłącznie do testów bez obciążenia sieciowego.** Nie podłączaj 230 V do styków przekaźników. Ostateczne rozwiązanie dla instalacji elektrycznej wymaga odpowiednich zabezpieczeń i wykonania przez uprawnionego specjalistę.

## Centrala → XIAO → UNO

Centrala łączy się z XIAO przez Wi-Fi. Między centralą LCD a XIAO nie są potrzebne przewody sygnałowe. XIAO komunikuje się z UNO przez UART z potwierdzeniami i CRC8 (kontrola transmisji, nie szyfrowanie).

Domyślne połączenie dla opublikowanego szkicu:

| XIAO ESP32S3, 3,3 V | Połączenie | UNO R3, 5 V |
| --- | --- | --- |
| D6 / GPIO43 (TX) | przez układ konwersji poziomów | D10 (RX) |
| D7 / GPIO44 (RX) | przez układ konwersji poziomów | D11 (TX) |
| GND | wspólna masa sygnałów | GND |

Właściwy konwerter ma zapewnić kompatybilne poziomy logiczne w obu kierunkach. Nie wolno podłączać 5 V z TX UNO bezpośrednio do wejścia XIAO. Sprawdź specyfikacje elementów, piny, zasilanie i kierunek konwersji przed włączeniem. Nie łącz wyjść zasilających osobno zasilanych płytek. Stosuj krótkie przewody i unikaj zasilania jednej płytki za pośrednictwem jej linii sygnałowych.

UART domyślnie 9600 baud, 8N1. Konfiguracja XIAO jest lokalna; UNO korzysta z SoftwareSerial na D10/D11. Nie używaj D0/D1 UNO bez odpowiedniej zmiany kodu i uwzględnienia portu programowania.

## UNO → moduł przekaźników (wejścia sterujące)

| Kafelek / kanał | Wyjście UNO | Wejście modułu |
| --- | --- | --- |
| R1 | D2 | IN1 |
| R2 | D3 | IN2 |
| R3 | D4 | IN3 |
| R4 | D5 | IN4 |
| R5 | D6 | IN5 |
| R6 | D7 | IN6 |
| R7 | D8 | IN7 |
| R8 | D9 | IN8 |

Kod zakłada moduł z wejściami aktywnymi w stanie LOW. Zweryfikuj dokumentację konkretnego modułu, wymagane prądy wejść i sposób zasilania oraz ustawienie zworek VCC/JD-VCC. Nie zasilaj ośmiu przekaźników z pinów GPIO. Zastosuj odpowiednie zasilanie oraz sprzętowy stan nieaktywny wejść przy resetach.

Po włączeniu UNO ustawia wyjścia w stan OFF. Po około 15 s bez poprawnych poleceń wyłącza wyjścia. Sprawdź to bez przyłączonego obciążenia. Stan wysyłany do panelu jest logicznym stanem wyjścia UNO, a nie pomiarem fizycznych styków. Mechanizm nie zastępuje sprzętowego zabezpieczenia i nie nadaje się do sterowania urządzeniami od których zależy bezpieczeństwo ludzi.
