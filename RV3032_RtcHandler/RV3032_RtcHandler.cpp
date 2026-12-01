#include "RV3032_RtcHandler.h"

RV3032_RtcHandler& RV3032_RtcHandler::GetInstance () {
    static RV3032_RtcHandler Instance;
    return Instance;
}
RV3032_RtcHandler& Rtc = RV3032_RtcHandler::GetInstance();

RV3032_RtcHandler::RV3032_RtcHandler () {
    _PresenceSignal.SetName("RV-3032 (0x51) available ");
    _PresenceSignal.SetClockTime(_ClockTime);
    _PresenceSignal.SetActivationDelay(_AvailableDelay);
    _PresenceSignal.SetDeactivationDelay(0);
    _PresenceSignal.Enable();
    LOG(INFO, _LogName, "Instance created");
}

// --- Configuration ---

void RV3032_RtcHandler::SetClockTime (unsigned long ClockTime) {
    _ClockTime = ClockTime;
    _PresenceSignal.SetClockTime(_ClockTime);
}

void RV3032_RtcHandler::SetBackupSwitchoverMode (RV3032BackupSwitchoverMode Mode) {
    _BackupSwitchoverMode = Mode;
}

void RV3032_RtcHandler::EnableClockOutput () {
    _ClockOutputEnabled = true;
}

void RV3032_RtcHandler::DisableClockOutput () {
    _ClockOutputEnabled = false;
}

void RV3032_RtcHandler::SetAvailableDelay (unsigned long Delay) {
    _PresenceSignal.SetActivationDelay(Delay);
}

void RV3032_RtcHandler::SetUnavailableDelay (unsigned long Delay) {
    _PresenceSignal.SetDeactivationDelay(Delay);
}

void RV3032_RtcHandler::SetAvailableCallback (EdgeCallback Callback) {
    _PresenceSignal.SetActivationCallback(Callback);
}

void RV3032_RtcHandler::SetUnavailableCallback (EdgeCallback Callback) {
    _PresenceSignal.SetDeactivationCallback(Callback);
}

// --- Runtime control ---

void RV3032_RtcHandler::Enable () {
    if (_Enabled) return;

    _Enabled = true;
    LOG(INFO, _LogName, "Enabled");
}

void RV3032_RtcHandler::Disable () {
    if (!_Enabled) return;

    _Enabled = false;
    LOG(INFO, _LogName, "Disabled");
}

bool RV3032_RtcHandler::IsEnabled () const {
    return _Enabled;
}

bool RV3032_RtcHandler::IsAvailable () const {
    return _PresenceSignal.GetFilteredSignal();
}

bool RV3032_RtcHandler::IsTimeValid () const {
    return _Enabled && _CachedEpoch != 0;
}

bool RV3032_RtcHandler::IsConfigured () const {
    return _Configured;
}

RV3032State RV3032_RtcHandler::GetState () const {
    return _State;
}

const char* RV3032_RtcHandler::GetStateText () const {
    const char* Text;
    switch (_State) {
        case RV3032_ABSENT:                   Text = "RV3032_ABSENT";                   break;
        case RV3032_WAITING_EEPROM_READY:     Text = "RV3032_WAITING_EEPROM_READY";     break;
        case RV3032_CHECKING_CONFIGURATION:   Text = "RV3032_CHECKING_CONFIGURATION";   break;
        case RV3032_STARTING_EEPROM_WRITE:    Text = "RV3032_STARTING_EEPROM_WRITE";    break;
        case RV3032_WRITING_EEPROM:           Text = "RV3032_WRITING_EEPROM";           break;
        case RV3032_REFRESHING_CONFIGURATION: Text = "RV3032_REFRESHING_CONFIGURATION"; break;
        case RV3032_RUNNING:                  Text = "RV3032_RUNNING";                  break;
        default:                              Text = "RV3032_UNKNOWN_STATE";            break;
    }
    return Text;
}

