# Pulsera v2

Abre **pulsera.v2.ino** en Arduino IDE y selecciona **LOLIN(WEMOS) D1 mini (clone)**. El programa incorpora el panel Wi‑Fi, la lectura del MPU6050, la OLED SSD1306 opcional y el control manual de los dos ERM mediante DRV8833.

**Vista_previa.html** abre en la laptop una demostración de la interfaz con datos simulados. Puedes descargar un CSV de ejemplo. Para medir y accionar motores, abre el panel servido por la placa después de cargar esta versión.

## Medición y CSV

1. Con VM del DRV8833 sin alimentación durante la carga, sube el sketch a tu D1 mini.
2. Abre el Monitor Serie a 115200 baudios. Envía `?` para consultar la red **Pulsera-…**, su clave y la dirección **http://192.168.4.1/**. La clave cambia al reiniciar.
3. Conecta la laptop a esa red y abre la dirección del panel. Aparecen la frecuencia dominante del acelerómetro, su aceleración total RMS en **m/s²** y la velocidad angular RMS del giroscopio en **°/s**.
4. El panel muestra las medias X, Y y Z de ambos sensores. Cada intervalo reúne 2048 muestras tomadas a 1 kHz nominal, aproximadamente 2,05 segundos. La aceleración incluye gravedad. El giroscopio se configura a ±250 °/s, con su desviación de cero propia del sensor.
5. **Descargar CSV** genera una fila por intervalo, con fecha UTC de recepción, origen, modo, identificador de arranque, número de ventana, tiempo del ESP, Hz, las dos magnitudes RMS, las seis medias de los ejes y la calidad de la estimación de frecuencia. El navegador mantiene hasta 720 intervalos por modo y sesión. Una recarga pierde ese historial, por lo que descarga los datos que necesites conservar.

La frecuencia puede quedar vacía cuando el movimiento carece de un pico claro. Las dos magnitudes de los sensores siguen registrándose. Las lecturas medias por eje pueden acercarse a cero durante una oscilación, mientras que su magnitud RMS refleja la actividad.

## Botón de motores

Después de solicitar la descarga de un CSV con al menos una ventana real del arranque actual, el panel habilita **Dar pulso de 300 ms** cuando hay datos recientes y el driver está disponible. Elige **ERM A** o **ERM B** y pulsa una vez, con la pulsera sobre la mesa. Se acciona un motor a la vez y se aplica una pausa mínima de tres segundos. Una orden de red repetida con el mismo identificador se rechaza.

El programa deja los motores apagados al iniciar. Un nFAULT bajo durante la prueba corta la salida y bloquea nuevos pulsos hasta reiniciar tras revisar el montaje. La adquisición descarta la ventana del pulso y espera un segundo para tomar una ventana completa nueva. «Pulso enviado» confirma la ejecución de la orden y requiere comprobar físicamente la vibración.

El panel puede confirmar que solicitó la descarga del CSV. El guardado final del archivo depende del navegador. Los datos simulados mantienen deshabilitado el botón de motores. Esta función de prueba se activa manualmente.

## Conexiones del D1 mini ESP8266

| Señal | Pin |
| --- | --- |
| MPU6050 y OLED SDA | D2 / GPIO4 |
| MPU6050 y OLED SCL | D4 / GPIO2 |
| MPU6050 y OLED VCC | 3V3 |
| MPU6050 y OLED GND | GND común |
| DRV8833 AIN1 / AIN2 | D6 / D7 |
| DRV8833 BIN1 / BIN2 | D5 / D8 |
| DRV8833 nSLEEP | D0 |
| DRV8833 nFAULT | D1, con pull-up externo de 10–12 kΩ a 3V3 |
| ERM A | Entre AOUT1 y AOUT2 |
| ERM B | Entre BOUT1 y BOUT2 |

Verifica la alimentación de VM antes de probar los motores. La combinación del DRV8833 con los C1027BTF03 requiere que la alimentación se mantenga entre **2,7 y 3,3 V**. El pin 3V3 de la placa puede servir si su regulador soporta la placa, los sensores y la corriente de arranque de un motor. El fabricante especifica hasta 100 mA de arranque por ERM a 3,0 V nominal. Si falta margen de corriente, usa una fuente de 3,0 V regulada con límite de corriente y masa común. La salida de 5 V del S09 supera el máximo del motor.

Las conversiones y el orden de las muestras se basan en el [mapa de registros de InvenSense](https://hw101.tbs1.de/mpu6050/doc/MPU-6000-6050-Register-Map.pdf). Los límites eléctricos proceden de las fichas del [DRV8833](https://www.ti.com/lit/ds/symlink/drv8833.pdf) y del [C1027BTF03](https://ineedmicromotors.com/small-vibrating-motor-1027-spring-type/).
