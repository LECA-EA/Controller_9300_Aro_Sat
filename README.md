# Controller_9300_Aro_Sat
Controlador Rotador Azimutal, Elevador, Sintonía y Acoplamiento para Antenas de Aro, Inhalambrico vía Wifi.

PRECÓDIGO
Producto: CONTROLLER 9300 ARO/SAT
Versión de Firmware: 1.0.16
Autor: EA2EBK
Fecha: Noviembre 2026
________________________________________
INDICE:
 
1.	Descripción General del sistema.
•	Nodo Maestro
•	Nodo Esclavo
2.	Arquitectura de Comunicaciones y Seguridad.
•	Cifrado Autenticado
•	Protección Anti-Repetición
•	Watchdog Autónomo
2.1 Estructura de Tramas del Protocolo (Protocolo9300.h)
3.	Especificaciones Hardware y Mapa de Pines.
3.1. Nodo Maestro (ESP32-S3 N16R8)
3.2. Nodo Esclavo (ESP32-S3 N16R8)
4.	Subsistema de Sensores, Actuadores y Alimentación (Esclavo)
4.1. Mapa de Direcciones I2C (Protocolo9300.h)
4.2. Configuración Mecánica de Motores y Encoders
•	Drivers y Motores
•	Reductoras por Defecto
•	Compensación de Holgura (Backlash)
•	Encoders
5.	Algoritmo de Sintonía Automática (Autotune Dorado).
5.1.	Seguridad de Potencia RF y Control de PTT en el Maestro
•	PTT_MODO
•	Modo QRP
•	Control de potencia CAT
•	Transceptor no QRP sin control de potencia CAT
5.2.	Fases de Búsqueda en el Esclavo
•	Verificación de RF Real
•	Barrido Grueso
•	Búsqueda Dorada
•	Optimización Alternada
•	Filtrado y Criterios de Parada
•	Almacenamiento e Interpolación Spline
6.	Gestión de Antenas, Plan de Bandas y Control de Rotores.
6.1.	Antenas Configurables (Antenas.h)
6.2.	Plan de Bandas ITU (Bandplan.h)
6.3.	Emulación Multiprotocolo de Rotor PC
•	EasyComm II 
•	Yaesu GS-232B 
•	Hy-Gain DCU-1 
•	M2 Orion 
•	Extensiones Propias de Antena
7.	Control CAT Multiprotocolo (CAT_Radio.h).
8.	Interfaz HMI DWIN, Portal Web y API REST.
8.1.	Pantalla Táctil HMI DWIN (PantallaDWIN.h)
•	Zona de Cabecera
•	Brújula y Elevación
•	RF, Clima y Satélites
•	Telemetría Dinámica, Energía y GPS
•	Eventos Táctiles
8.2. Portal Cautivo y API REST (HTTP Basic Auth)
9.	Tolerancia a Fallos y Modo Degradado.
10.	Estructura de Archivos del Proyecto y Despliegue.
10.1. Inventario de Ficheros (Firmware v1.0.16)
10.2. Requisitos de Despliegue y Sincronización
 

