// ============================================================================
// CONTROLLER 9300 ARO/SAT - GESTIÓN DE ENCODERS INCREMENTALES (Encoders.h)
// Fichero: Encoders.h
// Versión: 1.0.18
// Autor: EA2EBK
// Fecha: Diciembre 2026
// ============================================================================
// Hardware: 8× HN102-36E-6 (1000 PPR) + 4× AM26LV32 (receptores RS-422).
//
// MAPEO:
//   Encoder 0 = Motor C1  → PCNT_0  (GPIO 12/13)
//   Encoder 1 = Motor C2  → PCNT_1  (GPIO 14/21)
//   Encoder 2 = Eje   C1  → PCNT_2  (GPIO 38/39)
//   Encoder 3 = Eje   C2  → PCNT_3  (GPIO 40/41)
//   Encoder 4 = Motor M4  → ISR     (GPIO 1/2)
//   Encoder 5 = Eje   M4  → ISR     (GPIO 10/11)
//   Encoder 6 = Motor M3  → ISR     (GPIO 5/42)
//   Encoder 7 = Eje   M3  → ISR     (GPIO 47/48)
//
// CONVENCIONES:
//   - Los PCNT cuentan AMBOS flancos (×2). Los ISR cuentan solo flancos
//     de subida (×1). Factor aplicado en cuentasPorVueltaEje().
//   - Todas las posiciones son acumulativas (int64_t) y protegidas contra
//     race con portENTER_CRITICAL + portMUX_TYPE. En ESP32-S3 (dual-core)
//     noInterrupts() no basta: solo enmascara el núcleo actual.
//   - El sentido de giro se invierte por encoder con cfg[i].invertir.
//
// THREAD-SAFETY:
//   - Las ISR modifican posMotXX / posEjeXX sin candado (la ISR en sí ya
//     es atómica frente a otras ISR del mismo nivel). Las lecturas y
//     escrituras desde tareas SÍ usan portENTER_CRITICAL.
// ============================================================================
// ============================================================================
// CAMBIOS v1.0.18
// --------------
//  · Sin cambios funcionales. Sólo actualización de versión para unificar
//    el proyecto v1.0.18.
// ============================================================================

#ifndef ENCODERS_9300_H
#define ENCODERS_9300_H

#include <Arduino.h>
#include <driver/pcnt.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "Protocolo9300.h"     // EncoderConfig, flags, CUENTAS_POR_PULSO_*

// ============================================================================
// PINES (con #ifndef para no chocar si el .ino ya los define)
// ============================================================================
#ifndef PIN_C1_MOT_A
#define PIN_C1_MOT_A       12
#endif
#ifndef PIN_C1_MOT_B
#define PIN_C1_MOT_B       13
#endif
#ifndef PIN_C2_MOT_A
#define PIN_C2_MOT_A       14
#endif
#ifndef PIN_C2_MOT_B
#define PIN_C2_MOT_B       21
#endif
#ifndef PIN_C1_EJE_A
#define PIN_C1_EJE_A       38
#endif
#ifndef PIN_C1_EJE_B
#define PIN_C1_EJE_B       39
#endif
#ifndef PIN_C2_EJE_A
#define PIN_C2_EJE_A       40
#endif
#ifndef PIN_C2_EJE_B
#define PIN_C2_EJE_B       41
#endif
#ifndef PIN_M4_MOT_A
#define PIN_M4_MOT_A       1
#endif
#ifndef PIN_M4_MOT_B
#define PIN_M4_MOT_B       2
#endif
#ifndef PIN_M4_EJE_A
#define PIN_M4_EJE_A       10
#endif
#ifndef PIN_M4_EJE_B
#define PIN_M4_EJE_B       11
#endif
#ifndef PIN_M3_MOT_A
#define PIN_M3_MOT_A       5
#endif
#ifndef PIN_M3_MOT_B
#define PIN_M3_MOT_B       42
#endif
#ifndef PIN_M3_EJE_A
#define PIN_M3_EJE_A       47
#endif
#ifndef PIN_M3_EJE_B
#define PIN_M3_EJE_B       48
#endif

// ============================================================================
// CLASE ENCODER MANAGER
// ============================================================================
class EncoderManager {
public:
    // Configuración de los 8 encoders. Persistida en NVS.
    EncoderConfig cfg[8];
    bool          habilitado[8];

