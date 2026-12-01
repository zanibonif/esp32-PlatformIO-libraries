# ESP32 Libraries — Contesto di progetto

## Panoramica

Raccolta di librerie C++ per ESP32 (Arduino/IDF). Ogni libreria sta in una sottocartella con `.h`, `.cpp` (opzionale) e `library.json`.

Il nucleo del sistema è il **DMPOScheduler**: uno scheduler FreeRTOS a cui vengono agganciati i metodi ciclici di ogni libreria. Tutto il lifecycle dei task deve passare per lui.

**Requisito dalla 2.0.0: Arduino-ESP32 3.x** (PlatformIO `espressif32@8.0.0` o successiva).
`AnalogInputHandler` e `DRV8874MotorHandler` non compilano più su 2.0.x. Le modifiche di ogni
versione, con i cambi di API da applicare ai progetti, stanno in `CHANGELOG.md`.

---

## Stato librerie

| Libreria | Stato |
|---|---|
| DMPOScheduler | ✅ omogenizzato 📄 |
| LoggerHandler | ✅ omogenizzato 📄 |
| System | ✅ omogenizzato 📄 |
| WebServerHandler | ✅ omogenizzato 📄 |
| DateTimeProvider | ✅ omogenizzato 📄 |
| NtpHandler | ✅ omogenizzato 📄 |
| WifiHandler | ✅ omogenizzato 📄 — AP fallback integrato nella state machine |
| DigitalSignalHandler | ✅ omogenizzato 📄 |
| DS3231_RtcHandler | ✅ omogenizzato 📄 |
| RV3032_RtcHandler | 🆕 prima versione, da validare a banco 📄 |
| I2cBusHandler | ✅ omogenizzato 📄 |
| AnalogInputHandler | ✅ omogenizzato 📄 |
| CommandOtaHandler | ✅ omogenizzato 📄 |
| MQTTClient | ✅ omogenizzato 📄 |
| LittleFSHandler | ✅ omogenizzato 📄 |
| TimeDiscreteFilter | ✅ omogenizzato 📄 |
| ParametersHandler | ✅ omogenizzato 📄 |
| WebFileManager | ✅ omogenizzato 📄 |
| SerialConsoleHandler | ✅ omogenizzato 📄 |
| LinearConversion | ✅ omogenizzato 📄 |
| DRV8874MotorHandler | ✅ omogenizzato 📄 |
| Statistics | ✅ omogenizzato 📄 |

---

## Documentazione librerie

Ogni libreria ha un `README.md` nella propria cartella con alias globale, dipendenze, snippet di setup/wiring e controllo runtime. Le librerie documentate sono indicate con 📄 nella tabella sopra.

Per i pattern di interazione tra librerie (ordine di init, WiFi come driver, catena NTP→RTC→Logger, struttura task) vedere **[INTERACTIONS.md](INTERACTIONS.md)**.

In **[Templates/](Templates/)** ci sono i modelli di codice da copiare per scrivere una libreria nuova: a differenza delle convenzioni qui sotto, sono file già montati da rinominare e riempire. Il primo è `StateMachineHandler`, per gli handler che evolvono nel tempo (accensioni con tempo di salita, connessioni, sequenze, animazioni).

---

## Convenzioni di codice

### Lingua

**Tutto il codice è in inglese**: identificatori, commenti e messaggi di log. La documentazione (`README.md`, questo file, `CHANGELOG.md`) resta in italiano. Le librerie scritte prima di questa regola hanno ancora commenti e log in italiano: si traducono quando le si tocca.

### Naming