1. Descripción General del Sistema
El CONTROLLER 9300 ARO/SAT es un sistema distribuido de control, sintonía automática y seguimiento de antenas diseñado para estaciones de radioaficionado en bandas de HF, VHF, UHF, SHF y EHF (desde 135,7 kHz hasta 47,2 GHz). [1]
Su arquitectura se divide en dos unidades independientes basadas en microcontroladores ESP32-S3 N16R8 (16 MB Flash, 8 MB PSRAM, doble núcleo a 240 MHz):
•	Nodo Maestro (Cuarto de radio / Consola): Gestiona la interfaz táctil HMI DWIN de 4,3", la comunicación CAT multiprotocolo con el transceptor, el control de PTT (por CAT y/o optoacoplador), el puente serie I2C/UART para software de rotor de PC, el encoder manual por hardware, el portal cautivo de configuración, la API REST con autenticación HTTP Basic y el enlace inalámbrico cifrado con el exterior.
•	Nodo Esclavo (Unidad remota / Mástil o base de antena): Ejecuta en tiempo real mediante FreeRTOS el control en lazo cerrado de 4 motores paso a paso con rampas de aceleración y compensación de backlash, la lectura de 8 encoders incrementales, 8 finales de carrera, conmutación de 8 relés RF, telemetría de sensores ambientales, orientación inercial 3D (azimut/elevación), posicionamiento GPS, medición de potencia/ROE RF, monitorización energética sobre bus BMS híbrido y sintonía automática mediante búsqueda dorada e interpolación por spline cúbico.
________________________________________
2. Arquitectura de Comunicaciones y Seguridad
La comunicación entre el Nodo Maestro y el Nodo Esclavo se realiza sobre red Wi-Fi (802.11 b/g/n/LR) mediante datagramas UDP (puerto por defecto 12345) protegidos extremo a extremo: [1]
•	Cifrado Autenticado: AES-256-GCM con vector de inicialización (IV) aleatorio de 12 bytes generado por hardware (esp_fill_random) y etiqueta de autenticación (TAG) de 16 bytes por paquete. [1]
•	Integridad de Clave: Verificación mediante suma CRC-32 de la clave AES de 256 bits en cada trama de comando. [1]
•	Protección Anti-Repetición: Contador monotónico nonce de 32 bits validado en cada recepción (con comando dedicado CMD_RESYNC para resincronización tras reinicio). [1]
•	Watchdog Autónomo: El Nodo Maestro envía latidos (CMD_HEARTBEAT) cada 500 ms. Si el Nodo Esclavo deja de recibir paquetes válidos durante 2500 ms, dispara el watchdog autónomo, detiene inmediatamente cualquier movimiento de motores y activa el flag de seguridad FLAG_WATCHDOG. El Maestro declara pérdida de enlace a los 10000 ms.

2.1 Estructura de Tramas del Protocolo (Protocolo9300.h)
Trama / Estructura	ID	Tamaño	Dirección	Descripción
PayloadComando	0xC3	43 B	Maestro → Esclavo	Órdenes de movimiento, autotune, relés, frecuencia, bandas y configuración
PayloadTramaA	0xA1	102 B	Esclavo → Maestro	Telemetría principal: motores, ángulos BNO085, encoders, ROE, potencia RF, INA228, clima y flags
PayloadTramaB	0xB2	20 B	Esclavo → Maestro	Telemetría GPS: validez de fix, satélites, latitud, longitud, altitud y hora UTC
PayloadCalibracion	0xC4	20 B	Bidireccional	Puntos de calibración (banda, punto, pulsoC1, pulsoC2) de la tabla spline
PayloadReleMap	0xC5	13 B	Bidireccional	Mapa de asignación de relés RF para las 11 antenas
PayloadConfigAck	0xC6	5 B	Esclavo → Maestro	Confirmación de recepción y estado de comandos de configuración
PayloadMotorConfigCompleta	0xC7	96 B	Esclavo → Maestro	Parámetros completos de los 4 motores (MotorConfig × 4)
PayloadEncoderConfigCompleta	0xC8	76 B	Esclavo → Maestro	Parámetros completos de los 8 encoders (EncoderConfig × 8)
________________________________________





















3. Especificaciones Hardware y Mapa de Pines

