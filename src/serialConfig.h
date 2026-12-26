#ifndef SERIAL_CONFIG_H
#define SERIAL_CONFIG_H

// Accepts "CONFIG {json}" lines on the serial port. All keys are optional:
// ssid, pass, pool, port, poolpass, btc, tz, stats. Omitted keys keep their saved value.
// The command is never echoed back.
void startSerialConfig();

#endif // SERIAL_CONFIG_H