- **NIENTE abbreviazioni né troncamenti di parole — REGOLA FORTE, senza eccezioni.** Ogni identificatore (classe, metodo, parametro, variabile, membro, struct, enum) è fatto di **parole intere**. Prima di scrivere un nome, rileggilo e chiediti "è una parola intera?"; se è un troncamento, estendilo. Sbagliato → giusto: `pot`→`potenziometro`, `Stat`→`Statistic`/`CurrentStatistics`, `Cfg`/`Config`→`Configuration`, `Idx`→`Index`, `Val`→`Value`, `Btn`→`Button`, `Msg`→`Message`, `Num`→`Count`, `Addr`→`Address`, `Buf`→`Buffer`, `Freq`→`Frequency`, `Res`→`Resolution`. **Eccezioni ammesse** (NON vanno estese): acronimi tecnici standard in maiuscolo — `PWM`, `ADC`, `GPIO`, `USB`, `NTP`, `RMS`, `RSD`, `CSV`, `RTC`, `MQTT`, `OTA`; le forme brevi convenzionali `Init`, `Temp`, `min`, `max`, `count`; e i simboli di unità come suffisso (`Ms` = millisecondi). Tutto il resto per esteso.
- **PascalCase** per tutto: classi, metodi, parametri, variabili locali
- **`_` prefix** per membri privati: `_Enabled`, `_ClockTime`, `_LogQueue`
- **`_` prefix** per metodi privati: `_FormatLog`, `_PublishLog`
- **SCREAMING_SNAKE_CASE** per costanti `#define`: `LOGGER_QUEUE_SIZE`
- **SCREAMING_SNAKE_CASE** per valori enum: `NOT_CONNECTED`, `CONNECTION_IN_PROGRESS`; il tipo enum in PascalCase: `NtpState`
- **`#pragma once`** come include guard (mai `#ifndef/#define/#endif`)
- **`nullptr`** sempre, mai `NULL`
- **Allineamento membri privati**: tipo paddato alla larghezza del tipo più largo, `=` allineati alla stessa colonna
- **Spazio prima di `(`** nelle dichiarazioni e definizioni di funzioni (non nelle chiamate): `void SetPort (uint16_t Port);` / `void WebServerHandler::SetPort (uint16_t Port) {`
- **Niente wrapping su più righe**: ogni istruzione, condizione e chiamata sta su **una sola riga**, anche se lunga. Vietato spezzare `if`/`while`/`for` con condizioni multilinea o spezzare le liste di argomenti.

```cpp
// NO
snprintf(Warning.Message, LOGGER_MESSAGE_MAX_LEN,
         "Messaggi persi per queue piena: %d", Dropped);

if (_FileLogEnabled &&
    (Entry.Type == LogType::Error || Entry.Type == LogType::FatalError))
    _ForceWrite = true;

// SI
snprintf(Warning.Message, LOGGER_MESSAGE_MAX_LEN, "Messaggi persi per queue piena: %d", Dropped);

if (_FileLogEnabled && (Entry.Type == LogType::Error || Entry.Type == LogType::FatalError)) _ForceWrite = true;
```

- **Graffa di apertura a fine riga (K&R) ovunque**: sia le definizioni di funzione sia i costrutti di controllo (`if`/`while`/`for`/`switch`/`else`) hanno la `{` in fondo alla riga, **non** sulla riga sotto.

```cpp
// NO
if (Dropped > 0)
{
    ...
}

// SI
void LoggerHandler::Loop () {
    if (Dropped > 0) {
        ...
    } else {
        ...
    }
}
```

### Pattern Singleton

Meyer's singleton con extern alias. Sempre questo pattern, nessun altro:

```cpp
// .h
class MyClass {
public:
    static MyClass& GetInstance();
    MyClass(const MyClass&)            = delete;
    MyClass& operator=(const MyClass&) = delete;
private:
    MyClass();
};
extern MyClass& MyAlias;

// .cpp
MyClass& MyClass::GetInstance() {
    static MyClass Instance;
    return Instance;
}
MyClass& MyAlias = MyClass::GetInstance();
```

- Metodo sempre chiamato `GetInstance()`
- Extern alias per uso comodo nel codice applicativo (`Scheduler`, `Logger`, ecc.)
- NO singleton a puntatore con `Destroy()`

### LOG nei costruttori e SIOF

Il macro `LOG` usa `LoggerHandler::GetInstance()` internamente. Chiamarlo nel costruttore di una libreria singleton è **sicuro e corretto**: il Logger viene creato on-demand alla prima chiamata, prima ancora che il costruttore termini.

Non usare mai `Logger.Log(...)` direttamente — il riferimento alias `Logger` può essere null durante `do_global_ctors` se la translation unit di `LoggerHandler.cpp` viene linkata dopo quella della libreria che chiama LOG.

### Pattern Timer (no millis)

Mai usare `millis()`. I timer si implementano per sottrazione del `_ClockTime`, con `DecreaseTimer()` di `System` chiamata una volta per ciclo in testa alla `Loop()`:

```cpp
DecreaseTimer(Timer, _ClockTime);   // sottrae _ClockTime e si ferma a ZERO_TIME
bool Timeout = (Timer == ZERO_TIME);
```

Non riscrivere a mano l'`if (Timer > _ClockTime) ... else Timer = ZERO_TIME;`: è la stessa cosa, ripetuta in ogni libreria. Le librerie più vecchie lo fanno ancora e vanno convertite quando le si tocca.