3.1. Nodo Maestro (ESP32-S3 N16R8)
GPIO	Función / Señal	Periférico / Interfaz	Notas Técnicas
GPIO 12	PIN_DWIN_RX	UART2 RX	Recepción desde pantalla HMI DWIN (115200 bps, 8N1)
GPIO 13	PIN_DWIN_TX	UART2 TX	Transmisión hacia pantalla HMI DWIN (115200 bps, 8N1)
GPIO 40	PIN_CAT_RX	UART1 RX	Entrada de datos CAT del transceptor (TTL 3,3 V)
GPIO 41	PIN_CAT_TX	UART1 TX	Salida de datos CAT hacia transceptor (TTL 3,3 V)
GPIO 8	PIN_I2C_SDA	Bus I2C (400 kHz)	Datos I2C hacia puente UART doble SC16IS752 (0x48 / 0x49)
GPIO 9	PIN_I2C_SCL	Bus I2C (400 kHz)	Reloj I2C hacia puente UART doble SC16IS752
GPIO 1	PIN_SC16_IRQ	Entrada IRQ	Interrupción del controlador serie SC16IS752
GPIO 14	PIN_OPTO_PTT	Salida Digital	Optoacoplador de PTT (HIGH = TX activo, LOW al arranque)
GPIO 17	PIN_ENC_MAN_A	PCNT Unit 0 (Pulse)	Canal A del encoder rotatorio manual (sintonia fina azimut)
GPIO 21	PIN_ENC_MAN_B	PCNT Unit 0 (Ctrl)	Canal B del encoder rotatorio manual
GPIO 4	PIN_BTN_SAVE	Entrada (INPUT_PULLUP)	Pulsador físico Guardar configuración/calibración
GPIO 5	PIN_BTN_AUTOTUNE	Entrada (INPUT_PULLUP)	Pulsador físico Autotune / Confirmación de potencia baja
GPIO 6	PIN_M1_MAS	Entrada (INPUT_PULLUP)	Pulsador manual condensador C1 (+)
GPIO 7	PIN_M1_MENOS	Entrada (INPUT_PULLUP)	Pulsador manual condensador C1 (-)
GPIO 15	PIN_M2_MAS	Entrada (INPUT_PULLUP)	Pulsador manual condensador C2 (+)
GPIO 16	PIN_M2_MENOS	Entrada (INPUT_PULLUP)	Pulsador manual condensador C2 (-)
GPIO 48	PIN_RESET_FISICO	Entrada (INPUT_PULLUP)	Restauración de fábrica mantenida durante 10 s
GPIO 42	PIN_LED_VERDE	Salida Digital	Indicador de sistema encendido / operativo
GPIO 39	PIN_LED_AZUL	Salida Digital	Indicador de estado Wi-Fi STA (parpadeo conectando, fijo conectado)

























3.2. Nodo Esclavo (ESP32-S3 N16R8)
GPIO	Función / Señal	Periférico / Interfaz	Notas Técnicas
GPIO 8	PIN_I2C1_SDA	Bus I2C 1 (Sensores)	INA228, ADS1115, BNO085 (Az/El), AHT20, BMP280 (400 kHz)
GPIO 9	PIN_I2C1_SCL	Bus I2C 1 (Sensores)	Reloj Bus I2C 1
GPIO 15	PIN_I2C2_SDA	Bus I2C 2 (Expansores)	2× MCP23017 (0x20, 0x21) y TCA9555 (0x22) (400 kHz)
GPIO 16	PIN_I2C2_SCL	Bus I2C 2 (Expansores)	Reloj Bus I2C 2
GPIO 4	PIN_MOTOR_STEP	Salida Digital	Señal STEP multiplexada hacia drivers TB6600
GPIO 6	PIN_MCP_INT	Entrada (INPUT_PULLUP)	Interrupción de finales de carrera desde MCP23017
GPIO 7	PIN_RESET_FISICO	Entrada (INPUT_PULLUP)	Borrado de NVS y formateo LittleFS mantenido 5 s
GPIO 12 / 13	PIN_C1_MOT_A / B	PCNT Unit 0	Encoder 0: Motor C1
GPIO 14 / 21	PIN_C2_MOT_A / B	PCNT Unit 1	Encoder 1: Motor C2
GPIO 38 / 39	PIN_C1_EJE_A / B	PCNT Unit 2	Encoder 2: Eje condensador C1 (lazo cerrado)
GPIO 40 / 41	PIN_C2_EJE_A / B	PCNT Unit 3	Encoder 3: Eje condensador C2 (lazo cerrado)
GPIO 1 / 2	PIN_M4_MOT_A / B	ISR IRAM (RISING)	Encoder 4: Motor M4 (Elevación)
GPIO 10 / 11	PIN_M4_EJE_A / B	ISR IRAM (RISING)	Encoder 5: Eje M4 Elevación (lazo cerrado)
GPIO 5 / 42	PIN_M3_MOT_A / B	ISR IRAM (RISING)	Encoder 6: Motor M3 (Azimut)
GPIO 47 / 48	PIN_M3_EJE_A / B	ISR IRAM (RISING)	Encoder 7: Eje M3 Azimut (lazo cerrado)
GPIO 17 / 18	PIN_GPS_RX / TX	UART1 (9600 bps, 8N1)	Módulo GPS NEO-6M (sentencias NMEA)
________________________________________

