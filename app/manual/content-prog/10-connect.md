@@ ways | Ways in | Ways in | howto
> The unit listens on the network, over Ethernet and over USB. Both serve the same ports.

![hw-net-full](USB-B to a computer, or Ethernet to a router.){w=118}

### Addresses
| Cable | Address |
|---|---|
| **USB-B** | Always `10.77.0.1`. The unit gives the computer its own address |
| **Ethernet** | From your router, or a fixed one. The display and `SYST:COMM:LAN:ADDR?` show it |

### Ports
| Port | For | At once |
|---|---|---|
| **5025** | SCPI over a plain socket | 3 programs |
| **4880** | SCPI over HiSLIP, for VISA | 2 programs |
| **5026** | Raw samples | 1 program |
| **80** | The app in a browser | |

!note No password. | Anyone on the same network can switch the output. Use USB, or a network you trust.

### Which way to take
| You want | Take |
|---|---|
| A script in Python | The package, see <<py-start>> |
| Lab software with VISA | HiSLIP, see <<visa>> |
| Any other language | The socket on port 5025 |
| Every sample | The package, or port 5026, see <<stream>> |
| A pass or fail for a build server | `poweranalyzer test`, see <<cli>> |
| An agent that measures | The desktop app, see <<mcp>> |

### Several programs together
Each connection has its own answers, its own errors and its own measuring time. The settings and the output are shared. The app, the keys on the unit and other programs can change them at any time.

`SYST:SETT:COUN?` goes up when a setting changes. A HiSLIP client can lock the unit. Other connections then wait.

@@ visa | VISA | VISA | howto
> Any VISA library finds the unit under one of two names.

### Resource names
| Way | Name |
|---|---|
| **HiSLIP** | `TCPIP::<address>::hislip0::INSTR` |
| **Socket** | `TCPIP::<address>::5025::SOCKET`, end each line with a line feed |

HiSLIP adds locks, a device clear, a serial poll, a service request and a trigger. Take it when your library has it.

### PyVISA
```
import pyvisa

rm = pyvisa.ResourceManager()
pa = rm.open_resource("TCPIP::10.77.0.1::hislip0::INSTR")
pa.timeout = 10000                       # ms: OUTP ON answers when the output is on

print(pa.query("*IDN?"))
pa.write("CURR:LIM 0.1;:VOLT 3.3")
pa.write("OUTP ON")
print(pa.query("*OPC?"))                 # 1 when the output has settled
print(float(pa.query("MEAS:CURR?")), "A")
pa.write("OUTP OFF")
print(pa.query("SYST:ERR?"))
pa.close()
```

Over the socket, set the line ends too:

```
pa = rm.open_resource("TCPIP::10.77.0.1::5025::SOCKET",
                      read_termination="\n", write_termination="\n")
```
