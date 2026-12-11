# CONTROLES DE ENTREGA OBLIGATORIOS

---

## 🔌 Check de Control Obligatorio 1
### Conexiones y Serialización

**Objetivos:**

- Garantizar que los alumnos hayan implementado la arquitectura de red y ruteo de mensajes básica.
- El Planificador, la Placa y el Storage deben poder inicializar sus servidores multihilo.
- El Core debe lograr conectarse de forma exitosa al Planificador y a la Placa, realizar un Handshake inicial para identificarse y enviar/recibir un paquete de mensajes serializado como prueba.

---

## ⚙️ Check de Control Obligatorio 2
### Planificación y Ejecución Básica

**Objetivos:**

- Integrar el ciclo de instrucción en el Core (aún sin memoria de datos ni MMU).
- El Planificador deberá gestionar la cola de Jobs y demostrar el correcto cambio de contexto (Context Switch) evaluando los algoritmos de planificación a corto plazo (FIFO, RR).

---

## 🧠 Check de Control Obligatorio 3
### Memoria, Paginación y Servicios, Storage

**Objetivos:**

- Habilitar la MMU del Core para traducir direcciones y reportar Page Faults.
- En la Placa, implementar tablas de páginas, paginación bajo demanda, algoritmo de reemplazo y Offload (Swap).
- En el Planificador, implementar los servicios I/O bloqueantes.
- En el Storage, implementar el formateo del volumen y los comandos locales.

---

## 💾 Check de Control Obligatorio 4
### Storage, Filesystem y Persistencia

**Objetivos:**

- **Storage:** implementar todas las solicitudes que puedan llegar del Planificador.
- **Storage:** implementar la funcionalidad de Journaling.

---