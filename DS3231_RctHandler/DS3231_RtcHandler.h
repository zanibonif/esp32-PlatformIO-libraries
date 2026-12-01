#pragma once

// Read/write access to the DS3231 hardware RTC over I2C. Implements
// DateTimeProvider. Relies on I2cBusHandler for bus initialization and the mutex,
// but handles the module availability by itself:
//
//   module present -> presence is inferred from the outcome of the real readings,
//                     with no extra traffic on the bus;
//   module absent  -> the address is probed at intervals (_ProbeInterval) to
//                     notice when it comes back.
//
// The two branches exclude each other, so probes and transactions never overlap:
// on the IDF 5.4+ I2C driver they are two different APIs (i2c_master_probe on the
// bus handle versus i2c_master_transmit_receive on the device handle) and must not
// be alternated on the same address.
//
// The raw outcome goes through a DigitalSignalHandler, which filters it with
// activation and deactivation delays and exposes edge callbacks.
//
// I2C transactions happen ONLY inside Loop() (slow task). The reading keeps the
// epoch of the last valid reading in a cache: GetDateTime/GetFormattedTime read the
// cache and never block. SetDateTime does not touch the bus either: it stores a
// request that the Loop carries out at the next cycle.

#include <Arduino.h>
#include <RTClib.h>
#include "LoggerHandler.h"
#include "DateTimeProvider.h"
#include "DigitalSignalHandler.h"
#include "I2cBusHandler.h"

class DS3231_RtcHandler : public DateTimeProvider {
public:
    static DS3231_RtcHandler& GetInstance ();
    DS3231_RtcHandler (const DS3231_RtcHandler&)            = delete;
    DS3231_RtcHandler& operator= (const DS3231_RtcHandler&) = delete;

    // Configuration
    void SetClockTime  (unsigned long ClockTime);   // Loop period, used by the delays

    // Availability signal configuration
    void SetAvailableDelay      (unsigned long Delay);
    void SetUnavailableDelay    (unsigned long Delay);
    void SetAvailableCallback   (EdgeCallback Callback);
    void SetUnavailableCallback (EdgeCallback Callback);

    // Runtime control
    void Enable      ();
    void Disable     ();
    bool IsEnabled   () const;
    bool IsAvailable () const;
    bool IsTimeValid () const;   // the cache holds a valid time to use

    // Stores the request: the Loop writes it at the next cycle. Rejected (with a
    // WARNING) if the module is not available or the date is not valid.
    void SetDateTime (uint16_t Year, uint8_t Month, uint8_t Day, uint8_t Hour, uint8_t Minute, uint8_t Second);

    // Main methods (non-blocking: they read the cache updated by the Loop)
    DateTime      GetDateTime      ();
    String        GetFormattedTime (const String& Format = "%d/%m/%Y %H:%M:%S") override;
    unsigned long GetEpochTime     () override;

    // Called cyclically (slow task: I2C transactions and cache update)
    void Loop ();

private:
    DS3231_RtcHandler ();

    bool _InitializeChip     ();   // begin + lostPower handling, with mutex
    bool _ReadDateTime       ();   // time reading, with mutex
    void _WriteRequestedTime ();   // carries out the pending SetDateTime, with mutex

    RTC_DS3231           _Rtc;
    const uint8_t        _I2cAddress          = 0x68;   // fixed, not configurable by software
    bool                 _Enabled             = false;
    bool                 _Initialized         = false;
    volatile uint32_t    _CachedEpoch         = 0;      // 0 = no valid reading
    unsigned long        _ClockTime           = 100;    // ms
    unsigned long        _AvailableDelay      = 250;    // ms, initial activation delay of the signal
    unsigned long        _ProbeInterval       = 1000;   // ms between two probes while the module is absent
    unsigned long        _ProbeTimer          = 0;      // ms to the next probe
    bool                 _LastProbeOk         = false;  // kept between two probes
    portMUX_TYPE         _RequestLock         = portMUX_INITIALIZER_UNLOCKED;
    bool                 _DateTimeRequest     = false;  // pending SetDateTime
    uint32_t             _RequestedEpoch      = 0;
    DigitalSignalHandler _PresenceSignal;
    String               _LogName             = "RTC";
};

extern DS3231_RtcHandler& Rtc;