4. Subsistema de Sensores, Actuadores y Alimentación (Esclavo)

4.1. Mapa de Direcciones I2C (Protocolo9300.h)
Dispositivo	Bus	Dirección I2C	Función
INA228	I2C 1	0x40	Monitorización energética en salida de (BMS híbrido Opcional), (shunt 15 mΩ, fondo escala 10,92 A, umbral software 9,0 A)
ADS1115	I2C 1	0x48	ADC 16 bits para acoplador direccional RF: Canal 0 = ROE, Canal 1 = Potencia directa (0–100 W)
BNO085 (Azimut)	I2C 1	0x4A	Sensor inercial 9-DOF (SH2_ROTATION_VECTOR) para rumbo magnético/real 0°–360°
BNO085 (Elevación)	I2C 1	0x4B	Sensor inercial (SH2_GAME_ROTATION_VECTOR) para inclinación/elevación 0°–180°
AHT20	I2C 1	0x38	Sensor digital de temperatura ambiente (°C) y humedad relativa (%)
BMP280	I2C 1	0x76 / 0x77	Sensor barométrico de presión atmosférica (hPa)
MCP23017 #1	I2C 2	0x20	Puerto A: Enable/Dir motores C1, C2, M3. Puerto B: Finales de carrera C1, C2, M3 (INPUT_PULLUP)
MCP23017 #2	I2C 2	0x21	Puerto A: Enable/Dir motor M4. Puerto B: Finales de carrera M4 (INPUT_PULLUP)
TCA9555	I2C 2	0x22	Puerto 0: Control de 8 relés de conmutación de antenas RF (0x00–0xFF)

4.2. Configuración Mecánica de Motores y Encoders
•	Drivers y Motores: 4 motores paso a paso NW-GM5840-42 (200 pasos/vuelta) gobernados por drivers TB6600 configurados a 16 micropasos (3200 pulsos/vuelta de motor) y corriente nominal 1,91 A.
•	Reductoras por Defecto: 50:1 en condensadores de aro C1/C2 (160.000 pulsos/vuelta de eje) y 17:1 en rotores de azimut/elevación M3/M4 (54.400 pulsos/vuelta de eje).
•	Compensación de Holgura (Backlash): 45 pulsos en C1/C2 y 20 pulsos en M3/M4, con rampas trapezoidales de aceleración/deceleración y hasta 2 iteraciones de corrección en lazo cerrado con banda muerta de ±4 cuentas.
•	Encoders: 8 encoders de 1000 PPR (4 leídos por hardware PCNT en cuadratura ×2 para C1/C2 y 4 por interrupción IRAM ×1 para M3/M4). En caso de fallo de los sensores BNO085, el sistema conmuta automáticamente la lectura de azimut y elevación a los encoders de eje M3 y M4. [1]
________________________________________


5. Algoritmo de Sintonía Automática (Autotune Dorado)
Para la antena de Aro Magnético HF (ANT 0), el sistema incorpora una máquina de estados no bloqueante en el Nodo Maestro coordinada con un optimizador de búsqueda dorada 1D con alternancia C1/C2 en el Nodo Esclavo.

