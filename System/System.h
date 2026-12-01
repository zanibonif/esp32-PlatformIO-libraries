#pragma once

#include <Arduino.h>
#include <sys/time.h>
#include "DateTimeProvider.h"

// ----------------------------
//    Global constant
// ----------------------------

#define INIT 0
#define RUN  1

#define LIBRARIES_VERSION_1            2
#define LIBRARIES_VERSION_2            0
#define LIBRARIES_VERSION_3            0

#define ZERO_TIME                     0

#define SECONDS_TO_MILLISECONDS       1000
#define MILLISECONDS_TO_MICROSECONDS  1000
#define SECONDS_TO_MICROSECONDS       (SECONDS_TO_MILLISECONDS * MILLISECONDS_TO_MICROSECONDS)

// ----------------------------
//    Function declarations
// ----------------------------

String             GetLibrariesVersion ();
void               Hibernate (unsigned long long int HibernationTime);
String             GetWakeUpReason ();
void               SetCpuFrequency (unsigned int CpuFrequency);
unsigned int       GetCpuFrequency ();
void               SetSystemTime (DateTimeProvider& Provider);
unsigned long long GetUptimeUs ();
unsigned long long GetUptimeS ();

// ----------------------------
//    Timer LEDC (PWM)
// ----------------------------

// Risoluzione massima realizzabile alla frequenza data: quella per cui il timer
// LEDC conta ancora 2^bit passi del proprio clock in un periodo. Ritorna 0 se la
// frequenza e' troppo alta per qualunque risoluzione.
//
// Il valore e' un bit sotto la larghezza del timer del SoC, e non e' prudenza
// teorica: alla larghezza piena il duty "sempre acceso" (2^bit) non sta nel
// registro e torna a zero, cioe' il carico si spegne proprio al 100 %. Verificato
// a banco sul driver del motore, dove la pompa si fermava durante le rampe.
uint8_t      GetMaximumLedcResolution (unsigned int FrequencyHz);

// Frequenza effettiva del timer a cui e' collegato il pin, 0 se il pin non e'
// collegato a nessun canale LEDC. Serve a verificare che il canale sia stato
// configurato come richiesto: il core sceglie il timer in base alla coppia
// frequenza/risoluzione, e una frequenza diversa da quella chiesta puo' venire da
// un timer condiviso con qualcun altro.
//
// Non si usa ledcReadFreq() del core perche' ritorna 0 quando il duty e' 0 (la
// deduce da ledcRead), cioe' a carico fermo — che e' quando la verifica serve.
unsigned int GetLedcTimerFrequency (uint8_t Pin);

// ----------------------------
//    Subtraction timers
// ----------------------------

// Decreases the timer by one Loop period, stopping at ZERO_TIME (see "Pattern
// Timer" in CLAUDE.md). Call it once per cycle, at the top of the Loop; the timer
// has expired when it equals ZERO_TIME. To wait N ms: Timer = N.
void DecreaseTimer (unsigned long& Timer, unsigned long ClockTime);

// ----------------------------
//    Safe arithmetic
// ----------------------------

void SafeIncrement (int&           Value, int           Step = 1);
void SafeIncrement (unsigned int&  Value, unsigned int  Step = 1);
void SafeIncrement (long&          Value, long          Step = 1);
void SafeIncrement (unsigned long& Value, unsigned long Step = 1);

void SafeDecrement (int&           Value, int           Step = 1);
void SafeDecrement (unsigned int&  Value, unsigned int  Step = 1);
void SafeDecrement (long&          Value, long          Step = 1);
void SafeDecrement (unsigned long& Value, unsigned long Step = 1);