Per aspettare N ms: `Timer = N`. Il `_ClockTime` è il periodo con cui `Loop()` viene chiamato dal DMPOScheduler.

### Define: il meno possibile

Un valore che appartiene a una sola libreria (indirizzo I2C fisso, intervallo di sondaggio, tempi di attesa, ritardi di default) va come **valore iniziale del membro privato** che lo usa, non in una `#define`:

```cpp
// NO
#define DS3231_RTC_PROBE_INTERVAL 1000   // ms
unsigned long _ProbeTimer = 0;

// SI
unsigned long _ProbeInterval = 1000;     // ms fra due sondaggi a modulo assente
unsigned long _ProbeTimer    = 0;
```

Perché: il valore sta accanto al membro che lo usa e al suo commento, ha un tipo, non finisce nello spazio dei nomi globale di chi include l'header, e se un giorno va reso configurabile basta aggiungere un setter. Le mappe di registri e i bit di un chip vanno in `enum` privati della classe (esempio: `RV3032_RtcHandler`).

Le `#define` restano solo dove servono davvero:
- valori da sovrascrivere con i `build_flags`, protetti da `#ifndef` (es. `LOGGER_FILE_SEPARATOR`);
- costanti condivise fra più librerie (es. `ZERO_TIME` in `System`).

### Architettura: Loop() vs task interni

Le librerie **non** creano task FreeRTOS in autonomia. Espongono:
- `Loop()` per logiche cicliche
- `Update(valore)` per aggiornamenti event-driven

Questi metodi vengono agganciati al DMPOScheduler dal codice applicativo.

### Un solo return, in fondo alla funzione

Niente `return` in mezzo alle funzioni: ogni funzione ha **un'uscita sola**, l'ultima istruzione. L'esito si accumula in una variabile e i rami si esprimono con `if`/`else if`/`else`; una sequenza di transazioni che deve fermarsi al primo errore si scrive con `&&`, che valuta in ordine e si ferma da solo.

```cpp
// NO
bool MyDriver::_Configure () {
    uint8_t Value;
    if (!_ReadRegister(REGISTER_CONTROL, Value)) return false;
    if (Value & BUSY) return true;
    if (!_WriteRegister(REGISTER_COMMAND, START)) return false;
    _State = MY_DRIVER_RUNNING;
    return true;
}

// SI
bool MyDriver::_Configure () {
    uint8_t Value         = 0;
    bool    TransactionOk = _ReadRegister(REGISTER_CONTROL, Value);

    if (TransactionOk && !(Value & BUSY)) {
        TransactionOk = _WriteRegister(REGISTER_COMMAND, START);
        if (TransactionOk) _State = MY_DRIVER_RUNNING;
    }

    return TransactionOk;
}
```

Anche gli `switch` che restituiscono un valore (es. `GetStateText()`) assegnano una variabile in ogni `case` e la restituiscono dopo lo `switch`.

**Unica eccezione:** la guardia d'ingresso di `Enable()`/`Disable()` descritta sotto (`if (_Enabled) return;`), che è la prima riga della funzione e non un'uscita a metà.

### Enable/Disable idempotenti

`Enable()` esce subito se la libreria è già abilitata; `Disable()` esce subito se è già disabilitata. Niente log né side-effect quando lo stato non cambia. Evita doppie inizializzazioni hardware (es. doppio `Wire.begin()`), ri-scatti delle callback dei `DigitalSignalHandler` interni (la loro `Enable()` rimette `_Startup = true`) e log fuorvianti.

```cpp
void MyClass::Enable () {
    if (_Enabled) return;
    // ... inizializzazione e _Enabled = true
}

void MyClass::Disable () {
    if (!_Enabled) return;
    // ... _Enabled = false e spegnimento
}
```

### Enable/Disable leggeri (flag-only)

Oltre a essere idempotenti, `Enable()` e `Disable()` si limitano a settare il flag di stato (più eventuale LOG). Tutto il lavoro vero — inizializzazione hardware, registrazioni, transazioni, scritture GPIO — avviene nel `Loop()` (o nella loop lenta della libreria) al rilevamento del cambio di stato, o alla prima iterazione da abilitato. Motivo: Enable/Disable possono essere chiamate da callback o da task veloci e non devono mai bloccare né accedere all'hardware dal contesto del chiamante.