5.1. Seguridad de Potencia RF y Control de PTT en el Maestro
El Nodo Maestro soporta 4 modos configurables de activación de transmisión (pttmode en NVS):
•	PTT_MODO_AUTO (0): Activa PTT mediante comandos CAT si el codec del transceptor lo soporta; en caso contrario, conmuta automáticamente al optoacoplador aislado (PIN_OPTO_PTT, GPIO 14).
•	PTT_MODO_CAT (1): Fuerza el disparo exclusivamente por comandos serie CAT.
•	PTT_MODO_OPTO (2): Fuerza el disparo exclusivamente mediante el optoacoplador hardware.
•	PTT_MODO_AMBOS (3): Dispara simultáneamente CAT y optoacoplador (útil para transceptores híbridos o redundancia).
Antes de iniciar la emisión de sintonía, el Maestro evalúa tres escenarios de protección del paso final del transceptor:
1.	Modo QRP (qrp = true, equipos ≤ 12 W): Arranca el ciclo directamente sin alterar el nivel de potencia.
2.	Transceptor con control de potencia CAT: Reduce automáticamente la potencia de salida (AUTOTUNE_POTENCIA_BAJA_CIV = 50 o AUTOTUNE_POTENCIA_BAJA_ASCII = 10), ejecuta la sintonía y restaura al finalizar la potencia máxima configurada.
3.	Transceptor no QRP sin control de potencia CAT: Entra en estado AT_ESPERA_CONFIRMACION, muestra el aviso en la pantalla DWIN ("BAJA POTENCIA - Pulsa AUTOTUNE") y exige una segunda pulsación de confirmación dentro de una ventana de 30 segundos.
5.2. Fases de Búsqueda en el Esclavo
1.	Verificación de RF Real: Realiza hasta 5 lecturas en el canal de potencia directa del ADS1115 (200 ms entre muestras). Si la potencia medida no supera 0,1 W, aborta el proceso para evitar almacenar puntos falsos en la tabla.
2.	Barrido Grueso (Coarse Scan) en C1: Explora 11 puntos espaciados 500 cuentas (± 2500 cuentas alrededor de la posición inicial) para localizar la zona unimodal de resonancia. Si el mínimo cae en un extremo, amplía el margen de búsqueda en 1000 cuentas.
3.	Búsqueda Dorada en C1: Aplica el método de la sección áurea (φ = 1,618034) hasta un máximo de 15 iteraciones o una tolerancia de 5 cuentas.
4.	Optimización Alternada C1 \(\leftrightarrow \) C2: Ejecuta hasta 3 pasadas alternando búsqueda dorada en el condensador de acoplamiento C2 (± 250 cuentas) y refinamiento en C1 (± 200 cuentas).
5.	Filtrado y Criterios de Parada: Cada punto mide la mediana de 5 muestras de ROE separadas 20 ms, tras 150 ms de estabilización para el AGC del equipo. El algoritmo detiene la búsqueda cuando se cumple cualquiera de estas condiciones: ROE < 1,05, mejora relativa entre pasadas < 0,5%, o tras completar las 3 alternancias.
6.	Almacenamiento e Interpolación Spline: El óptimo (pulsoC1, pulsoC2) se guarda en el perfil activo de LittleFS (/perfil_0.bin a /perfil_4.bin, con 20 puntos por cada una de las 10 bandas HF) y se sincroniza por UDP con el Maestro. Durante la operación normal en HF, los cambios de frecuencia mueven C1 de forma predictiva mediante interpolación por spline cúbico natural.
________________________________________
6. Gestión de Antenas, Plan de Bandas y Control de Rotores
6.1. Antenas Configurables (Antenas.h)
El sistema gestiona 11 antenas (ANT 0 a ANT 10): las 4 primeras poseen configuración fija de tipo y motores, mientras que las 7 restantes son completamente personalizables por el usuario (nombre de hasta 31 caracteres, tipo, máscara de motores, bandas permitidas y máscara de relés RF):
ID	Nombre por Defecto	Tipo	Motores Asignados	Bandas Activas por Defecto	Relé RF
ANT 0	Aro HF	TIPO_ANTENA_ARO	C1 + C2 + M3	80m, 60m, 40m, 30m, 20m, 17m, 15m, 12m, CB, 10m	0x01
ANT 1	Dipolo	TIPO_ANTENA_DIPOLO	M3 (Azimut)	160m, 80m, 40m, 20m, 10m	0x02
ANT 2	Yagi	TIPO_ANTENA_YAGI	M3 + M4 (Az/El)	6m, 4m, 2m, 1.25m, 70cm, 23cm, 13cm, 6cm, 3cm, 15mm, 6mm	0x04
ANT 3	Vertical	TIPO_ANTENA_VERTICAL	Ninguno	80m, 40m, 20m, 15m, 10m	0x08
ANT 4..10	Sin nombre	TIPO_ANTENA_OTRA	Configurable	Configurable (24 bits)	0x10..0x80 / 0x00

