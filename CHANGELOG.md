# Changelog

## Non ancora rilasciato

### ⚠️ Cambiamenti incompatibili

- **`I2cBusHandler` 2.0.0 — la presenza dei dispositivi esce dalla libreria.** Rimossi
  `AddDevice()`, `IsAvailable()`, `SetAvailableCallback()`, `SetUnavailableCallback()`,
  `SetAvailableDelay()`, `SetUnavailableDelay()` e `SetClockTime()`. Con essi spariscono il
  registro dei dispositivi, il limite `I2C_BUS_HANDLER_MAX_DEVICES` e il probe periodico.
  La libreria ora **possiede il bus** e nient'altro: porta, pin, frequenza, inizializzazione
  differita, mutex, più `Probe()` su un indirizzo e `Scan()` su tutto il bus.

- **`DS3231_RtcHandler` 2.0.0 — si gestisce la propria presenza.** Tiene un
  `DigitalSignalHandler` suo, alimentato dall'esito delle letture vere quando il modulo è
  presente e da `I2cBus.Probe()` a intervalli quando lo crede assente. Nuovi
  `SetClockTime()`, `SetAvailableDelay()`, `SetUnavailableDelay()`,
  `SetAvailableCallback()`, `SetUnavailableCallback()`. `IsAvailable()` resta identico, quindi
  **il codice applicativo non cambia**: nel firmware Nixie si è spostata una sola riga, da
  `I2cBus.SetClockTime(...)` a `Rtc.SetClockTime(...)`.

- **`DS3231_RtcHandler` 2.0.0 — `SetDateTime()` non tocca più il bus.** Deposita una richiesta
  che la `Loop()` esegue al ciclo successivo, nello stesso task delle letture: tutto il traffico
  verso il modulo passa da un solo punto e la funzione si può chiamare da qualunque task. Ritardo
  massimo sull'ora scritta: un periodo della `Loop()`. La firma non cambia. Spariscono le
  `#define` `DS3231_RTC_I2C_ADDRESS`, `DS3231_RTC_DEFAULT_AVAILABLE_DELAY` e
  `DS3231_RTC_PROBE_INTERVAL`, diventate valori iniziali di membri privati: chi le usava fuori
  dalla libreria non compila più (nel firmware Nixie nessuno).

**Perché.** Dall'ESP-IDF 5.4 il core Arduino compila `esp32-hal-i2c-ng.c`, sul driver
`i2c_master`: una scrittura a zero byte diventa `i2c_master_probe()` sull'handle del **bus**,
ogni altra transazione passa da un handle di **dispositivo** creato per indirizzo. Il probe
periodico alternava le due API sullo stesso indirizzo dieci volte al secondo. Ora i due casi si
escludono per costruzione — chi sonda non transa, chi transa non sonda — e in regime normale
`i2c_master_probe()` viene chiamata solo da `Scan()`, cioè a comando.

### Aggiunto

- **`RV3032_RtcHandler` 1.0.0 (nuova)** — RTC Micro Crystal RV-3032-C7. Stessa interfaccia e
  stesso alias `Rtc` di `DS3231_RtcHandler`, più `IsTimeValid()`, `IsConfigured()`,
  `GetHundredths()`, `GetTemperature()`, `GetStateText()`. Al rilevamento del chip verifica il
  registro EEPROM PMU e lo scrive solo se diverso (di fabbrica lo switchover sulla batteria è
  disabilitato). Con PORF/VLF l'ora è dichiarata non valida invece di essere inventata.
  **Da validare a banco**, in particolare la sequenza di scrittura dell'EEPROM.
- **`System`**: `DecreaseTimer(Timer, ClockTime)`, il pattern dei timer per sottrazione in una
  funzione sola invece che riscritto in ogni libreria. Usata da `RV3032_RtcHandler` e dal
  template; le altre librerie si convertono quando le si tocca.
- **`DS3231_RtcHandler`**: `IsTimeValid()`, per poter fare la stessa domanda ai due RTC.
- **`I2cBusHandler`**: `GetWirePort()`, per i driver che transano con `Wire` direttamente invece
  che attraverso una libreria esterna.

- **`LoggerHandler` 1.1.0 — separatore di avvio nel log su file.** `EnableFileLog()` scrive
  `LOGGER_FILE_SEPARATOR` (60 trattini, override-abile da `build_flags`) come primissima riga
  del file, per distinguere i riavvii in un log che si accumula. Solo su file: su Serial e
  WebSerial ogni sessione è già separata. `EnableFileLog()` è diventata idempotente, come
  vuole la convenzione per le `Enable()`.
- **`I2cBusHandler`**: `Probe(Address)`, `Scan(OnFound, FoundCount)`, `IsReady()`,
  `GetSdaPin()`, `GetSclPin()`, `GetFrequency()`.
- **`RadarHandler`** (libreria locale del progetto Nixie): dieci getter sui dati dell'ultimo
  frame — distanze e intensità del bersaglio in movimento e di quello fermo, stato in chiaro,
  versione firmware del sensore, conteggio frame.
