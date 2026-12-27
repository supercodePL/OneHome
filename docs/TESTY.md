# Weryfikacja wydania publicznego

Pakiet przygotowano na podstawie centrali 0.6.1 i szkiców UART 0.4.1.
Po zmianie konfiguracji wykonano testy C++ na atrapach bibliotek Arduino,
ESP32, LVGL i komunikacji. Dziewięć zestawów centrali oraz osobny zestaw
mostka/UNO zakończyły się pozytywnie. Sprawdzono m.in. nowe dane logowania,
generowanie zgodnych kluczy, sterowanie kanałami, konfigurację i restart,
Wi-Fi, zegar, język, sceny, harmonogramy, pogodę, timery, logi i menu kafelków.
Generator lokalnej konfiguracji odmówił nadpisania istniejących plików.

Nie jest to wynik kompilacji na rzeczywistych toolchainach ESP32 i AVR
ani test publicznej wersji na fizycznych płytkach. Niezbędne są testy z
bibliotekami producenta, w tym weryfikacja dotyku, wyświetlacza i UART.
Testy sprzętowe należy wykonywać bez obciążenia sieciowego.