// Only stores the request: the write happens in the Loop, in the same task as the
// readings. Cost: the time is written at most one Loop period late. Unlike the
// DS3231, a valid time is NOT required: SetDateTime is precisely the way out of
// PORF/VLF.
void RV3032_RtcHandler::SetDateTime (uint16_t Year, uint8_t Month, uint8_t Day, uint8_t Hour, uint8_t Minute, uint8_t Second) {
    DateTime Requested(Year, Month, Day, Hour, Minute, Second);
    bool     InChipRange = Year >= 2000 && Year <= 2099 && Requested.isValid();

    if (!_Enabled || !IsAvailable()) {
        LOG(WARNING, _LogName, "SetDateTime ignored: RTC not available");
    } else if (!InChipRange) {
        LOG(WARNING, _LogName, "SetDateTime ignored: invalid date/time (chip range 2000-2099)");
    } else {
        taskENTER_CRITICAL(&_RequestLock);
        _RequestedEpoch  = Requested.unixtime();
        _DateTimeRequest = true;
        taskEXIT_CRITICAL(&_RequestLock);
    }
}

// --- Main methods ---

// Non-blocking: reads the cache updated by the Loop (epoch 0 = no valid time)
DateTime RV3032_RtcHandler::GetDateTime () {
    uint32_t Epoch = _Enabled ? static_cast<uint32_t>(_CachedEpoch) : 0;
    return DateTime(Epoch);
}

unsigned long RV3032_RtcHandler::GetEpochTime () {
    return static_cast<unsigned long>(_CachedEpoch);
}

// Non-blocking: formats the cache updated by the Loop. Empty string when the cache
// holds no valid time (the Logger then prints without a timestamp).
String RV3032_RtcHandler::GetFormattedTime (const String& Format) {
    String   Text  = _Enabled ? "" : "RTC Disabled";
    uint32_t Epoch = _CachedEpoch;

    if (_Enabled && Epoch != 0) {
        DateTime Now(Epoch);

        char Buffer[64];
        struct tm TimeInfo = {};
        TimeInfo.tm_year = Now.year() - 1900;
        TimeInfo.tm_mon  = Now.month() - 1;
        TimeInfo.tm_mday = Now.day();
        TimeInfo.tm_hour = Now.hour();
        TimeInfo.tm_min  = Now.minute();
        TimeInfo.tm_sec  = Now.second();

        strftime(Buffer, sizeof(Buffer), Format.c_str(), &TimeInfo);
        Text = String(Buffer);
    }

    return Text;
}

uint8_t RV3032_RtcHandler::GetHundredths () const {
    return _CachedHundredths;
}

float RV3032_RtcHandler::GetTemperature () const {
    return _CachedTemperature;
}

// --- Called cyclically ---

void RV3032_RtcHandler::Loop () {
    DecreaseTimer(_WaitTimer,          _ClockTime);
    DecreaseTimer(_EepromTimeoutTimer, _ClockTime);

    if (!_Enabled) {
        if (_State != RV3032_ABSENT) _EnterAbsent();
    } else if (_PresenceSignal.GetFilteredSignal()) {
        _LoopPresent();
    } else {
        _LoopAbsent();
    }
}

// --- Internals: the two Loop branches ---

// Chip present: availability is inferred from the outcome of the real
// transactions. The mutex is held for the whole step, which may be made of several
// transactions (e.g. writing the time and clearing the flags). With the bus busy
// the cycle is skipped without updating the signal: it says nothing about the
// chip, so it is retried at the next cycle.
void RV3032_RtcHandler::_LoopPresent () {
    if (I2cBus.TakeBus()) {
        if (_State == RV3032_ABSENT) {
            // Just detected (or plugged back in): start again from the EEPROM wait.
            // After a POR the chip copies the EEPROM into RAM for ~66 ms (§4.6.1).
            _Configured         = false;
            _EepromTimeoutTimer = _EepromTimeout;
            _State              = RV3032_WAITING_EEPROM_READY;
        }

        bool TransactionOk;
        switch (_State) {
            case RV3032_WAITING_EEPROM_READY:     TransactionOk = _WaitEepromReady();                   break;
            case RV3032_CHECKING_CONFIGURATION:   TransactionOk = _CheckConfiguration();                break;
            case RV3032_STARTING_EEPROM_WRITE:    TransactionOk = _StartEepromWrite();                  break;
            case RV3032_WRITING_EEPROM:           TransactionOk = _WaitEepromWrite();                   break;
            case RV3032_REFRESHING_CONFIGURATION: TransactionOk = _WaitConfigurationRefresh();          break;
            case RV3032_RUNNING:                  TransactionOk = _WriteRequestedTime() && _ReadTime(); break;
            default:                              TransactionOk = true;                                 break;
        }

        I2cBus.GiveBus();
        _PresenceSignal.Update(TransactionOk);
    }
}