- **`System` 2.1.0 — `GetMaximumLedcResolution(FrequencyHz)` e `GetLedcTimerFrequency(Pin)`.**
  Erano due funzioni statiche dentro `DRV8874MotorHandler`, copiate tali e quali nel
  `NixieDriverHandler` del progetto Nixie quando è arrivato il dimming dei tubi: due copie
  identiche, e con il soft-start dell'alta tensione sarebbero diventate tre. Ora stanno in
  `System`, che è la libreria dei servizi comuni, e portano con sé le due lezioni imparate a
  banco — un bit sotto la larghezza del timer del SoC (alla larghezza piena il duty "sempre
  acceso" torna a zero e il carico si spegne al 100 %), e la frequenza effettiva letta da
  `ledc_get_freq()` invece di `ledcReadFreq()`, che a duty zero risponde zero.
  `DRV8874MotorHandler` passa a 2.0.1: nessun cambio di API, usa le funzioni condivise.

## 2.0.0_rc1 — 11/11/2026

Migrazione ad **Arduino-ESP32 3.3.12 / ESP-IDF 5.5.5** (PlatformIO `espressif32@8.0.0`).
Validata a banco sul TritaSarde (ESP32-C3), firmware `2.0.0_rc1`.

### ⚠️ Cambiamenti incompatibili

- **Arduino-ESP32 3.x obbligatorio.** `AnalogInputHandler` e `DRV8874MotorHandler` non compilano
  più su Arduino 2.0.x / `espressif32@6.x`.
- **`AnalogInputHandler::SetScaling`** perde il primo parametro (`VoltageReference`): la tensione
  arriva già calibrata.

  ```cpp
  Input.SetScaling(3.3f, 0.0f, 3.3f, 0.0f, 100.0f);   // 1.x
  Input.SetScaling(0.0f, 3.3f, 0.0f, 100.0f);         // 2.0.0
  ```

  Il fondo scala di un potenziometro va **misurato**: sul C3 a 12 dB la lettura satura intorno a
  2,94 V, quindi con `MaxVoltage = 3.3` il 100 % non si raggiunge mai.
- **`DRV8874MotorHandler::SetPwm`** perde canale e risoluzione: `SetPwm(FreqHz)`.

  ```cpp
  Motor.SetPwm(0, 20000, 8);   // 1.x
  Motor.SetPwm(20000);         // 2.0.0
  ```

### AnalogInputHandler 2.0.0

- Legge con `analogRead` / `analogReadMilliVolts`: la tensione è **calibrata da eFuse** (curve
  fitting su C3/S3, line fitting su ESP32/S2). Il filtro lavora sui mV calibrati.
- Eliminati il driver ADC legacy (`driver/adc.h`, che non può convivere con quello del core) e la
  mappa GPIO → canale scritta a mano: la libreria funziona su qualunque SoC, compreso l'ESP32
  classico.
- Calibrazione assente (raw > 100 con 0 mV): ripiego sulla scala nominale, errore a log una volta,
  nuovo `IsCalibrated()`.
- `GetADCValue()` ritorna i conteggi grezzi dell'ultima lettura (prima erano filtrati).

### DRV8874MotorHandler 2.0.0

- PWM con `ledcAttach`: canale e timer assegnati dal core in base a (frequenza, risoluzione).
- Risoluzione calcolata come massima realizzabile, limitata a un bit sotto la larghezza del timer
  (a larghezza piena il duty "sempre acceso" torna a zero). Scritta a log `INFO`.
- Verifica della frequenza effettiva all'avvio (tolleranza 5 %). Se fallisce: `EN` in Hi-Z,
  `nSLEEP` basso, `IsDriveFault()` vero.
- Nuovi `GetPwmFrequency()`, `GetPwmResolution()`, `IsCurrentCalibrated()`.
- La corrente ora è calibrata: le curve di stallo tarate con la 1.x scattano a una corrente reale
  un po' più alta (sul C3 le letture 1.x erano ~8-9 % sopra il vero).

### System 2.0.0

- `Hibernate()` compila con ESP-IDF 5.x: i domini RTC si spengono solo sui SoC che li hanno. Su
  ESP-IDF 4.4 il comportamento non cambia.
- Tolta la chiamata `esp_sleep_pd_config(ESP_PD_DOMAIN_MAX, ...)`: `ESP_PD_DOMAIN_MAX` è il numero
  di domini, non un dominio.
- `GetLibrariesVersion()` → `"2.0.0"`.

### Trappole incontrate, valide per qualunque progetto su Arduino 3.x

- **`ledcReadFreq()` ritorna 0 quando il duty è 0.** Non usarlo per verificare la frequenza a
  carico fermo.
- **Il `Flash: xx %` di PlatformIO 8.0.0 non è la dimensione dell'immagine.** Il controllo vero è
  la dimensione di `firmware.bin` contro la partizione app: esptool scrive anche un'immagine che
  sfora, invadendo la partizione successiva.
- Il core 3.x pesa circa 400 kB in più del 2.0.17: una partizione app da 1,5 MB può non bastare.

## 1.0.0_build1

Snapshot su Arduino-ESP32 2.0.17 (`espressif32@6.9.0`).