```cpp
void MyClass::Enable ()  { if (_Enabled)  return; _Enabled = true;  }
void MyClass::Disable () { if (!_Enabled) return; _Enabled = false; }

void MyClass::Loop () {
    if (_Enabled != _PreviousEnabled) {
        if (_Enabled) { /* inizializzazione / accensione */ }
        else          { /* spegnimento */ }
        _PreviousEnabled = _Enabled;
    }
    if (!_Enabled) return;
    // ... lavoro ciclico
}
```

Le operazioni di configurazione nei metodi `Set*` (pinMode, registrazioni, parametri) restano ammesse: girano nella fase di setup.

### Multi-target con booleani indipendenti

Per funzionalità abilitate/disabilitate in modo indipendente, usare booleani separati con metodi `Enable/Disable` per ciascuno. Mai enum che codificano combinazioni.

```cpp
// NO
enum class Target { SerialOnly, WebSerialOnly, Both };

// SI
bool _SerialEnabled    = true;
bool _WebSerialEnabled = false;
void EnableSerial();    void DisableSerial();
void EnableWebSerial(); void DisableWebSerial();
```

### Struttura file .h

```
#pragma once
// include

// define configurabili

// enum / struct pubblici

class MyClass {
public:
    // Singleton
    // Configurazione (setup)
    // Controllo runtime
    // Metodi principali
    // Chiamato ciclicamente (Loop / Update)

private:
    // Metodi privati
    // Membri privati
};

// extern alias (se singleton)
// macro di convenienza (se presenti)
```

### Struttura file .cpp

I metodi nel `.cpp` seguono lo stesso ordine delle sezioni del `.h`, con commenti di sezione:

```cpp
// --- Configurazione ---
// --- Controllo runtime ---
// --- Internals ---
```

### Pattern registrazione con struct (DMPOScheduler, ConfigHandler)

Le librerie che richiedono registrazione pre-avvio usano una **struct di configurazione pubblica** il cui ID viene assegnato internamente dalla libreria. Il chiamante passa la struct (non l'ID) ai metodi successivi — l'ID è un dettaglio interno che il main non deve conoscere né manipolare direttamente.

```cpp
// SI
DMPOScheduler::TaskConfig MyTask;
MyTask.Name     = "MY_TASK";
MyTask.PeriodUs = 100000;
Scheduler.AddTask(MyTask);
Scheduler.AddFunction(MyTask, []() { MyLib.Loop(); });   // passa la struct, non MyTask.ID

// NO
Scheduler.AddFunction(MyTask.ID, []() { MyLib.Loop(); }); // espone un dettaglio interno
```

Regola: se un metodo deve riferirsi a un elemento già registrato, riceve la **stessa struct** usata per la registrazione. L'eccezione sono i metodi di controllo runtime (`EnableTask`, `DisableTask`) che operano per nome stringa o sono chiamati da contesti dove la struct non è disponibile.

---

## Commit

- **In inglese.**
- **Il titolo comincia con il tipo**, seguito dall'area toccata:

| Tipo | Quando |
|---|---|
| `FEATURES:` | aggiunta o modifica di funzionalità |
| `BUGFIX:` | correzione di un difetto |
| `DOC:` | solo documentazione (README, CLAUDE.md, CHANGELOG, commenti) |

- Un commit può toccare più tipi: **vale quello più rilevante** (una funzione nuova con il suo README è `FEATURES:`, non `DOC:`).
- **Un commit per argomento.** Se il lavoro tocca più argomenti, si divide in più commit, ordinati in modo che ognuno stia in piedi da solo: prima le dipendenze, poi chi le usa.
- **Subject e description sempre compilati, tutti e due.** Il subject è il titolo; dopo una riga vuota, la description spiega in qualche riga il **perché** (il cosa si legge già nel diff) e le conseguenze per chi usa la libreria, se ce ne sono.

- **Attribuzione senza mail.** Se il commit è scritto con Claude, l'ultima riga è `Co-Authored-By: Claude Opus 5.5`, **senza** l'indirizzo email fra `< >`.

```
FEATURES: I2cBusHandler - add GetWirePort()

Drivers that talk to Wire directly need the same port the bus Loop()
initialized; the pointer was private.

Co-Authored-By: Claude Opus 5.5
```

## Librerie esterne utilizzate

- FreeRTOS (incluso in ESP-IDF)
- ESPAsyncWebServer
- WebSerial
- RTClib (per DS3231)
- NTPClient
- PubSubClient + ArduinoJson (per MQTT)
- ArduinoOTA
- LittleFS
