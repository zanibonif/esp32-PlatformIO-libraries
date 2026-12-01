#pragma once

// Read/write access to the Micro Crystal RV-3032-C7 RTC over I2C. Implements
// DateTimeProvider and has the same public interface as DS3231_RtcHandler (same
// alias Rtc), so a project switches from one to the other by changing the include.
//
// Reference: RV-3032-C7 Application Manual, Rev. 1.1 (August 2020). The sections
// quoted in the comments (§x.y) belong to that document.
//
// PRESENCE — as in the DS3231: while the chip is present, presence is inferred
// from the outcome of the real transactions; while it is absent, the address is
// probed at intervals. The two branches exclude each other (see I2cBusHandler.h
// for the reason).
//
// CONFIGURATION — every time the chip is detected, the Loop compares the EEPROM
// PMU register (C0h) with the desired one and writes it to EEPROM only if it
// differs. Factory value is BSM = 00, i.e. switchover disabled (§3.20.1): without
// this write the backup battery would never be used. It is written once in the
// life of the board, so the EEPROM does not wear out.
//
// VALID TIME — IsAvailable() tells whether the chip answers, IsTimeValid() whether
// the time it holds can be trusted. With PORF or VLF set (§3.7) it cannot: the
// cache stays empty until someone calls SetDateTime, which also clears both flags.
//
// I2C TRAFFIC — only inside Loop() (slow task). Getters read a cache and never
// block; SetDateTime stores a request that the Loop carries out.
//
// TIMING — the EEPROM waits (66 ms after POR, 10 ms after a write) are subtraction
// timers: the library works with any Loop period, even shorter than the waits.
//
// NOT HANDLED (v1): trickle charger (TCM always 00: with a primary cell a wrong
// value would charge it), alarms, countdown, periodic interrupt, EVI and time
// stamps, password, user EEPROM, CLKOUT frequency, OFFSET calibration.

#include <Arduino.h>
#include <RTClib.h>   // only for the DateTime class: RTClib has no RV-3032 driver
#include <System.h>   // ZERO_TIME, DecreaseTimer
#include "LoggerHandler.h"
#include "DateTimeProvider.h"
#include "DigitalSignalHandler.h"
#include "I2cBusHandler.h"

// BSM field of register C0h (§3.20.1, §4.2). Values are those of bits 5:4.
enum RV3032BackupSwitchoverMode {
    RV3032_BACKUP_SWITCHOVER_DISABLED = 0b00,   // no battery: VBACKUP tied to VSS through 10 kOhm (§4.2.1)
    RV3032_BACKUP_SWITCHOVER_DIRECT   = 0b01,   // DSM: switches to VBACKUP when VDD < VBACKUP (§4.2.2)
    RV3032_BACKUP_SWITCHOVER_LEVEL    = 0b10    // LSM: switches to VBACKUP when VDD < 2.0 V and VBACKUP > 2.0 V (§4.2.3)
};

enum RV3032State {
    RV3032_ABSENT,                    // chip not detected
    RV3032_WAITING_EEPROM_READY,      // after POR the EEPROM is copied into RAM (~66 ms, §4.6.1)
    RV3032_CHECKING_CONFIGURATION,    // C0h compared with the desired configuration
    RV3032_STARTING_EEPROM_WRITE,     // automatic refresh disabled, waiting for EEbusy = 0
    RV3032_WRITING_EEPROM,            // C0h byte being written to EEPROM (~4.8 ms, §4.6.5)
    RV3032_REFRESHING_CONFIGURATION,  // EEPROM -> RAM, then verification
    RV3032_RUNNING                    // cyclic time reading
};

class RV3032_RtcHandler : public DateTimeProvider {
public:
    static RV3032_RtcHandler& GetInstance ();
    RV3032_RtcHandler (const RV3032_RtcHandler&)            = delete;
    RV3032_RtcHandler& operator= (const RV3032_RtcHandler&) = delete;

    // Configuration (setup). The three chip settings apply at the next detection:
    // set them before Enable().
    void SetClockTime            (unsigned long ClockTime);   // Loop period, ms
    void SetBackupSwitchoverMode (RV3032BackupSwitchoverMode Mode);   // default LEVEL
    void EnableClockOutput       ();                          // CLKOUT active (NCLKE = 0)
    void DisableClockOutput      ();                          // CLKOUT low    (NCLKE = 1), default: saves ~1 uA

    // Availability signal configuration
    void SetAvailableDelay      (unsigned long Delay);
    void SetUnavailableDelay    (unsigned long Delay);
    void SetAvailableCallback   (EdgeCallback Callback);
    void SetUnavailableCallback (EdgeCallback Callback);

    // Runtime control
    void        Enable       ();
    void        Disable      ();
    bool        IsEnabled    () const;
    bool        IsAvailable  () const;   // the chip answers on the bus
    bool        IsTimeValid  () const;   // the cache holds a trustworthy time (no PORF/VLF)
    bool        IsConfigured () const;   // C0h verified equal to the desired configuration
    RV3032State GetState     () const;
    const char* GetStateText () const;

    // Stores the request: the Loop writes it at the next cycle and clears PORF and
    // VLF. Rejected (with a WARNING) if the chip is not available or the date is
    // outside the 2000-2099 range handled by the chip (§3.4).
    void SetDateTime (uint16_t Year, uint8_t Month, uint8_t Day, uint8_t Hour, uint8_t Minute, uint8_t Second);

    // Main methods (non-blocking: they read the cache updated by the Loop)
    DateTime      GetDateTime      ();
    String        GetFormattedTime (const String& Format = "%d/%m/%Y %H:%M:%S") override;
    unsigned long GetEpochTime     () override;
    uint8_t       GetHundredths    () const;   // hundredths at the last reading (0-99)
    float         GetTemperature   () const;   // degrees C, NAN until a reading is available

