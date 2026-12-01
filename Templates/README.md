# Template

Modelli di codice da copiare quando si scrive una libreria nuova. Non sono
librerie: non hanno `library.json`, nessuno li include e nessuno li compila —
per questo i sorgenti hanno estensione `.txt`.

Le convenzioni generali (naming, singleton, timer, Enable/Disable idempotenti,
struttura dei file) stanno in [CLAUDE.md](../CLAUDE.md). Qui c'è il codice già
montato: si copia, si rinomina e si riempie.

## Template disponibili

| Template | Quando usarlo |
|---|---|
| `StateMachineHandler` | Handler che **evolve nel tempo**: qualcosa che si accende o si connette impiegandoci un tempo, una sequenza di configurazione, un'animazione. Quattro stati — due stabili e due di transizione — comandi che depositano richieste, timer per sottrazione. |

## Da scrivere

- Handler semplice senza stati (solo Enable/Disable + Loop), tipo `DigitalSignalHandler`.
- Driver di periferica I2C che si appoggia a `I2cBusHandler`, con presenza e riconnessione.
- Handler con richieste asincrone evase da una `ConfigurationLoop` su task lento, tipo `RadarHandler`.

## StateMachineHandler — le regole

Sono scritte per esteso in testa a `StateMachineHandler.h.txt`. In sintesi:

1. **Lo stato lo scrive solo la `Loop()`.** Il costruttore lo inizializza, la
   `Loop()` lo muove, nessun metodo pubblico lo tocca. Se lo stato può
   cambiarlo chiunque, non si capisce più chi lo ha mosso e quando.
2. **I metodi pubblici depositano richieste**, una per comando, e ogni comando
   cancella quello opposto: non restano pendenti due ordini contrari.
3. **Le richieste si azzerano negli stati stabili**, non appena lette: una
   richiesta è un ordine, non un impulso.
4. **Timer per sottrazione** in testa alla `Loop()`, mai `millis()`.
5. **Ogni `case` guarda prima il comando, poi il timer**: un comando contrario
   interrompe la transizione in corso invece di aspettare che finisca.
6. **L'azione fisica si fa entrando nella transizione**, non uscendone: il
   tempo dello stato di transizione non ritarda l'azione, dice solo quando il
   passaggio può dirsi concluso.
7. **I comandi sono idempotenti per costruzione**: uno stato senza un ramo per
   quella richiesta non fa niente, senza bisogno di guardie.
8. **`GetStateText()`** ha un `case` per stato, il testo è identico al nome
   dell'enum, il `default` restituisce `..._UNKNOWN_STATE`. Un solo `return`
   in fondo: i `case` assegnano una variabile.
9. **Niente `#define` per i default**: sono il valore iniziale dei membri
   (`_StartTime = 500`), modificabili con i `Set*`.

Un effetto utile della forma: i due stati stabili non sono l'uno il contrario
dell'altro. Durante le transizioni `IsRunning()` e `IsStopped()` sono entrambe
false, e "non sta andando" e "è fermo" restano domande distinte — che è quello
che serve a chi deve decidere se può agire.

## Esempio in uso

`HighVoltageDriverHandler` del firmware Nixie (`3_Firmware/lib/`): comanda
l'uscita che accende il convertitore 5 V → 170 V, con i tempi di salita del
boost e di scarica del bus come stati di transizione.