6.2. Plan de Bandas ITU (Bandplan.h)
Soporta selección en tiempo de compilación entre Región 1 (Europa/África), Región 2 (Américas) y Región 3 (Asia-Pacífico) con frecuencia almacenada en enteros de 64 bits (uint64_t) cubriendo 24 bandas (0 a 23):
•	MF: 2200m (135,7–137,8 kHz), 630m (472–479 kHz), 160m (1810–2000 kHz).
•	HF (10 bandas con Spline): 80m, 60m, 40m, 30m, 20m, 17m, 15m, 12m, CB (26,965–27,405 MHz), 10m.
•	VHF / UHF: 6m (50–52 MHz), 4m (70,15–70,25 MHz), 2m (144–146 MHz), 1.25m (222–225 MHz), 70cm (430–440 MHz), 23cm (1240–1300 MHz), 13cm (2300–2450 MHz).
•	SHF / EHF: 6cm (5,65–5,85 GHz), 3cm (10–10,5 GHz), 15mm (24–24,25 GHz), 6mm (47–47,2 GHz).
6.3. Emulación Multiprotocolo de Rotor PC
A través del puente serie I2C-UART SC16IS752 (Canal A), el Maestro se integra con programas de seguimiento satelital y logging (Gpredict, PstRotator, Hamlib, N1MM, etc.) con autodetección automática entre:
•	EasyComm II (AZ, EL, ML, MR, MU, MD, SA, SE, VE)
•	Yaesu GS-232B (C, C2, M, W, S, L, R, U, D)
•	Hy-Gain DCU-1 (AI1, AP1, AM1, ;)
•	M2 Orion (A, E, S, Axxx, Exxx)
•	Extensiones Propias de Antena: Comandos AN (antena activa), AB (banda activa), AX (máscara de bandas por antena) y AM (máscara de motores por antena).
________________________________________
7. Control CAT Multiprotocolo (CAT_Radio.h)
El motor CAT opera sobre UART1 a niveles TTL 3,3 V con sondeo automático de protocolo (CAT_AUTO) o selección fija entre 7 codecs:
Código	Protocolo	Equipos Compatibles	Formato Serie	Control Potencia
0	CAT_CIV	Transceptores Icom (dirección CI-V configurable, defecto 0x94)	8N1	Sí (BCD 0–255)
1	CAT_KENWOOD	Kenwood modernos, Elecraft, QDX/QMX, Ten-Tec, Xiegu, Lab599	8N1	Sí (PC000;–PC100;)
2	CAT_YAESU_ASCII	Yaesu FT-891, FT-991A, FTdx10, FTdx101, FTdx3000	8N1	Sí (PC000;–PC100;)
3	CAT_YAESU_BIN	Yaesu clásicos 5 bytes (FT-817, FT-857, FT-897, FT-847, FT-920)	8N2	No
5	CAT_KENWOOD_HH	Portátiles Kenwood TH-F6A / TH-F7E (FQ, TX, RX)	8N1	No
6	CAT_KENWOOD_LEGACY	Kenwood serie TS-850, TS-450, TS-690	8N2	No
7	CAT_UVK5	Quansheng UV-K5 con firmware F4HWN	8N1	No
Para equipos sin interfaz CAT, el Maestro dispone de un modo de frecuencia manual (FUENTE_MANUAL) configurable desde la interfaz web o la API REST aceptando formatos directos en Hz (14070000), MHz (14.070) o kHz (3573k).
________________________________________