    // Posiciones acumuladas (cuentas desde el último homing).
    volatile int64_t posMotC1 = 0, posEjeC1 = 0;
    volatile int64_t posMotC2 = 0, posEjeC2 = 0;
    volatile int64_t posMotM3 = 0, posEjeM3 = 0;
    volatile int64_t posMotM4 = 0, posEjeM4 = 0;

    EncoderManager() {
        _instancia = this;
        inicializarPorDefecto();
    }

    // Restaura la configuración por defecto (PPR 1000, ratio 1.0, sin
    // inversión, habilitados). No toca las posiciones ni los PCNT.
    void inicializarPorDefecto() {
        for (int i = 0; i < 8; i++) {
            cfg[i].ppr        = PPR_ENCODER_DEFECTO;
            cfg[i].ratioDisco = RATIO_DISCO_DEFECTO;
            cfg[i].invertir   = 0;
            cfg[i].filtro     = FILTRO_ENCODER_DEFECTO;
            cfg[i].habilitado = 1;
            habilitado[i]     = true;
        }
    }

    // Configura los 4 PCNT y las 4 ISR. Marca / limpia los flags de error
    // de encoder según cfg[].habilitado. Las posiciones NO se resetean
    // aquí (para eso está reiniciarPosiciones() o el homing).
    void begin(uint64_t& flagsSistema) {
        configPcntUnit(PCNT_UNIT_0, PIN_C1_MOT_A, PIN_C1_MOT_B);
        configPcntUnit(PCNT_UNIT_1, PIN_C2_MOT_A, PIN_C2_MOT_B);
        configPcntUnit(PCNT_UNIT_2, PIN_C1_EJE_A, PIN_C1_EJE_B);
        configPcntUnit(PCNT_UNIT_3, PIN_C2_EJE_A, PIN_C2_EJE_B);

        pinMode(PIN_M4_MOT_A, INPUT); pinMode(PIN_M4_MOT_B, INPUT);
        pinMode(PIN_M4_EJE_A, INPUT); pinMode(PIN_M4_EJE_B, INPUT);
        pinMode(PIN_M3_MOT_A, INPUT); pinMode(PIN_M3_MOT_B, INPUT);
        pinMode(PIN_M3_EJE_A, INPUT); pinMode(PIN_M3_EJE_B, INPUT);

        attachInterrupt(digitalPinToInterrupt(PIN_M4_MOT_A), isrEncMotM4, RISING);
        attachInterrupt(digitalPinToInterrupt(PIN_M4_EJE_A), isrEncEjeM4, RISING);
        attachInterrupt(digitalPinToInterrupt(PIN_M3_MOT_A), isrEncMotM3, RISING);
        attachInterrupt(digitalPinToInterrupt(PIN_M3_EJE_A), isrEncEjeM3, RISING);

        actualizarFlags(flagsSistema);
    }

    // Libera las ISR (los PCNT se desactivan al reiniciar). Llamar antes
    // de un ESP.restart() si se quiere limpieza explícita.
    void end() {
        detachInterrupt(digitalPinToInterrupt(PIN_M4_MOT_A));
        detachInterrupt(digitalPinToInterrupt(PIN_M4_EJE_A));
        detachInterrupt(digitalPinToInterrupt(PIN_M3_MOT_A));
        detachInterrupt(digitalPinToInterrupt(PIN_M3_EJE_A));
        pcnt_counter_pause(PCNT_UNIT_0);
        pcnt_counter_pause(PCNT_UNIT_1);
        pcnt_counter_pause(PCNT_UNIT_2);
        pcnt_counter_pause(PCNT_UNIT_3);
    }