// Chip absent: probe at intervals to notice when it comes back. Between two probes
// the last outcome is kept, otherwise the signal would never reach its activation
// delay.
void RV3032_RtcHandler::_LoopAbsent () {
    if (_State != RV3032_ABSENT) _EnterAbsent();

    DecreaseTimer(_ProbeTimer, _ClockTime);
    if (_ProbeTimer == ZERO_TIME) {
        _ProbeTimer  = _ProbeInterval;
        _LastProbeOk = I2cBus.Probe(_I2cAddress);
    }

    _PresenceSignal.Update(_LastProbeOk);
}

// --- Internals: state machine ---
//
// Each step returns the outcome of its own transactions, which feeds the presence
// signal. A step that is only waiting for a timer does not transact and returns
// true.

bool RV3032_RtcHandler::_WaitEepromReady () {
    uint8_t TemperatureLsb = 0;
    bool    TransactionOk  = _ReadRegister(REGISTER_TEMPERATURE_LSB, TemperatureLsb);

    if (TransactionOk && (TemperatureLsb & TEMPERATURE_EEPROM_BUSY)) {
        if (_EepromTimedOut()) _AbortConfiguration("EEPROM still busy after power on");
    } else if (TransactionOk) {
        _State = RV3032_CHECKING_CONFIGURATION;
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_CheckConfiguration () {
    uint8_t Control1      = 0;
    uint8_t Pmu           = 0;
    bool    TransactionOk = _ReadRegister(REGISTER_CONTROL_1, Control1) && _ReadRegister(REGISTER_EEPROM_PMU, Pmu);

    // EERD left at 1 by an interrupted procedure (chip unplugged or library
    // disabled halfway through a write): automatic refresh is turned back on.
    if (TransactionOk && (Control1 & CONTROL_1_EEPROM_REFRESH_OFF)) {
        Control1      = Control1 & ~CONTROL_1_EEPROM_REFRESH_OFF;
        TransactionOk = _WriteRegister(REGISTER_CONTROL_1, Control1 | CONTROL_1_MUST_BE_ONE);
    }

    if (TransactionOk) {
        uint8_t Desired = _DesiredPmu();

        if ((Pmu & PMU_IMPLEMENTED_BITS) == Desired) {
            _Configured = true;
            _State      = RV3032_RUNNING;
            LOG(INFO, _LogName, "Configuration OK (C0h = 0x" + String(Pmu, HEX) + ")");
        } else {
            LOG(WARNING, _LogName, "C0h = 0x" + String(Pmu, HEX) + " instead of 0x" + String(Desired, HEX) + ": writing EEPROM");

            // §4.6.5 and §4.6.7: automatic refresh disabled before accessing the
            // EEPROM, then the next state waits for EEbusy = 0.
            TransactionOk = _WriteRegister(REGISTER_CONTROL_1, Control1 | CONTROL_1_EEPROM_REFRESH_OFF | CONTROL_1_MUST_BE_ONE);
            if (TransactionOk) {
                _EepromTimeoutTimer = _EepromTimeout;
                _State              = RV3032_STARTING_EEPROM_WRITE;
            }
        }
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_StartEepromWrite () {
    uint8_t TemperatureLsb = 0;
    bool    TransactionOk  = _ReadRegister(REGISTER_TEMPERATURE_LSB, TemperatureLsb);

    if (TransactionOk && (TemperatureLsb & TEMPERATURE_EEPROM_BUSY)) {
        if (_EepromTimedOut()) _AbortConfiguration("EEPROM busy before write");
    } else if (TransactionOk) {
        uint8_t Desired = _DesiredPmu();

        // §3.20.1: "To read/write from/to the EEPROM, the user has to disable the
        // Backup Switchover function by setting the BSM field to 00 or 11". This is
        // done ONLY in the RAM mirror; then the final value is written straight into
        // the EEPROM byte with the single-byte write command (21h) instead of
        // copying the RAM with Update (11h). This way switchover is disabled during
        // the write and the EEPROM still ends up with the desired BSM. The following
        // Refresh makes it active.
        // NOTE: this is our reading of the manual, which refers to a routine (§4.6.9)
        // that is not there: to be verified on the bench.
        //
        // EE Address, EE Data and EE Command are consecutive (3Dh-3Fh): one transaction.
        uint8_t Command[3] = { REGISTER_EEPROM_PMU, Desired, EEPROM_COMMAND_WRITE_ONE_BYTE };
        TransactionOk      = _WriteRegister(REGISTER_EEPROM_PMU, Desired & ~PMU_BACKUP_SWITCHOVER_MASK) && _WriteRegisters(REGISTER_EEPROM_ADDRESS, Command, sizeof(Command));

        if (TransactionOk) {
            _WaitTimer          = _EepromWriteWait;
            _EepromTimeoutTimer = _EepromTimeout;
            _State              = RV3032_WRITING_EEPROM;
        }
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_WaitEepromWrite () {
    bool TransactionOk = true;

    // §4.6.7: 10 ms after the write before looking at EEbusy
    if (_WaitTimer == ZERO_TIME) {
        uint8_t TemperatureLsb = 0;
        TransactionOk          = _ReadRegister(REGISTER_TEMPERATURE_LSB, TemperatureLsb);

        if (TransactionOk && (TemperatureLsb & TEMPERATURE_EEPROM_BUSY)) {
            if (_EepromTimedOut()) _AbortConfiguration("EEPROM write did not finish");
        } else if (TransactionOk && (TemperatureLsb & TEMPERATURE_EEPROM_FAILED)) {
            // §4.6.8: EEF stays at 1 until 0 is written. The other writable bits
            // (CLKF, BSF) are written back as read.
            _WriteRegister(REGISTER_TEMPERATURE_LSB, TemperatureLsb & ~TEMPERATURE_EEPROM_FAILED);
            _AbortConfiguration("EEPROM write failed (EEF, VDD dropped below 1.5 V)");
        } else if (TransactionOk) {
            // §4.6.4: Refresh EEPROM -> RAM, activates the BSM just written
            TransactionOk = _WriteRegister(REGISTER_EEPROM_COMMAND, EEPROM_COMMAND_REFRESH_ALL);
            if (TransactionOk) {
                _WaitTimer          = _EepromReadWait;
                _EepromTimeoutTimer = _EepromTimeout;
                _State              = RV3032_REFRESHING_CONFIGURATION;
            }
        }
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_WaitConfigurationRefresh () {
    bool TransactionOk = true;

    // §4.6.7: 1 ms after the command before looking at EEbusy
    if (_WaitTimer == ZERO_TIME) {
        uint8_t TemperatureLsb = 0;
        TransactionOk          = _ReadRegister(REGISTER_TEMPERATURE_LSB, TemperatureLsb);

        if (TransactionOk && (TemperatureLsb & TEMPERATURE_EEPROM_BUSY)) {
            if (_EepromTimedOut()) _AbortConfiguration("EEPROM refresh did not finish");
        } else if (TransactionOk) {
            // End of the access: automatic refresh back on (EERD = 0) and C0h read
            // again for verification. The three transactions run in sequence: the
            // write uses the Control1 just read.
            uint8_t Control1 = 0;
            uint8_t Pmu      = 0;
            TransactionOk    = _ReadRegister(REGISTER_CONTROL_1, Control1) && _WriteRegister(REGISTER_CONTROL_1, (Control1 & ~CONTROL_1_EEPROM_REFRESH_OFF) | CONTROL_1_MUST_BE_ONE) && _ReadRegister(REGISTER_EEPROM_PMU, Pmu);

            if (TransactionOk) {
                uint8_t Desired = _DesiredPmu();
                _Configured     = (Pmu & PMU_IMPLEMENTED_BITS) == Desired;
                _State          = RV3032_RUNNING;

                if (_Configured) {
                    LOG(INFO, _LogName, "EEPROM configuration written (C0h = 0x" + String(Pmu, HEX) + ")");
                } else {
                    LOG(ERROR, _LogName, "EEPROM configuration not applied: C0h = 0x" + String(Pmu, HEX) + " instead of 0x" + String(Desired, HEX));
                }
            }
        }
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_WriteRequestedTime () {
    bool TransactionOk = true;

    if (_DateTimeRequest) {
        taskENTER_CRITICAL(&_RequestLock);
        uint32_t Epoch   = _RequestedEpoch;
        _DateTimeRequest = false;
        taskEXIT_CRITICAL(&_RequestLock);

        DateTime Requested(Epoch);

        // §4.5: Seconds to Year in a single transaction. Writing Seconds clears the
        // hundredths and resynchronises the prescaler (§4.5.1). For the chip the
        // weekday is a free 0-6 counter (§3.4): the RTClib convention is used,
        // 0 = Sunday.
        uint8_t Buffer[7];
        Buffer[0] = _BinaryToBcd(Requested.second());
        Buffer[1] = _BinaryToBcd(Requested.minute());
        Buffer[2] = _BinaryToBcd(Requested.hour());
        Buffer[3] = Requested.dayOfTheWeek();
        Buffer[4] = _BinaryToBcd(Requested.day());
        Buffer[5] = _BinaryToBcd(Requested.month());
        Buffer[6] = _BinaryToBcd(Requested.year() - 2000);

        // §3.7: PORF and VLF stay at 1 until 0 is written. They are cleared right
        // after the time, and only if the time was written (&& keeps them in order).
        uint8_t Status = 0;
        TransactionOk  = _WriteRegisters(REGISTER_SECONDS, Buffer, sizeof(Buffer)) && _ReadRegister(REGISTER_STATUS, Status) && _WriteRegister(REGISTER_STATUS, Status & ~(STATUS_POWER_ON_RESET_FLAG | STATUS_VOLTAGE_LOW_FLAG));

        if (TransactionOk) {
            char Text[32];
            snprintf(Text, sizeof(Text), "%02u/%02u/%04u %02u:%02u:%02u", Requested.day(), Requested.month(), Requested.year(), Requested.hour(), Requested.minute(), Requested.second());
            LOG(INFO, _LogName, "RTC time set to " + String(Text));
        } else {
            LOG(ERROR, _LogName, "SetDateTime failed: transaction not acknowledged");
        }
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_ReadTime () {
    // A single read from 00h to 0Fh: hundredths, time and date (§4.5 wants a single
    // transaction), Status with PORF/VLF, temperature with EEbusy/BSF.
    //
    // The buffer starts at zero: if the read fails, the result is an invalid date
    // (day and month 0), and DateTime is built once without assignments (RTClib
    // declares the copy constructor but not operator=).
    uint8_t  Buffer[16]    = {};
    bool     TransactionOk = _ReadRegisters(REGISTER_HUNDREDTHS, Buffer, sizeof(Buffer));
    DateTime Now(2000 + _BcdToBinary(Buffer[7]), _BcdToBinary(Buffer[6] & 0x1F), _BcdToBinary(Buffer[5] & 0x3F), _BcdToBinary(Buffer[3] & 0x3F), _BcdToBinary(Buffer[2] & 0x7F), _BcdToBinary(Buffer[1] & 0x7F));

    // After a 950 ms timeout the chip answers FFh everywhere (§4.5.2): an invalid
    // date counts as a failed transaction.
    TransactionOk = TransactionOk && Now.isValid();

    if (TransactionOk) {
        uint8_t Status         = Buffer[REGISTER_STATUS];
        uint8_t TemperatureLsb = Buffer[REGISTER_TEMPERATURE_LSB];

        bool TimeValid = (Status & (STATUS_POWER_ON_RESET_FLAG | STATUS_VOLTAGE_LOW_FLAG)) == 0;
        if (!_TimeValidityKnown || TimeValid != _TimeValid) {
            if (TimeValid) {
                LOG(INFO, _LogName, "Time valid");
            } else {
                LOG(WARNING, _LogName, String("Time not valid (") + ((Status & STATUS_POWER_ON_RESET_FLAG) ? "PORF" : "VLF") + "): waiting for SetDateTime");
            }
            _TimeValid         = TimeValid;
            _TimeValidityKnown = true;
        }

        // §4.2: BSF = 1 means that since it was last cleared the chip switched to
        // VBACKUP, i.e. the battery kept the time while VDD was missing. It is
        // reported and cleared (only possible in VDD state, which is where we are).
        if (TemperatureLsb & TEMPERATURE_BACKUP_SWITCHED) {
            LOG(INFO, _LogName, "Backup switchover occurred: time kept by the battery");
            _WriteRegister(REGISTER_TEMPERATURE_LSB, TemperatureLsb & ~TEMPERATURE_BACKUP_SWITCHED);
        }

        // §3.8: the temperature registers are not frozen during the read; the value
        // is consistent right after the 1 Hz tick. So it is updated only when the
        // seconds changed since the previous read.
        if (Buffer[1] != _PreviousSecondsRegister) {
            int16_t Raw              = static_cast<int16_t>((static_cast<uint16_t>(Buffer[15]) << 8) | (TemperatureLsb & 0xF0));
            _CachedTemperature       = Raw / 256.0f;   // TEMP[11:0] / 16, with TEMP already shifted by 4 bits
            _PreviousSecondsRegister = Buffer[1];
        }

        _CachedHundredths = _BcdToBinary(Buffer[0]);
        _CachedEpoch      = TimeValid ? Now.unixtime() : 0;
    } else {
        _CachedEpoch = 0;
    }

    return TransactionOk;
}

// --- Internals: support ---

void RV3032_RtcHandler::_EnterAbsent () {
    if (_DateTimeRequest) {
        LOG(WARNING, _LogName, "SetDateTime dropped: RTC lost before writing");
        _DateTimeRequest = false;
    }
    _State                   = RV3032_ABSENT;
    _Configured              = false;
    _TimeValid               = false;
    _TimeValidityKnown       = false;
    _CachedEpoch             = 0;
    _PreviousSecondsRegister = 0xFF;
}

// The configuration did not succeed: try to restore the automatic refresh and move
// on to reading the time anyway, which works without it. It is retried at the next
// chip detection (or at the next boot), not in a loop, so as not to hammer the
// EEPROM.
void RV3032_RtcHandler::_AbortConfiguration (const char* Reason) {
    LOG(ERROR, _LogName, String("Configuration aborted: ") + Reason);

    uint8_t Control1 = 0;
    if (_ReadRegister(REGISTER_CONTROL_1, Control1)) {
        _WriteRegister(REGISTER_CONTROL_1, (Control1 & ~CONTROL_1_EEPROM_REFRESH_OFF) | CONTROL_1_MUST_BE_ONE);
    }

    _Configured = false;
    _State      = RV3032_RUNNING;
}

bool RV3032_RtcHandler::_EepromTimedOut () {
    return _EepromTimeoutTimer == ZERO_TIME;
}

// C0h: NCLKE in bit 6, BSM in bits 5:4, TCR and TCM at 00 (trickle charger off)
uint8_t RV3032_RtcHandler::_DesiredPmu () const {
    uint8_t Pmu = static_cast<uint8_t>(_BackupSwitchoverMode) << 4;
    if (!_ClockOutputEnabled) Pmu |= PMU_CLOCK_OUTPUT_DISABLED;
    return Pmu;
}

// --- Internals: register access ---

bool RV3032_RtcHandler::_ReadRegisters (uint8_t FirstRegister, uint8_t* Buffer, uint8_t Count) {
    bool TransactionOk = I2cBus.IsReady();

    if (TransactionOk) {
        TwoWire& Port = I2cBus.GetWirePort();
        Port.beginTransmission(_I2cAddress);
        Port.write(FirstRegister);

        // Repeated start: register address and read in the same transaction
        TransactionOk = Port.endTransmission(false) == 0 && Port.requestFrom(_I2cAddress, Count) == Count;
        if (TransactionOk) {
            for (uint8_t Index = 0; Index < Count; Index++) Buffer[Index] = Port.read();
        }
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_WriteRegisters (uint8_t FirstRegister, const uint8_t* Buffer, uint8_t Count) {
    bool TransactionOk = I2cBus.IsReady();

    if (TransactionOk) {
        TwoWire& Port = I2cBus.GetWirePort();
        Port.beginTransmission(_I2cAddress);
        Port.write(FirstRegister);
        Port.write(Buffer, Count);
        TransactionOk = Port.endTransmission() == 0;
    }

    return TransactionOk;
}

bool RV3032_RtcHandler::_ReadRegister (uint8_t Register, uint8_t& Value) {
    return _ReadRegisters(Register, &Value, 1);
}

bool RV3032_RtcHandler::_WriteRegister (uint8_t Register, uint8_t Value) {
    return _WriteRegisters(Register, &Value, 1);
}

uint8_t RV3032_RtcHandler::_BcdToBinary (uint8_t Value) {
    return (Value >> 4) * 10 + (Value & 0x0F);
}

uint8_t RV3032_RtcHandler::_BinaryToBcd (uint8_t Value) {
    return ((Value / 10) << 4) | (Value % 10);
}
