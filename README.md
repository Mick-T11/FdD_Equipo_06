<div align="center">

# Pulsera para el estudio del temblor de mano

### Equipo 06 · Fundamentos de Diseño
**Universidad Peruana Cayetano Heredia**  
Ingeniería Informática / Industrial · 2026-2

**Sensores de movimiento · Diseño 3D · Electrónica · Análisis de señales**

[Explorar el proyecto](Proyecto) · [Documentación del curso](Fundamento%20de%20dise%C3%B1o) · [Recursos](Recursos) · [Seguimiento](https://github.com/Mick-T11/FdD_Equipo_06/issues)

---

<img src="Recursos/Im%C3%A1genes/imagen%20grupal.jpeg" alt="Fotografía del Equipo 06 de Fundamentos de Diseño" width="720">

*Diseñamos, documentamos y construimos un prototipo académico de pulsera.*

</div>

## El proyecto

Desarrollamos una **pulsera experimental para registrar y analizar el movimiento de la mano**, visualizar señales y explorar una respuesta vibratoria controlada. El proyecto integra una carcasa impresa en 3D, sensores, un microcontrolador y una aplicación de adquisición de datos.

Partimos de una pregunta de diseño: **¿cómo construir una herramienta portátil, cómoda y accesible para estudiar el temblor de mano y diferenciarlo del movimiento voluntario?**

> **Estado: prototipo en desarrollo.** La integración física y la validación con datos reales siguen pendientes. La eficacia para reducir el temblor no ha sido demostrada y el prototipo no realiza diagnósticos.

## Explora el repositorio

| Área | Qué encontrarás | Acceso |
| :--- | :--- | :--- |
| **Metodología de diseño** | Investigación, problemática y documentación del curso | [Fundamento de diseño](Fundamento%20de%20dise%C3%B1o) |
| **Módulo mecánico** | Bocetos, geometría y archivos del diseño de la pulsera | [Diseño mecánico](Proyecto/M%C3%B3duloMec%C3%A1nico) |
| **Módulo electrónico** | Esquemas y documentación de los componentes | [Electrónica](Proyecto/M%C3%B3duloElectr%C3%B3nico) |
| **Módulo de software** | Carpeta destinada al código y su documentación | [Software](Proyecto/M%C3%B3duloSoftware) |
| **Recursos** | Imágenes, presentaciones y material de apoyo | [Ver recursos](Recursos) |

## Arquitectura del prototipo

| Entrada | Procesamiento | Salida |
| :---: | :---: | :---: |
| **MPU6050** — movimiento | **Wemos ESP32 Mini** | **OLED 0,96″** — estado y avisos |
| **FSR400 + resistencia de 12 kΩ** — contacto | Adquisición, análisis y condiciones de habilitación | **DRV8833 + dos motores** — actuación vibratoria |

### Componentes de la revisión actual

| Función | Componente |
| :--- | :--- |
| Control principal | Wemos ESP32 Mini |
| Medición de movimiento | MPU6050, acelerómetro y giroscopio |
| Detección de contacto | FSR400 con divisor resistivo de 12 kΩ |
| Interfaz del usuario | Pantalla OLED de 0,96″ |
| Control de actuadores | DRV8833 |
| Actuadores | Dos motores C1027BTF03, nominales de 3 V |
| Batería y carga | LiPo de 3,7 V y módulo TP4056 USB-C con protección |
| Conversión de alimentación | Módulo S09 de salida fija de 5 V; alimentación de los motores por resolver por separado |
| Estructura | Carcasa, tapas y soportes modelados en Onshape |

**Montaje previsto:** módulos unidos con cables dentro de la carcasa impresa. La salida de 5 V del S09 no debe conectarse directamente a los motores de 3 V.

## Software y aprendizaje automático

El desarrollo contempla **registro de señales en CSV, visualización de ondas y clasificación de movimiento**. La interfaz permite estudiar las señales antes de integrar la actuación en el dispositivo.

Las condiciones de diseño del control son:

1. **Diferenciar movimiento voluntario y posible temblor.** Mover la mano no debe activar automáticamente los motores.
2. **Comprobar el contacto.** La actuación solo se habilita dentro de límites calibrados del FSR400.
3. **Bloquear si la pulsera se afloja.** Detener los motores y mostrar en la OLED un aviso como «Ajusta la correa».
4. **Limitar la actuación.** Aplicar límites de intensidad, duración y pausas entre pulsos.

El aprendizaje automático se plantea a partir de **registros etiquetados**. Los datos sintéticos sirven para demostrar la interfaz; el entrenamiento y la evaluación del modelo con datos reales siguen pendientes. La versión de firmware preparada inicialmente para Arduino Nano ESP32 requiere adaptación y comprobación para la **Wemos ESP32 Mini**, que es la placa actual.

## Avance y próximos pasos

| Frente | Avance documentado | Pendiente |
| :--- | :--- | :--- |
| Diseño mecánico | Modelado de carcasa, tapas y soportes; piezas enviadas a impresión | Comprobar montaje real, holguras y cableado |
| Electrónica | Revisión del esquema con Wemos, S09 y resistencia de 12 kΩ | Completar alimentación autónoma de los motores y verificar conexiones |
| Software | Aplicación de adquisición y visualización preparada | Adaptar firmware a Wemos y validar con el hardware |
| Aprendizaje automático | Flujo de trabajo propuesto y herramientas de entrenamiento | Recolectar datos, entrenar y evaluar el modelo |
| Validación | Requisitos de contacto y actuación definidos | Calibración del FSR, pruebas de movimiento y mediciones eléctricas |

## Nuestro equipo

| | Integrante | Responsabilidad | Intereses |
| :---: | :--- | :--- | :--- |
| <img src="Recursos/Im%C3%A1genes/lider.jpeg" alt="Kevin Canchari Condori" width="80"> | **Kevin Canchari Condori** | Líder del equipo | Procesos industriales y ciencia de datos |
| <img src="Recursos/Im%C3%A1genes/elio.png" alt="Elio Mauro Melgarejo Rosario" width="80"> | **Elio Mauro Melgarejo Rosario** | Responsable de investigación | Gestión de procesos, diseño, apps y videojuegos |
| <img src="Recursos/Im%C3%A1genes/mickele.jpeg" alt="Mickele Carlos Torres Velazco" width="80"> | **Mickele Carlos Torres Velazco** | Diseño del prototipo | Diseño de prototipos y programación |
| <img src="Recursos/Im%C3%A1genes/foto_paul.png" alt="Paul Nole Pazos" width="80"> | **Paul Nole Pazos** | Documentación | Videojuegos y programación |

## Diseño con impacto

Somos estudiantes de Ingeniería Informática e Industrial y aplicamos la metodología de diseño para desarrollar una solución con enfoque social y tecnológico. Estos son los ODS que orientan el proyecto:

| ODS | Relación con nuestro trabajo |
| :--- | :--- |
| **3 · Salud y bienestar** | Explorar herramientas accesibles para el estudio del movimiento de la mano. Meta de referencia: 3.8. |
| **9 · Industria, innovación e infraestructura** | Integrar sensores, electrónica, software y fabricación digital. Meta de referencia: 9.5. |
| **10 · Reducción de las desigualdades** | Considerar accesibilidad y disponibilidad local de componentes. Meta de referencia: 10.2. |
| **12 · Producción y consumo responsables** | Diseñar piezas reparables y aprovechar módulos y recursos de fabricación. Meta de referencia: 12.5. |

---

<div align="center">

**Equipo 06 · Universidad Peruana Cayetano Heredia**  
Fundamentos de Diseño · 2026-2

[Proyecto](Proyecto) · [Issues y seguimiento](https://github.com/Mick-T11/FdD_Equipo_06/issues) · [Licencia MIT](LICENSE)

</div>
