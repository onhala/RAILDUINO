## Digital inputs example

!!! warning "UDP virtual input settings"
	Please make sure that "Use as digital input" checkbox is UNCHECKED in the UDP virtual input settings!

!!! example "Example of reading out state of dig. input no. 1"
	Insert new **Virtual UDP input command** with the command recognition "rail1 di1 \v" (Railduino address 1)"
	<figure markdown="span">
	![](media/lox_udp_ex_di1.png)
	</figure>  
 
## Relay outputs example

!!! Warning "Relay outputs limitation"
	- Max. permissible voltage at relay outputs is 230V AC  
	- Max. perm. load current is 7A at relay outputs no. 1,2,7,8  
	- Max. perm. load current is 4A at relay outputs no. 3,4,5,6,9,10,11,12  

!!! example "Example of settings for controlling relay output no. 1"
	Insert new **Virtual output command** with the "rail1 ro1 on" in Command for ON and "rail1 ro1 off" in Command for OFF
	<figure markdown="span">
	![](media/lox_udp_ex_ro1.png)
	</figure>

## HSS/LSS outputs example

!!! Warning "HSS/LSS outputs limitation"
	- Max. permissible voltage at V+ terminal is 24V DC  
	- Max. perm. load current is 2A per each channel
	
!!! warning "Virtual output settings"
	Please make sure that "Use as digital output" checkbox is checked according to use of HSS/LSS - binary or PWM!
	
!!! example "Example of settings for controlling HSS output no. "1" (HO1) as binary output"
	Insert new **Virtual output command** with the "rail1 ho1 on" in Command for ON and "rail1 ho1 off" in Command for OFF
	<figure markdown="span">
	![](media/lox_udp_ex_ho1.png)
	</figure>
	
!!! example "Example of settings for controlling HSS output no. "1" (HO1) as PWM output"
	Insert new **Virtual output command** with the "rail1 ho1_pwm <v\>" in Command for ON
	<figure markdown="span">
	![](media/lox_udp_ex_ho1pwm.png)
	</figure>

## Analog inputs example

!!! warning "Analog inputs/outputs limitation"
	- Max. permissible voltage at analog input terminal is 10V DC  
	- Max. perm. load current at analog. output terminal is 20 mA

!!! info "Analog inputs/outputs resolution"
	- Analog inputs measured values are sent in 10-bit format (0-1028), e.g. 514 = 5V
	- Analog outputs are set with 8-bit format (0-255), e.g. 5V = 128
	- Analog outputs have common ground at the GND terminal, which is connected to 0V of Railduino module.
	- Default cycle for measuring analog inputs is 10s  

!!! example "Example of settings for sensing analog input no. "1" (AI1)"
	Insert new **Virtual UDP input command** with the command recognition "rail1 ai1 \v" (Railduino address 1)"
	<figure markdown="span">
	![](media/lox_udp_ex_ai1.png)
	</figure>
	
!!! example "Example of settings for controlling analog output no. "1" (AO1)"
	Insert new **Virtual output command** with the "rail1 ao1 <v\>" in Command for ON
	<figure markdown="span">
	![](media/lox_udp_ex_ao1.png)
	</figure>


## 1-wire sensors example

!!! warning "UDP virtual input settings"
	Please make sure that "Use as digital input" checkbox is UNCHECKED in the UDP virtual input settings!

!!! info "Analog inputs/outputs resolution"
	- It is possible to connect up to 10pcs of 1-wire sensors to the module
	- Supported types of the 1wire sensors
		- DS2438 – e.g. Unica 1wire modules  
		- DS18B20  
	- Default cycle for measuring 1-wire sensors is 30s for each sensor

!!! example "Example of command recognition settings for measurement of **temperature (sensor DS18B20)**"
	Insert new **Virtual UDP input command** with the command recognition "rail1 1w 28ff41778016559 \v" (serial number of 1wire sensor)"
	<figure markdown="span">
	![](media/lox_udp_1wire_DS18B20.png)
	</figure>
	
!!! info "LED module"
	The LED module adds the number of the bus: use "rail1 1w1 ..." or "rail1 1w2 ..." instead of "rail1 1w ...".

!!! example "Example of command recognition settings for measurement of **temperature (sensor DS2438)**"
	Insert new **Virtual UDP input command** with the command recognition "rail1 1w 264119210200001c \v" (serial number of 1wire sensor)"
	<figure markdown="span">
	![](media/lox_udp_1wire_DS2438_T.png)
	</figure>

!!! example "Example of command recognition settings for measurement of **humidity (sensor DS2438)**"
	Insert new **Virtual UDP input command** with the command recognition "rail1 1w 264119210200001c \&#35; \v" (serial number of 1wire sensor)"
	<figure markdown="span">
	![](media/lox_udp_1wire_DS2438_VAD.png)
	</figure>

!!! example "Example of command recognition settings for measurement of **light intensity (sensor DS2438)**"
	Insert new **Virtual UDP input command** with the command recognition "rail1 1w 264119210200001c \&#35; \&#35; \v" (serial number of 1wire sensor)"
	<figure markdown="span">
	![](media/lox_udp_1wire_DS2438_Vcurr.png)
	</figure>

## Status message example (LED module)

The meaning of all values is in [UDP settings](udp.md#status-message-led-module). The LED module sends the message since firmware 22122026.8.2.

!!! warning "UDP virtual input settings"
	Please make sure that "Use as digital input" checkbox is UNCHECKED in the UDP virtual input settings!

!!! example "Example of command recognition settings for the **status message** (Railduino address 15)"
	Insert a new **Virtual UDP input command** for every value you need:

	| Value | Command recognition |
	|---|---|
	| fault | `rail15 st \v` |
	| faulty sensors | `rail15 st \# \v` |
	| 5 V supply in mV | `rail15 st \# \# \v` |
	| uptime in s | `rail15 st \# \# \# \v` |
	| restarts | `rail15 st \# \# \# \# \v` |

!!! tip "What to watch"
	- **Fault** is not 0 - the module has a problem, the value says which one  
	- **Uptime** has not changed for 3 minutes - the module is off or disconnected, the message normally comes every minute  
	- **Restarts** has grown and nobody restarted or updated the module - look at the debug page of its [webserver](webserver.md)  