    // Called cyclically (slow task, after I2cBus.Loop())
    void Loop ();

private:
    RV3032_RtcHandler ();

    // Map of the registers in use (§3.2)
    enum Register : uint8_t {
        REGISTER_HUNDREDTHS      = 0x00,
        REGISTER_SECONDS         = 0x01,
        REGISTER_STATUS          = 0x0D,
        REGISTER_TEMPERATURE_LSB = 0x0E,
        REGISTER_CONTROL_1       = 0x10,
        REGISTER_EEPROM_ADDRESS  = 0x3D,   // followed by EE Data (3Eh) and EE Command (3Fh)
        REGISTER_EEPROM_COMMAND  = 0x3F,
        REGISTER_EEPROM_PMU      = 0xC0
    };

    // Bits of the registers in use
    enum RegisterBit : uint8_t {
        STATUS_VOLTAGE_LOW_FLAG       = 0x01,   // 0Dh VLF
        STATUS_POWER_ON_RESET_FLAG    = 0x02,   // 0Dh PORF
        TEMPERATURE_BACKUP_SWITCHED   = 0x01,   // 0Eh BSF
        TEMPERATURE_EEPROM_BUSY       = 0x04,   // 0Eh EEbusy
        TEMPERATURE_EEPROM_FAILED     = 0x08,   // 0Eh EEF
        CONTROL_1_EEPROM_REFRESH_OFF  = 0x04,   // 10h EERD
        CONTROL_1_MUST_BE_ONE         = 0x20,   // 10h bit 5: "Not used, but must be set to 1" (§3.9)
        PMU_CLOCK_OUTPUT_DISABLED     = 0x40,   // C0h NCLKE
        PMU_BACKUP_SWITCHOVER_MASK    = 0x30,   // C0h BSM
        PMU_IMPLEMENTED_BITS          = 0x7F    // C0h bit 7 not implemented
    };

    // Commands of the EE Command register (§3.18)
    enum EepromCommand : uint8_t {
        EEPROM_COMMAND_REFRESH_ALL    = 0x12,
        EEPROM_COMMAND_WRITE_ONE_BYTE = 0x21
    };

    // The two Loop branches, mutually exclusive
    void _LoopPresent ();   // real transactions, under the mutex
    void _LoopAbsent  ();   // probing at intervals

    // State machine steps: each one returns the outcome of its transactions
    bool _WaitEepromReady          ();
    bool _CheckConfiguration       ();
    bool _StartEepromWrite         ();
    bool _WaitEepromWrite          ();
    bool _WaitConfigurationRefresh ();
    bool _WriteRequestedTime       ();
    bool _ReadTime                 ();

    void    _EnterAbsent          ();
    void    _AbortConfiguration   (const char* Reason);
    bool    _EepromTimedOut       ();
    uint8_t _DesiredPmu           () const;

    // Register access without mutex: the caller has already taken it
    bool _ReadRegisters  (uint8_t FirstRegister, uint8_t* Buffer, uint8_t Count);
    bool _WriteRegisters (uint8_t FirstRegister, const uint8_t* Buffer, uint8_t Count);
    bool _ReadRegister   (uint8_t Register, uint8_t& Value);
    bool _WriteRegister  (uint8_t Register, uint8_t Value);

    static uint8_t _BcdToBinary (uint8_t Value);
    static uint8_t _BinaryToBcd (uint8_t Value);

    const uint8_t              _I2cAddress              = 0x51;   // A2h/A3h (§6.6), fixed
    RV3032State                _State                   = RV3032_ABSENT;
    bool                       _Enabled                 = false;
    bool                       _Configured              = false;
    bool                       _TimeValid               = false;
    bool                       _TimeValidityKnown       = false;  // false until the first reading, so that one logs too
    RV3032BackupSwitchoverMode _BackupSwitchoverMode    = RV3032_BACKUP_SWITCHOVER_LEVEL;
    bool                       _ClockOutputEnabled      = false;

    volatile uint32_t          _CachedEpoch             = 0;      // 0 = no valid time
    volatile uint8_t           _CachedHundredths        = 0;
    volatile float             _CachedTemperature       = NAN;
    uint8_t                    _PreviousSecondsRegister = 0xFF;   // to read the temperature right after the tick

    portMUX_TYPE               _RequestLock             = portMUX_INITIALIZER_UNLOCKED;
    bool                       _DateTimeRequest         = false;  // pending SetDateTime
    uint32_t                   _RequestedEpoch          = 0;

    unsigned long              _ClockTime               = 100;    // ms
    unsigned long              _AvailableDelay          = 250;    // ms, initial activation delay of the signal
    unsigned long              _ProbeInterval           = 1000;   // ms between two probes while the chip is absent
    unsigned long              _ProbeTimer              = ZERO_TIME;
    bool                       _LastProbeOk             = false;  // kept between two probes
    unsigned long              _EepromWriteWait         = 10;     // ms after a write before looking at EEbusy (§4.6.7)
    unsigned long              _EepromReadWait          = 1;      // ms after a refresh before looking at EEbusy (§4.6.7)
    unsigned long              _EepromTimeout           = 250;    // max ms for each EEPROM wait (the longest is ~66 ms)
    unsigned long              _WaitTimer               = ZERO_TIME;
    unsigned long              _EepromTimeoutTimer      = ZERO_TIME;

    DigitalSignalHandler       _PresenceSignal;
    const char*                _LogName                 = "RV3032";
};

extern RV3032_RtcHandler& Rtc;
