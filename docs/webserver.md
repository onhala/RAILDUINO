## Built-in Webserver

The webserver is accessible via HTTP and supports basic interaction with the module - enables remote monitoring and configuration of the device. 

!!! info "Main features"
	- **Basic information** - HW, IP, MAC Addresses, Description, Serial Number, HW Version, FW Version  
	- **Other settings** - Cycles, RS485 Baud Rate, Control protocol, Pulses Sensing, Gateway, Serial Debug
	- **Inputs and Outputs statuses and control** - Relays, Dig. Inputs/Outputs, Ana. Inputs/Outputs, 1-wire sensors
	- **Other features** - Protocol Documentation, Github Link, Save&Reboot buttons

## Basic information and Other settings

Basic info about the module with the possibility to add **Description** of the module. Other settings are set to default values and can be changed as requested:

<figure markdown="span">
![](media/webserver_01.png)
</figure>

!!! info "Other settings values limitation"
	1-wire Cycle - min.  **5s**, max  **60s**, default **30s**  
	Analog Input Cycle - min.  **2s**, max  **60s**, default **10s**  
	Pulses Send Cycle - min.  **2s**, max  **60s**, default **10s**  
	Ping DHCP Cycle - min.  **2s**, max  **60min**, default **10s**  
	RS485 Baud Rate - min.  **1200 Bd**, max  **115200 Bd**, default **115200 Bd**   

!!! info "Ping DHCP Cycle - LAN watchdog"
	The module pings the gateway (DHCP server) in this cycle. After 3 failed pings in a row the Ethernet module is reset (not when commands are still coming)
	and the last IP address is restored - the module itself is not restarted and the outputs keep their states.

!!! info "Outputs control protocol and LAN-RS485 Gateway"
	- **UDP** - outputs are controlled by UDP commands, the LAN-RS485 Gateway can be switched On/Off  
	- **Modbus TCP** - outputs are controlled by Modbus TCP, the LAN-RS485 Gateway is always Off  
	- **Gateway Off** - RS485 bus uses Modbus RTU  
	- **Gateway On** - RS485 bus uses the UDP text syntax, messages for other modules are forwarded between LAN and RS485 - *see [UDP](udp.md)*  
	- changes take effect immediately, no reboot is needed

!!! tip "When hovering with cursor over output - the tooltip with protocol info is displayed"
	<figure markdown="span">
	![](media/webserver_05.png)
	</figure>

## Relays and HSS/LSS outputs

This tab displays and allows control of **Relay states** (RO 1–12) and **HSS/LSS** (HSS 1–4, LSS 1–4). Just toggle a output on/off by checking the checkbox of the output. The HSS/LSS outputs can be used as **PWM outputs** with the value 0-255 in the field next to the output checkbox. You can add the **Description** to each output.
	
<figure markdown="span">
![](media/webserver_02.png)
</figure>

## Digital inputs and Analog inputs/outputs

This tabs display **Digital inputs states** (DI 1–24) and **Analog inputs/outputs** (AI 1–2, AO 1–2). The analog outputs can be controlled with the values 0-255. You can add the **Description** to each input/output.
	
<figure markdown="span">
![](media/webserver_03.png)
</figure>

## 1-wire sensors

This tab displays detected **1-wire sensors** (DS2438 or DS18B20) with according values - serial number and temperature value (Vad, Vcurr values for DS2438). You can add the **Description** to each sesnsor.
	
<figure markdown="span">
![](media/webserver_04.png)
</figure>

!!! info "1-wire read errors"
	- the sensor values are measured in the 1-wire Cycle, the webserver shows the last valid values  
	- when the last read of a sensor failed, the sensor is shown in **red** with **ERR** - the tooltip shows the number of failed reads in a row  
	- failed reads are not sent to UDP / Modbus - the supervisory system keeps the last valid value  
	- with Serial Debug enabled the failed read is logged as "1-wire read error: [sensor address]"

