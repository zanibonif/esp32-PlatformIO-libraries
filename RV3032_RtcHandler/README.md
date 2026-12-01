# RV3032_RtcHandler

Lettura/scrittura dell'RTC **Micro Crystal RV-3032-C7** via I2C (indirizzo fisso `0x51`). Implementa `DateTimeProvider` e ha **la stessa interfaccia pubblica e lo stesso alias** di `DS3231_RtcHandler`: un progetto passa dall'uno all'altro cambiando solo l'`#include`.

Riferimento: *RV-3032-C7 Application Manual*, Rev. 1.1 (agosto 2020). I `§` citati qui e nel codice sono di quel documento, che per i registri è molto più utile del datasheet.

## Cosa fa

| Funzione | Come |
|---|---|
| **Presenza** | come il DS3231: con il chip presente la si deduce dall'esito delle transazioni vere, con il chip assente si sonda l'indirizzo ogni secondo. L'esito passa per un `DigitalSignalHandler` (ritardo di attivazione 250 ms, callback sui fronti) |
| **Configurazione** | a ogni rilevamento del chip confronta il registro EEPROM PMU (`C0h`) con quello voluto e lo scrive **solo se diverso** |
| **Lettura** | una sola transazione da 16 byte (`00h`–`0Fh`) per ciclo: centesimi, ora e data, flag di stato, temperatura |
| **Ora valida** | `IsTimeValid()` è falso se il chip segnala PORF o VLF: l'ora che contiene non è affidabile |
| **Scrittura** | `SetDateTime()` deposita una richiesta, la `Loop()` la scrive e azzera PORF/VLF |

Tutto il traffico I2C sta nella `Loop()`; i getter leggono una cache e non sono mai bloccanti.

## Perché la configurazione è automatica

Di fabbrica `BSM = 00`, cioè **switchover disabilitato** (§3.20.1): senza intervento la batteria di backup non verrebbe mai usata e a ogni mancanza di VDD l'ora andrebbe persa. La libreria porta `C0h` al valore voluto:

| Campo | Default | Note |
|---|---|---|
| `BSM` | `10` — LSM | vedi sotto *Quale switchover* |
| `TCM` | `00` — trickle charger spento | **non configurabile**: con una pila primaria (CR1220, CR2032) un valore sbagliato la caricherebbe |
| `NCLKE` | `1` — CLKOUT spento | di fabbrica CLKOUT esce a 32 kHz e costa circa 1 µA, più del chip stesso |

La scrittura avviene una volta nella vita della scheda: agli avvii successivi il confronto trova il valore giusto e non scrive niente, quindi l'EEPROM non si consuma.

Procedura (§4.6): refresh automatico disabilitato (`EERD = 1`) → attesa `EEbusy = 0` → `BSM = 00` nel solo mirror RAM → scrittura del byte `C0h` in EEPROM con il comando `21h` → 10 ms e attesa `EEbusy = 0` → controllo `EEF` → Refresh (`12h`) → `EERD = 0` → rilettura di verifica. Le attese sono timer per sottrazione: la libreria funziona con qualunque periodo della `Loop()`, anche più corto delle attese.

> **Da verificare a banco.** §3.20.1 chiede di disabilitare lo switchover durante gli accessi all'EEPROM e rimanda a una routine in §4.6.9 che però non c'è. La sequenza sopra rispetta la lettura più restrittiva: lo switchover è spento in RAM mentre si scrive, e in EEPROM finisce comunque il `BSM` voluto.

Se la procedura fallisce (timeout o `EEF`), la libreria riattiva il refresh, logga un ERROR e passa comunque a leggere l'ora: `IsConfigured()` resta falso e il tentativo si ripete al prossimo rilevamento del chip o al prossimo avvio, non in ciclo.

## Quale switchover

| Modo | Quando passa a VBACKUP | Quando usarlo |
|---|---|---|
| `RV3032_BACKUP_SWITCHOVER_LEVEL` (LSM) | VDD < 2,0 V **e** VBACKUP > 2,0 V | **default.** VDD e VBACKUP vicini, es. 3,3 V con una pila al litio da 3,0 V |
| `RV3032_BACKUP_SWITCHOVER_DIRECT` (DSM) | VDD < VBACKUP | VDD nettamente più alta della batteria, es. 5 V con backup da 3,5 V; consuma 20 nA in meno (210 contro 230 nA) |
| `RV3032_BACKUP_SWITCHOVER_DISABLED` | mai | nessuna batteria: VBACKUP a VSS con 10 kΩ (§4.2.1) |

§4.2.2: *"If the VDD and VBACKUP values are similar (for example, VDD = 3.3 V, VBACKUP ≈ 3.0 V), the Direct Switching Mode is not recommended as this can lead to unnecessary switching."*

## Alias globale

```cpp
extern RV3032_RtcHandler& Rtc;
```

Uguale a quello di `DS3231_RtcHandler`: un progetto ne include **una sola** delle due.

## Setup

Richiede `I2cBusHandler` configurato e abilitato **prima**:

