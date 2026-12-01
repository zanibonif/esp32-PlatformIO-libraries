#include "DS3231_RtcHandler.h"

DS3231_RtcHandler& DS3231_RtcHandler::GetInstance () {
    static DS3231_RtcHandler Instance;
    return Instance;
}
DS3231_RtcHandler& Rtc = DS3231_RtcHandler::GetInstance();

DS3231_RtcHandler::DS3231_RtcHandler () {
    _PresenceSignal.SetName("DS3231 (0x68) available ");
    _PresenceSignal.SetClockTime(_ClockTime);
    _PresenceSignal.SetActivationDelay(_AvailableDelay);
    _PresenceSignal.SetDeactivationDelay(0);
    _PresenceSignal.Enable();
    LOG(INFO, _LogName, "Instance created");
}

// --- Configurazione ---

void DS3231_RtcHandler::SetClockTime (unsigned long ClockTime) {
    _ClockTime = ClockTime;
    _PresenceSignal.SetClockTime(_ClockTime);
}

void DS3231_RtcHandler::SetAvailableDelay (unsigned long Delay) {
    _PresenceSignal.SetActivationDelay(Delay);
}

void DS3231_RtcHandler::SetUnavailableDelay (unsigned long Delay) {
    _PresenceSignal.SetDeactivationDelay(Delay);
}

void DS3231_RtcHandler::SetAvailableCallback (EdgeCallback Callback) {
    _PresenceSignal.SetActivationCallback(Callback);
}

void DS3231_RtcHandler::SetUnavailableCallback (EdgeCallback Callback) {
    _PresenceSignal.SetDeactivationCallback(Callback);
}

// --- Controllo runtime ---

void DS3231_RtcHandler::Enable () {
    if (_Enabled) return;

    _Enabled = true;
    LOG(INFO, _LogName, "Enabled");
}

void DS3231_RtcHandler::Disable () {
    if (!_Enabled) return;

    _Enabled = false;
    LOG(INFO, _LogName, "Disabled");
}

bool DS3231_RtcHandler::IsEnabled () const {
    return _Enabled;
}

bool DS3231_RtcHandler::IsAvailable () const {
    return _PresenceSignal.GetFilteredSignal();
}

bool DS3231_RtcHandler::IsTimeValid () const {
    return _Enabled && _CachedEpoch != 0;
}

// Only stores the request: the write happens in the Loop, in the same task as the
// readings, so all the traffic towards the module goes through a single point.
// Cost: the time is written at the next cycle, i.e. at most one Loop period late.
void DS3231_RtcHandler::SetDateTime (uint16_t Year, uint8_t Month, uint8_t Day, uint8_t Hour, uint8_t Minute, uint8_t Second) {
    if (!_Enabled || !IsAvailable()) {
        LOG(WARNING, _LogName, "SetDateTime ignored: RTC not available");
        return;
    }

    DateTime Requested(Year, Month, Day, Hour, Minute, Second);
    if (!Requested.isValid()) {
        LOG(WARNING, _LogName, "SetDateTime ignored: invalid date/time");
        return;
    }

    taskENTER_CRITICAL(&_RequestLock);
    _RequestedEpoch  = Requested.unixtime();
    _DateTimeRequest = true;
    taskEXIT_CRITICAL(&_RequestLock);
}

// --- Metodi principali ---

// Non bloccante: legge la cache aggiornata dalla Loop (epoch 0 = nessuna lettura valida)
DateTime DS3231_RtcHandler::GetDateTime () {
    if (!_Enabled) return DateTime(static_cast<uint32_t>(0));
    return DateTime(static_cast<uint32_t>(_CachedEpoch));
}

unsigned long DS3231_RtcHandler::GetEpochTime () {
    return static_cast<unsigned long>(_CachedEpoch);
}

// Non bloccante: formatta la cache aggiornata dalla Loop
String DS3231_RtcHandler::GetFormattedTime (const String& Format) {
    if (!_Enabled) return "RTC Disabled";

    uint32_t Epoch = _CachedEpoch;
    if (Epoch == 0) return "";

    DateTime Now(Epoch);

    char Buffer[64];
    struct tm TimeInfo;
    TimeInfo.tm_year = Now.year() - 1900;
    TimeInfo.tm_mon  = Now.month() - 1;
    TimeInfo.tm_mday = Now.day();
    TimeInfo.tm_hour = Now.hour();
    TimeInfo.tm_min  = Now.minute();
    TimeInfo.tm_sec  = Now.second();

    strftime(Buffer, sizeof(Buffer), Format.c_str(), &TimeInfo);

    return String(Buffer);
}

// --- Chiamato ciclicamente ---

void DS3231_RtcHandler::Loop () {
    if (!_Enabled) return;

    bool TransactionOk = false;

    if (_PresenceSignal.GetFilteredSignal()) {
        // Modulo presente: la disponibilita' si deduce dall'esito delle transazioni
        // vere, senza aggiungere traffico sul bus. Niente sondaggi in questo ramo.
        if (_Initialized) _WriteRequestedTime();
        TransactionOk = _Initialized ? _ReadDateTime() : _InitializeChip();
    } else {
        // Modulo assente: si sonda a intervalli per accorgersi che e' tornato. Fra un
        // sondaggio e l'altro si tiene l'ultimo esito, altrimenti il segnale non
        // raggiungerebbe mai il ritardo di attivazione.
        _Initialized = false;
        _CachedEpoch = 0;

        if (_ProbeTimer > _ClockTime) {
            _ProbeTimer = _ProbeTimer - _ClockTime;
        } else {
            _ProbeTimer  = _ProbeInterval;
            _LastProbeOk = I2cBus.Probe(_I2cAddress);
        }
        TransactionOk = _LastProbeOk;
    }

    _PresenceSignal.Update(TransactionOk);
}

// --- Internals ---

bool DS3231_RtcHandler::_InitializeChip () {
    if (!I2cBus.TakeBus()) return true;   // bus occupato: non e' un'assenza, si riprova

    bool BeginOk = _Rtc.begin();
    if (BeginOk && _Rtc.lostPower()) {
        LOG(WARNING, _LogName, "RTC lost power, setting to compile time");
        _Rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    I2cBus.GiveBus();

    if (!BeginOk) {
        LOG(ERROR, _LogName, "DS3231 begin failed");
        return false;
    }

    _Initialized = true;
    LOG(INFO, _LogName, "RTC initialized");
    return true;
}

bool DS3231_RtcHandler::_ReadDateTime () {
    if (!I2cBus.TakeBus()) return true;   // bus occupato: la cache resta l'ultima valida

    DateTime Now = _Rtc.now();
    I2cBus.GiveBus();

    bool Valid   = Now.isValid();
    _CachedEpoch = Valid ? Now.unixtime() : 0;
    return Valid;
}

void DS3231_RtcHandler::_WriteRequestedTime () {
    if (!_DateTimeRequest) return;
    if (!I2cBus.TakeBus()) return;   // bus busy: the request stays pending

    taskENTER_CRITICAL(&_RequestLock);
    uint32_t Epoch   = _RequestedEpoch;
    _DateTimeRequest = false;
    taskEXIT_CRITICAL(&_RequestLock);

    DateTime Requested(Epoch);
    _Rtc.adjust(Requested);
    I2cBus.GiveBus();

    char Buffer[32];
    snprintf(Buffer, sizeof(Buffer), "%02u/%02u/%04u %02u:%02u:%02u", Requested.day(), Requested.month(), Requested.year(), Requested.hour(), Requested.minute(), Requested.second());
    LOG(INFO, _LogName, "RTC time set to " + String(Buffer));
}