    // Lee los 4 PCNT y suma sus cuentas a las posiciones de los ejes /
    // motores C1 y C2. Llamar periódicamente desde tareaMotores (~10 ms).
    // Los ISR de M3/M4 actualizan directamente, sin pasar por aquí.
    void volcarPCNT() {
        int16_t c0, c1, c2, c3;
        pcnt_get_counter_value(PCNT_UNIT_0, &c0); pcnt_counter_clear(PCNT_UNIT_0);
        pcnt_get_counter_value(PCNT_UNIT_1, &c1); pcnt_counter_clear(PCNT_UNIT_1);
        pcnt_get_counter_value(PCNT_UNIT_2, &c2); pcnt_counter_clear(PCNT_UNIT_2);
        pcnt_get_counter_value(PCNT_UNIT_3, &c3); pcnt_counter_clear(PCNT_UNIT_3);

        if (habilitado[0]) sumarPos(&posMotC1, cfg[0].invertir ? -c0 : c0);
        if (habilitado[1]) sumarPos(&posMotC2, cfg[1].invertir ? -c1 : c1);
        if (habilitado[2]) sumarPos(&posEjeC1, cfg[2].invertir ? -c2 : c2);
        if (habilitado[3]) sumarPos(&posEjeC2, cfg[3].invertir ? -c3 : c3);
    }

    // Helpers atómicos sobre int64_t.
    int64_t leerPos(volatile int64_t* p) {
        portENTER_CRITICAL(&_mux);
        int64_t v = *p;
        portEXIT_CRITICAL(&_mux);
        return v;
    }
    void escribirPos(volatile int64_t* p, int64_t v) {
        portENTER_CRITICAL(&_mux);
        *p = v;
        portEXIT_CRITICAL(&_mux);
    }
    void sumarPos(volatile int64_t* p, int64_t d) {
        portENTER_CRITICAL(&_mux);
        *p += d;
        portEXIT_CRITICAL(&_mux);
    }

    // Devuelve el puntero a la posición del eje de salida de cada motor:
    //   1 → &posEjeC1
    //   2 → &posEjeC2
    //   3 → &posEjeM3
    //   4 → &posEjeM4
    volatile int64_t* punteroPosEje(uint8_t motorId) {
        switch (motorId) {
            case 1: return &posEjeC1;
            case 2: return &posEjeC2;
            case 3: return &posEjeM3;
            case 4: return &posEjeM4;
            default: return nullptr;
        }
    }

    // Índice del encoder de EJE en cfg[] para cada motor:
    //   1 → 2 (EjeC1)
    //   2 → 3 (EjeC2)
    //   3 → 7 (EjeM3)
    //   4 → 5 (EjeM4)
    static uint8_t indiceEncoderEje(uint8_t motorId) {
        switch (motorId) {
            case 1: return 2;
            case 2: return 3;
            case 3: return 7;
            case 4: return 5;
            default: return 0;
        }
    }

    // Cuentas por vuelta completa del encoder de eje:
    //   PPR × factor_cuentas × ratioDisco
    // donde factor_cuentas = CUENTAS_POR_PULSO_PCNT (2) para PCNT y
    // CUENTAS_POR_PULSO_ISR (1) para ISR.
    uint32_t cuentasPorVueltaEje(uint8_t idxEnc) const {
        if (idxEnc >= 8) return 0;
        float ppr   = (float)cfg[idxEnc].ppr;
        float ratio = cfg[idxEnc].ratioDisco;
        if (ppr   <= 0.0f) return 0;
        if (ratio <= 0.0f) ratio = 1.0f;
        float factor = (idxEnc == 2 || idxEnc == 3) ? CUENTAS_POR_PULSO_PCNT
                                                    : CUENTAS_POR_PULSO_ISR;
        float total = ppr * factor * ratio;
        if (total > 4000000000.0f) total = 4000000000.0f;
        return (uint32_t)(total + 0.5f);
    }

    // ¿Está habilitado el encoder?
    bool disponible(uint8_t idEncoder) const {
        if (idEncoder >= 8) return false;
        return cfg[idEncoder].habilitado != 0;
    }

    // Reemplaza la configuración completa (cargada de NVS) y actualiza
    // los flags de error en consecuencia.
    void cargarConfig(const EncoderConfig* nuevaCfg, uint64_t& flagsSistema) {
        if (!nuevaCfg) return;
        memcpy(cfg, nuevaCfg, sizeof(cfg));
        actualizarFlags(flagsSistema);
    }

    // Cambia la configuración de un encoder concreto (cambio en caliente
    // desde el portal del Maestro).
    void setConfig(uint8_t idx, const EncoderConfig& c, uint64_t& flagsSistema) {
        if (idx >= 8) return;
        cfg[idx] = c;
        actualizarFlags(flagsSistema);
    }

