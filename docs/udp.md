!!! note "Basic syntax"
	>"rail" + [add.] + " " + "[cmd]" + [no.] + "[state]"  
	
	e.g. "rail1 ro12 on"  where  
	
	- [add.] is physical address of Railduino  
	- [cmd] is command/signal  
	- [no.] is number of input/output  
	- [state] is e.g. on/off for output, 0/1 for input etc  

## Commands - relay module
>      - relay on command: "rail1 ro12 on"  
>      - relay off command: "rail1 ro5 off"  
>      - high side switch on command: "rail1 ho2 on"  
>      - high side switch off command: "rail1 ho4 off"  
>      - high side switch PWM command: "rail1 ho1_pwm 180"
>      - low side switch on command: "rail1 lo1 on"  
>      - low side switch off command: "rail1 lo2 off"  
>      - low side switch PWM command: "rail1 lo1_pwm 180"  
>      - analog output command: "rail1 ao1 180"  
>      - reset command: "rail1 rst"

## Commands - LED module

>      - color command: "rail1 led2 rgb 255000127" (BBBGGGRRR: blue 255, green 0, red 127)  
>      - dimming command: "rail1 led5 dim 255" (0-255)  
>      - breathing command: "rail1 led1 blk 500" (half period in ms, 0-9999, 0 = steady light)  
>      - analog output command: "rail1 ao12 255" (outputs 1-12, 0-255 = 0-10 V)  
>      - reset command: "rail1 rst"

## Signals - relay module
>      - digital input state: "rail1 di1 1"  
>      - pulse count (DI10-12 with pulse sensing enabled): "rail1 di10 25"  
>      - analog input state: "rail1 ai1 1020.00"
>      - DS18B20 1wire sensor packet: "rail1 1w 2864fc3008082 25.44"  
>      - DS2438 1wire sensor packet: "rail1 1w 2612c3102004f 25.44 1.23 0.12"

## Signals - LED module
The number after "1w" is the bus, 1 or 2. The status message is explained in [Status message](#status-message-led-module).

>      - DS18B20 1wire sensor packet: "rail1 1w2 2864fc3008082 25.44"  
>      - DS2438 1wire sensor packet: "rail1 1w1 2612c3102004f 25.44 1.23 0.123"  
>      - status message: "rail1 st 0 0 5120 300 121"  
>      - heartbeat: "rail1 hb 1" and "rail1 hb 0" in turn every 60 s, only with RS485 set to Modbus RTU

!!! note "Ports and limits"
	- the module receives commands on UDP port **44444**  
	- the module sends signals as broadcast to UDP port **55555**  
	- max. length of one UDP command is **23 characters** (relay module) or **47 characters** (LED module)

## RS485-LAN gateway (relay module)

!!! note "Gateway function"
	The gateway is enabled in the [webserver](webserver.md) and works with outputs control protocol **UDP** only.  
	With the gateway enabled the RS485 bus uses the same text syntax as UDP (instead of Modbus RTU):  
	
	- each RS485 message must end with "\n" (or "\r"), max. 64 characters  
	- messages for this module are executed  
	- UDP commands for other modules (e.g. "rail3 ro1 on") are forwarded to RS485  
	- RS485 messages from other modules (e.g. "rail3 di1 1") are forwarded to LAN (UDP port 55555)  
	- signals of this module are sent to both LAN and RS485


!!! info "LED module"
	The LED module has no gateway. With DIP switch 6 OFF it receives commands and sends signals in the same text syntax over RS485 as well, messages for other modules are not forwarded.

## Loxone UDP settings for inputs

!!! tip "Insert new UDP virtual input for sensing inputs in Loxone Config and set the UDP receive port "55555""
	<figure markdown="span">
	![](media/lox_udp_sett_1.png)
	</figure> 

## Loxone UDP settings for outputs

!!! tip "Insert new UDP virtual output and set the address "/dev/udp/192.168.x.x/44444""
	<figure markdown="span">
	![](media/lox_udp_sett_2.png)
	</figure> 

## Status message (LED module)

The LED module reports its own state since firmware **22122026.8.2**. The relay module does not send this message.

!!! info "Format"
	`railN st <fault> <faulty sensors> <5 V supply> <uptime> <restarts>`

	Example: `rail15 st 0 0 5120 300 121`

| Part | Example | Meaning |
|---|---|---|
| `railN` | rail15 | address of the module |
| `st` | st | status message |
| fault | 0 | 0 = everything is all right, otherwise a sum of the values in the next table |
| faulty sensors | 0 | number of 1-wire sensors which do not answer |
| 5 V supply | 5120 | internal 5 V supply in mV |
| uptime | 300 | seconds since the last start, begins again from 0 after 49.7 days |
| restarts | 121 | number of restarts since the power was turned on, requested ones are counted as well |

| Fault | Meaning |
|---|---|
| 1 | at least one 1-wire sensor does not answer |
| 2 | short circuit on the 1-wire bus |
| 4 | the 24 V supply is missing |
| 8 | the 5 V supply is too low |
| 16 | the firmware in the memory is damaged |
| 32 | unexpected restart, reported for 10 minutes after the start |
| 64 | commands are paused from the webserver |

Faults are added together, e.g. 5 = 1 + 4 = a sensor does not answer and the 24 V supply is missing.

!!! info "When the message is sent"
	- after the start, then every 60 s  
	- when the fault or the number of faulty sensors changes, but not more often than once in 5 s  
	- to UDP port **55555** and also to RS485, unless RS485 is set to Modbus RTU  

Settings in Loxone are in the [UDP examples](udp_examples.md#status-message-example-led-module).
