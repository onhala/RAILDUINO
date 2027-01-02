# Modbus settings
!!! note "Modbus TCP and RTU"
	- Modbus TCP is used for communication over LAN - functions FC: 1, 2, 3, 4, 5, 6, 15, 16 (relay module: outputs control protocol Modbus TCP set in the webserver, LED module: Modbus TCP enabled in the webserver)
	- Modbus RTU is used for communication over RS485 - functions FC: 3, 6, 16 (relay module: LAN-RS485 gateway Off, LED module: DIP switch 6 ON)
	- Modbus RTU - max. 29 registers can be read by one FC3 request

## Modbus register map - relay module

!!! warning "Modbus register map structure"
	- Each Modbus register consists of 2 bytes (16 bits).  
	- **Outputs and digital inputs use only the least significant byte (LSB).**  
	- Analog inputs (0-1023) and 1-wire values (multiplied by 100) use the whole register, temperatures are signed.
   
   
>      0 - bits 0-7: relay outputs 1-8  
>      1 - bits 16-19: relay outputs 9-12  
>      2 - bits 32-39: reserved  
>      3 - LSB: HSS PWM value 1 (0-255)  
>      4 - LSB: HSS PWM value 2 (0-255)  
>      5 - LSB: HSS PWM value 3 (0-255)  
>      6 - LSB: HSS PWM value 4 (0-255)  
>      7 - LSB: LSS PWM value 1 (0-255)  
>      8 - LSB: LSS PWM value 2 (0-255)  
>      9 - LSB: LSS PWM value 3 (0-255)  
>      10 - LSB: LSS value 4 (0 or 255, no PWM)  
>      11 - LSB: analog output 1  
>      12 - LSB: analog output 2  
>      13 - bits 208-215: digital inputs 1-8  
>      14 - bits 224-231: digital inputs 9-16  
>      15 - bits 240-247: digital inputs 17-24  
>      16 - analog input 1 (0-1023)  
>      17 - analog input 2 (0-1023)  
>      18 - bit 288: reset (bit 0)  
>      19 - 1st DS2438 Temp (value multiplied by 100)  
>      20 - 1st DS2438 Vad (value multiplied by 100)  
>      21 - 1st DS2438 Vsens (value multiplied by 100)  
>      22-48 - 2nd to 10th DS2438 (the same order, 3 registers each)  
>      47-56 - DS18B20 Temperature (up to 10 sensors) (value multiplied by 100)


## Modbus register map - LED module
| Register | Description |
|---|---|
| 0 | LED output 1 - red (0-255) |
| 1 | LED output 1 - green (0-255) |
| 2 | LED output 1 - blue (0-255) |
| 3 | LED output 1 - brightness, dim (0-255) |
| 4 | LED output 1 - breathing, blk (half period in ms, 0-9999, 0 = steady light) |
| 5-79 | LED outputs 2-16, 5 registers each in the same order |
| 90-101 | analog outputs 1-12 (0-255 = 0-10 V) |
| 110-139 | bus 1: up to 10 sensors DS2438, 3 registers each - Temp, Vad, Vsens (multiplied by 100) |
| 140-169 | bus 2: up to 10 sensors DS2438, 3 registers each - Temp, Vad, Vsens (multiplied by 100) |
| 170-179 | bus 1: DS18B20 temperature (multiplied by 100) |
| 180-189 | bus 2: DS18B20 temperature (multiplied by 100) |

## Loxone Modbus TCP settings

!!! tip "Insert new **Modbus server** and set IP and port "502" in the Modbus server settings"
	<figure markdown="span">
	![](media/lox_mod_sett_1.png)
	</figure>

!!! tip "Create new **Modbus device** - and set/leave the address "1" of the Modbus client (Railduino module)"
	<figure markdown="span">
	![](media/lox_mod_sett_2.png)
	</figure>
	This is NOT the physical address of the device

## Loxone Modbus RTU settings

!!! tip "In the **Modbus extension** settings set the baudrate "115200", stop bits "1" and parity "none""
	<figure markdown="span">
	![](media/lox_mod_sett_3.png)  
	</figure>
	
!!! tip "Create new **Modbus device** and set the address of the Modbus client to the physical address of the module (DIP switches 1-4)"
	<figure markdown="span">
	![](media/lox_mod_sett_4.png)  
	</figure>
	The picture shows a module with the physical address 1. Do not use the physical address 0, it means broadcast in Modbus RTU and the module does not answer.