    // Sincroniza el array habilitado[] con cfg[].habilitado y actualiza
    // los flags de error de encoder en flagsSistema. Llamado por begin(),
    // cargarConfig() y setConfig().
    void actualizarFlags(uint64_t& flagsSistema) {
        static const uint8_t desplazamientoFlag[8] = { 0, 2, 1, 3, 6, 7, 4, 5 };
        for (int i = 0; i < 8; i++) {
            habilitado[i] = (cfg[i].habilitado != 0);
            uint64_t flag = FLAG_ENCODER_MOTOR_C1_DEG << desplazamientoFlag[i];
            if (!cfg[i].habilitado) flagsSistema |=  flag;
            else                    flagsSistema &= ~flag;
        }
    }

    // Pone a cero todas las posiciones (para homing o reset de fábrica).
    void reiniciarPosiciones() {
        escribirPos(&posMotC1, 0); escribirPos(&posEjeC1, 0);
        escribirPos(&posMotC2, 0); escribirPos(&posEjeC2, 0);
        escribirPos(&posMotM3, 0); escribirPos(&posEjeM3, 0);
        escribirPos(&posMotM4, 0); escribirPos(&posEjeM4, 0);
    }

    // Pone a cero la posición de un motor concreto (para homing).
    void reiniciarPosicionesMotor(uint8_t motorId) {
        switch (motorId) {
            case 1: escribirPos(&posMotC1, 0); escribirPos(&posEjeC1, 0); break;
            case 2: escribirPos(&posMotC2, 0); escribirPos(&posEjeC2, 0); break;
            case 3: escribirPos(&posMotM3, 0); escribirPos(&posEjeM3, 0); break;
            case 4: escribirPos(&posMotM4, 0); escribirPos(&posEjeM4, 0); break;
        }
    }

private:
    static EncoderManager* _instancia;
    portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;

    static void configPcntUnit(pcnt_unit_t unit, int pinA, int pinB) {
        pcnt_config_t pcfg = {
            .pulse_gpio_num = pinA, .ctrl_gpio_num = pinB,
            .lctrl_mode = PCNT_MODE_REVERSE, .hctrl_mode = PCNT_MODE_KEEP,
            .pos_mode = PCNT_COUNT_INC, .neg_mode = PCNT_COUNT_DEC,
            .counter_h_lim = 32767, .counter_l_lim = -32768,
            .unit = unit, .channel = PCNT_CHANNEL_0
        };
        pcnt_unit_config(&pcfg);
        pcnt_counter_clear(unit);
        pcnt_counter_resume(unit);
    }

    // Las ISR modifican posiciones int64_t. Como la ISR ya enmascara
    // interrupciones del mismo nivel, no necesita portENTER_CRITICAL.
    // La lectura desde tareas SÍ lo necesita (ver leerPos).
    static void IRAM_ATTR isrEncMotM4() {
        if (!_instancia || !_instancia->habilitado[4]) return;
        bool b = digitalRead(PIN_M4_MOT_B);
        if (b ^ (_instancia->cfg[4].invertir != 0)) _instancia->posMotM4++;
        else                                        _instancia->posMotM4--;
    }
    static void IRAM_ATTR isrEncEjeM4() {
        if (!_instancia || !_instancia->habilitado[5]) return;
        bool b = digitalRead(PIN_M4_EJE_B);
        if (b ^ (_instancia->cfg[5].invertir != 0)) _instancia->posEjeM4++;
        else                                        _instancia->posEjeM4--;
    }
    static void IRAM_ATTR isrEncMotM3() {
        if (!_instancia || !_instancia->habilitado[6]) return;
        bool b = digitalRead(PIN_M3_MOT_B);
        if (b ^ (_instancia->cfg[6].invertir != 0)) _instancia->posMotM3++;
        else                                        _instancia->posMotM3--;
    }
    static void IRAM_ATTR isrEncEjeM3() {
        if (!_instancia || !_instancia->habilitado[7]) return;
        bool b = digitalRead(PIN_M3_EJE_B);
        if (b ^ (_instancia->cfg[7].invertir != 0)) _instancia->posEjeM3++;
        else                                        _instancia->posEjeM3--;
    }
};

// Definición del singleton (patrón estático para que las ISR puedan
// acceder a la instancia sin pasar por variables globales).
EncoderManager* EncoderManager::_instancia = nullptr;

#endif // ENCODERS_9300_H
