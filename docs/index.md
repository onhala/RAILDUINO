# RAILDUINO 2.1

## OPERATING INSTRUCTIONS

![](media/railduino.jpeg){: style="max-height:300px; margin: 20px 0 0 150px;"}  

!!! warning "Before the installation"
	Read the [safety warnings](general.md#safety-warnings) first.

## Which module do you have?

- **Relay module** - 12 relays, 24 digital inputs, HSS/LSS outputs, analog inputs and outputs, 1-wire sensors
- **LED module** - 16 outputs for WS2811 LED controllers, 12 analog outputs 0-10 V, 1-wire sensors

Find your task in the first column and continue in the column of your module.

| I want to... | Relay module | LED module |
|---|---|---|
| **Install** | | |
| see the inputs and outputs | [Relay module](description.md#outputs-inputs-relay-module) | [LED module](description.md#outputs-inputs-led-module) |
| connect the module | [Connection](connection.md) | [Connection](connection.md) |
| set the address and DIP switches | [DIP switches](installation.md#dip-switch-settings) | [DIP switches](installation.md#dip-switch-settings) |
| **Set up** | | |
| use the webserver | [Webserver](webserver.md) | [LED module webserver](webserver.md#led-module) |
| set the password | [Password](webserver.md#password-and-miniserver-ip) | [Password](webserver.md#password-and-miniserver-ip) |
| **Connect to Loxone** | | |
| send UDP commands | [Commands](udp.md#commands-relay-module) | [Commands](udp.md#commands-led-module) |
| receive UDP signals | [Signals](udp.md#signals-relay-module) | [Signals](udp.md#signals-led-module) |
| use Modbus | [Registers](modbus.md#modbus-register-map-relay-module) | [Registers](modbus.md#modbus-register-map-led-module) |
| see examples for Loxone Config | [UDP](udp_examples.md), [Modbus](modbus_examples.md) | [1-wire sensors](udp_examples.md#1-wire-sensors-example), [status message](udp_examples.md#status-message-example-led-module) |
| **Solve a problem** | | |
| understand the blue and green LED | [Status LEDs](installation.md#status-leds-relay-module) | [Status LEDs](installation.md#status-leds-led-module) |
| watch faults in Loxone | - | [Status message](udp.md#status-message-led-module) |
| see messages and health of the module | [Debug page](webserver.md#debug-page) | [Debug page](webserver.md#debug-page) |
| log in with a forgotten password | [Password](webserver.md#password-and-miniserver-ip) | [Password](webserver.md#password-and-miniserver-ip) |
| update the firmware | [Firmware update](webserver.md#firmware-update) | [Firmware update](webserver.md#firmware-update) |

## For both modules

- [FAQ](faq.md)
- [Technical parameters and contact](about.md)
- [Storage, repairs and warranty](general.md)