```cpp
I2cBus.SetSdaPin(6);
I2cBus.SetSclPin(2);
I2cBus.Enable();

Rtc.SetClockTime(100);                                       // ms — periodo del task che ospita Rtc.Loop()
Rtc.SetBackupSwitchoverMode(RV3032_BACKUP_SWITCHOVER_LEVEL);   // opzionale, è il default
Rtc.DisableClockOutput();                                    // opzionale, è il default
Rtc.Enable();                                                // flag-only

Rtc.SetAvailableCallback([]()   { LOG(INFO,    "Main", "RV-3032 disponibile"); });
Rtc.SetUnavailableCallback([]() { LOG(WARNING, "Main", "RV-3032 non disponibile"); });

Logger.SetDateTimeProvider(&Rtc);
```

Le impostazioni del chip (`SetBackupSwitchoverMode`, `Enable/DisableClockOutput`) si danno **prima di `Enable()`**: vengono applicate al rilevamento del chip, non a runtime.

## Wiring con DMPOScheduler

Nello stesso task (lento) di `I2cBus.Loop()`, dopo di essa:

```cpp
Scheduler.AddFunction(LowRateTaskConfiguration, []() { I2cBus.Loop(); });
Scheduler.AddFunction(LowRateTaskConfiguration, []() { Rtc.Loop(); });
```

## Ora persa: PORF e VLF

Due flag del registro Status (§3.7) dicono che l'ora contenuta nel chip **non è affidabile**:

- **PORF**: la tensione interna è scesa sotto 0,9 V, cioè il chip si è spento del tutto (VDD assente **e** batteria assente o scarica). Al riavvio i registri ripartono da `01/01/2000 00:00:00`. Vale 1 anche alla primissima accensione, quando si monta la pila.
- **VLF**: la tensione interna è scesa sotto 1,2 V. Il chip non si è spento, ma l'ora può essere corrotta: tipicamente è la pila che sta finendo.

Con uno dei due a 1 `IsTimeValid()` è falso, la cache resta vuota (`GetEpochTime() == 0`, `GetFormattedTime()` torna `""`) e il Logger stampa senza timestamp. Si esce da questo stato **solo con `SetDateTime()`**, che scrive l'ora e azzera i flag. `IsAvailable()` invece resta vero: il chip risponde, e serve proprio che risponda per potergli scrivere l'ora.

A differenza di `DS3231_RtcHandler`, che in questo caso imposta l'ora di compilazione, qui non si inventa niente: un orologio che mostra un'ora plausibile ma sbagliata è peggio di uno che aspetta NTP.

## Lettura

```cpp
String   Text        = Rtc.GetFormattedTime("%d/%m/%Y %H:%M:%S");   // sintassi strftime
DateTime Now         = Rtc.GetDateTime();                           // RTClib::DateTime
uint8_t  Hundredths  = Rtc.GetHundredths();                         // 0-99 all'ultima lettura
float    Temperature = Rtc.GetTemperature();                        // °C, risoluzione 0,0625; NAN prima della prima lettura
```

`GetHundredths()` dice a che punto del secondo era il chip all'ultima lettura. Senza l'interrupt al cambio di secondo collegato, serve a prevedere il prossimo scatto invece di scoprirlo fino a un periodo della `Loop()` dopo.

La temperatura viene aggiornata solo nel ciclo in cui cambiano i secondi: i suoi registri non sono bloccati durante la lettura e sono coerenti subito dopo il tick da 1 Hz (§3.8).

## Scrittura

```cpp
Rtc.SetDateTime(2026, 12, 1, 18, 30, 0);   // Anno, Mese, Giorno, Ore, Minuti, Secondi
```

Non tocca il bus: deposita una richiesta che la `Loop()` esegue al ciclo successivo (ritardo massimo: un periodo della `Loop()`). Rifiutata con un WARNING se il chip non è disponibile o se l'anno è fuori dal 2000–2099 gestito dal chip (§3.4). Ora, data e giorno della settimana vengono scritti in una sola transazione (§4.5); scrivere i secondi azzera i centesimi e risincronizza il divisore interno (§4.5.1).

## Controllo runtime e diagnostica

```cpp
Rtc.Enable();
Rtc.Disable();
bool        Active     = Rtc.IsEnabled();
bool        Connected  = Rtc.IsAvailable();    // il chip risponde
bool        Valid      = Rtc.IsTimeValid();    // ora affidabile in cache
bool        Configured = Rtc.IsConfigured();   // C0h verificato
const char* State      = Rtc.GetStateText();   // es. "RV3032_RUNNING"
```

A ogni lettura, se il flag **BSF** è a 1 la libreria logga *"Backup switchover occurred: time kept by the battery"* e lo azzera: è la conferma che durante l'ultima mancanza di VDD la batteria ha fatto il suo lavoro.

## Non gestito (v1)

Trickle charger, allarmi, countdown timer, interrupt periodico, ingresso EVI e time stamp, password, EEPROM utente, frequenza di CLKOUT, taratura `OFFSET` (`C1h`). La taratura usa la stessa procedura EEPROM della configurazione ed è la candidata naturale per la versione successiva.

**Non usare librerie per l'RV-3028**: la mappa dei registri è diversa.

## Dipendenze

- `RTClib` (solo per la classe `DateTime`: RTClib non ha un driver per l'RV-3032)
- `I2cBusHandler`
- `DigitalSignalHandler`
- `LoggerHandler`
- `DateTimeProvider`
- `System` (`ZERO_TIME`)