## Password and Miniserver IP

The webserver is **read only until a password is set**. The user name is always **admin**, the password has 8-30 characters without diacritics.

- without the password nothing can be read or changed
- after 5 wrong passwords the login is locked for 30 seconds, requests without a password are not counted
- **Miniserver IP** - when it is set, UDP and Modbus TCP commands from other addresses are ignored. Let the Miniserver send a command first, then press **Use last** and **Save**. Empty = any address
- forgotten password or wrong IP: connect USB (115200 Bd) and send `password reset` or `filter off`
- LED module since 22122026.6: 5 presses of the reset button, each after the light comes on again, delete the password and all other settings, both lights blink fast for 3 s first (another press cancels it)

!!! warning "HTTP is not encrypted"
	The password protects against accidental access and foreign web pages, not against somebody who can listen to the network. Do not open the webserver to the internet.

!!! info "Scripts"
	Requests which change something (`/command`, `/pause`, `/test`, `/reboot`, `/security`, `/update`) need the password and the header `X-Railduino: 1`.

## Debug page

The page **/debug** (button Debug) replaces the USB cable:

- received and sent messages with time, source, destination and meaning, filter, export to CSV
- **Pause Miniserver** (max. 60 min) - commands from the Miniserver are only remembered, the last requested state is applied at the end. Alarms, pumps and valves do not react during the pause. LED module: writes over Modbus TCP and Modbus RTU are refused with exception 6 (busy), reading works. Relay module: Modbus TCP is refused, Modbus RTU is not paused
- test command, for example `ro1 on`
- health of the module: free memory, longest pass of the program, number of restarts and the reason of the last one

## Firmware update

The page **/update** (button Update) installs a new firmware over the network. No ISP programmer is needed and the bootloader is not changed.

1. The first firmware with this function has to be uploaded over USB as usual.
2. Open **/update**, choose the `.hex` or `.bin` file and press **Update**. The module works normally while the file is being sent.
3. The module checks the whole file (checksum, type of the module), then rewrites its firmware and restarts, together about 30 seconds. Outputs keep their state until the restart, commands are not executed.
4. The module restarts with the outputs off and the page shows the new version.

After a power failure during the installation it continues after start. The only exception is a failure exactly while the first page of flash is being rewritten (twice about 9 ms), then the firmware has to be uploaded over USB. A firmware which does not start has to be replaced over USB.

During the update only the green LED of the LED module flashes and the blue one is off.

## LED module
The LED module has its own webserver in Czech and English. The rules for the password, Miniserver IP, pause and update above are the same.

- **Outputs** - 16 LED outputs (color, dimming, breathing) and 12 analog outputs. **Range test** moves one analog output between two voltages, max. 10 minutes, a command from the Miniserver ends it
- **1-wire sensors** - two buses, max. 10 sensors on each, a warning is shown when there are more and the rest is ignored. New sensors are found without a restart. The cycle is 5-60 s, default 60 s; with more sensors the real cycle is longer, one step of the measurement takes 2 s
- **Modbus TCP** - off by default, a change takes effect after a restart. UDP commands work at the same time
- **Find module** - both LEDs of the module alternate for 30 s
- **DIP switches** - their position and meaning, with a warning when they have changed since the start
- **Status LEDs** - the list of signals, the current one is highlighted - *see [Status LEDs](installation.md#status-leds-led-module)*
- **Firmware check** - the checksum of the firmware is verified after the start and every 24 hours
- **5 V supply** - below 4.5 V the module does not store settings and refuses an update. The measurement can be up to 10 % off. To correct it, measure the voltage between the 5V and GND terminals of the sensors and enter it in Debug, health of the module
- **Default settings** - deletes the password, description, Miniserver IP and old names, turns Modbus TCP off and sets the 1-wire Cycle to 60 s. The current password is needed

The module also sends its state to the supervisory system - *see [Status message](udp.md#status-message-led-module)*.