8. Interfaz HMI DWIN, Portal Web y API REST
8.1. Pantalla Táctil HMI DWIN (PantallaDWIN.h)
Modelo DMG80480C043_01WTC (4,3", resolución 800 × 480 px horizontal, refresco cada 250 ms):
•	Zona de Cabecera (0x1000–0x1080): Iconos de estado TX, enlace UDP, protocolo rotor activo, modo de operación (Aro/Satélite), antena/banda activa, aviso de banda incompatible, diagnóstico de componente en modo degradado y mensajes de confirmación de Autotune (VP_TEXTO_AUTOTUNE en 0x1080).
•	Brújula y Elevación (0x1100–0x1130): Aguja gráfica de azimut (0,1°), lectura en grados/minutos y barra de elevación.
•	RF, Clima y Satélites (0x1200–0x1250): Frecuencia en MHz, ROE con indicador de color (verde < 1,5, amarillo ≤ 2,5, rojo > 2,5), potencia directa en vatios, temperatura/humedad/presión y satélites GPS visibles.
•	Telemetría Dinámica, Energía y GPS (0x1300–0x13D0): Posición en cuentas y grados de C1/C2 (modo Aro) o ángulos objetivo/real Az/El (modo Satélite), porcentaje y voltaje de batería, medidas completas del INA228 (voltaje de bus, corriente, potencia y temperatura interna) y coordenadas geográficas con hora UTC.
•	Eventos Táctiles: 0x2000 (Autotune), 0x2002 (Guardar), 0x2004 (Homing), 0x2006 (Calibrar brújula) y 0x2008 (Parada de emergencia STOP_ALL).

8.2. Portal Cautivo y API REST (HTTP Basic Auth)
En el primer arranque sin configurar (o tras mantener PIN_RESET_FISICO durante 10 s), el Maestro levanta un punto de acceso Wi-Fi híbrido (SSID: "CONTROLLER 9300 ARO/SAT", IP 192.168.0.4) con servidor DNS cautivo. En operación normal (STA), expone la interfaz web de administración y los siguientes endpoints REST protegidos por autenticación HTTP Basic:
•	GET /api/estado — Estado general, telemetría completa, ROE, potencia, ángulos, modo PTT y estado QRP.
•	GET /api/antenas y POST /api/antena — Consulta de las 11 antenas y selección de antena activa (id).
•	POST /api/banda — Selección manual de banda (idx 0..23).
•	GET / POST /api/frecuencia y POST /api/fuente — Lectura/escritura de frecuencia manual y conmutación entre origen CAT (0) o Manual (1).
•	POST /api/motor — Ajuste en caliente de los 9 parámetros de cada motor (ratio, micropasos, pasosPorVueltaMotor, backlash, velocidadMin, velocidadMax, corrienteTB6600, invertirDireccion, habilitado).
•	POST /api/encoder — Ajuste de los 5 parámetros de cada encoder (ppr, ratioDisco, invertir, filtro, habilitado).
•	POST /api/rele — Asignación de máscara de relés RF por antena.
•	GET / POST /api/pttmode y GET / POST /api/qrp — Consulta y configuración del modo de PTT (0..3) y del perfil QRP.
________________________________________
9. Tolerancia a Fallos y Modo Degradado
El Nodo Esclavo monitoriza continuamente todos los buses, sensores, motores y finales de carrera mediante una palabra de estado de 32 bits (flags_sistema). Ante cualquier anomalía en sensores críticos (INA228, ADS1115, BNO085, TCA9555) o deshabilitación de motores, activa automáticamente FLAG_MODO_DEGRADADO, informa al Maestro indicando exactamente el subsistema afectado y mantiene operativas todas las funciones no comprometidas, aplicando redundancia automática mediante encoders mecánicos en caso de fallo de los sensores inerciales.
________________________________________
10. Estructura de Archivos del Proyecto y Despliegue
El código fuente del sistema se organiza en dos proyectos independientes para plataforma ESP32-S3 N16R8 (compilables mediante Arduino IDE / PlatformIO con soporte FreeRTOS y LittleFS), compartiendo los archivos de cabecera comunes:
10.1. Inventario de Ficheros (Firmware v1.0.16)
Archivo	Nodo	Descripción y Responsabilidad
Maestro9300.ino	Maestro	Programa principal del nodo de consola: tareas FreeRTOS (UDP, HMI DWIN, CAT/SC16IS752), máquina de estados de Autotune, control de PTT/optoacoplador, portal cautivo y servidor API REST.
Esclavo9300.ino	Esclavo	Programa principal del nodo remoto: control en lazo cerrado de 4 motores, lectura de 8 encoders (PCNT + ISR IRAM), sensores I2C, watchdog autónomo de enlace, spline cúbico y optimizador dorado de Autotune.
Protocolo9300.h	Ambos	Definición de tramas empaquetadas UDP (__attribute__((packed))), códigos de comando, flags de sistema de 32 bits, direcciones I2C, constantes mecánicas y verificaciones static_assert.
Antenas.h	Ambos	Estructura de datos y funciones inline para la gestión de las 11 antenas configurables (4 fijas + 7 de usuario), máscaras de motores y asignación de bandas.
Bandplan.h	Ambos	Plan de bandas ITU completo para Regiones 1, 2 y 3 (24 bandas desde 2200m hasta 6mm / 47,2 GHz) con aritmética entera de 64 bits (uint64_t).
CAT_Radio.h	Maestro	Motor CAT multiprotocolo sobre UART TTL 3,3 V con sondeo automático y soporte para 7 codecs serie (Icom CI-V, Kenwood ASCII/Legacy/HH, Yaesu ASCII/Binario y Quansheng UV-K5 F4HWN).
PantallaDWIN.h	Maestro	Controlador de pantalla táctil HMI DWIN DMG80480C043_01WTC (800×480 px), mapa de direcciones VP con comprobación de solapamiento en compilación y lectura de eventos táctiles.








10.2. Requisitos de Despliegue y Sincronización
•	Flasheo Sincronizado: Ambos nodos (Maestro y Esclavo) deben programarse con la misma versión de firmware y compartir idéntica clave de cifrado AES-256 (64 caracteres hexadecimales) y puerto UDP para establecer el túnel autenticado.
•	Particionado de Memoria (ESP32-S3 N16R8): Configurar esquema de particiones con soporte LittleFS habilitado en el Nodo Esclavo para el almacenamiento persistente de los 5 perfiles de calibración spline (/perfil_0.bin a /perfil_4.bin).
•	Configuración Inicial: En el primer encendido, conectarse a la red Wi-Fi generada por el Nodo Maestro (SSID: "CONTROLLER 9300 ARO/SAT", IP 192.168.0.4), introducir las credenciales de la red local, la IP fija del Nodo Esclavo y pulsar "Guardar y Reiniciar", seguido de "Enviar configuración al Esclavo" una vez conectados ambos equipos a la LAN.
________________________________________
     
INA228					ADS1115			BNO085
   
AHT20+BMP280						MCP23017
   
TCA9555							NEMA17+Reductora Helicoidal, freno 100Kgr

  			 
Encoder HN102-36E-6 				8 Relés aislados Optoacomplador, 3,3 V 5V 12V 24V tarjeta IO
   
DWIN DMG80480C043_01WTC						ESP32S3 N16R8
   
Regulador DC-DC 4-48v 	          3.3v 10A 			Medidor de viento y dirección 0-360º RS485 Modbus RTU


