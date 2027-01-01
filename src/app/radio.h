#ifndef APP_RADIO_H
#define APP_RADIO_H

#include "type.h"

/* Modulations, accessible BK4829 (how chn_demode_Items drainy CPS). */
typedef enum {
  RADIO_MOD_AM = 0,
  RADIO_MOD_FM,
  RADIO_MOD_USB,
  RADIO_MOD_LSB,
  RADIO_MOD_COUNT,
} RadioMod;

/* Foreground radiofrequency filters (keynote REG_33). */
typedef enum {
  RF_SW_MW = 0,
  RF_30,
  RF_50,
  RF_150,
  RF_430,
  RF_600,
  RF_800,
  RF_COUNT,
} RfFilter;

typedef enum {
  RADIO_TX_MODE_DE_HAM = 0,
  RADIO_TX_MODE_PMR446,
  RADIO_TX_MODE_FREENET,
  RADIO_TX_MODE_DISABLED,
  RADIO_TX_MODE_COUNT,
} RadioTxMode;

/* One independent track: VFO A = RX0/CS0, VFO B = RX1/CS1. */
typedef struct {
  uint32_t f10;  /* unit 10 Hz */
  uint8_t filter; /* RfFilter, hand-button BAND */
  uint8_t mod;    /* RadioMod */
  uint8_t bw;     /* BK4819_FilterBandwidth_t */
  uint8_t step;   /* step-table */
  uint8_t gain;   /* reinforcement/ATT BK4819 */
  uint8_t sql_value; /* noisemaker 0..11 */
  bool sql_open;  /* noisemaker (AF mute) */
} Vfo;

extern Vfo gVfo[2];
extern uint8_t gActiveVfo;

void RADIO_Init(void);
/* Restoration of preserved VFO (later RADIO_Init): check values
 * both-track. */
void RADIO_Restore(const Vfo *a, const Vfo *b, uint8_t active);
/* Complete adjustment of both paths. */
void RADIO_Apply(void);
/* Reconstruction of the active tract only (step, frequency input). */
void RADIO_Retune(void);

void RADIO_NextStep(int8_t dir);
void RADIO_NextFilter(int8_t dir); /* BAND */
void RADIO_NextMod(void);
void RADIO_NextBandwidth(void);
void RADIO_NextStepSize(void);
void RADIO_NextReceiver(void);     /* A/B */
void RADIO_ToggleSquelch(uint8_t vfo);
bool RADIO_TuneTo(uint32_t f10);
RadioTxMode RADIO_TxMode(void);
void RADIO_SetTxMode(uint8_t mode);
const char *RADIO_TxModeName(uint8_t mode);
/* PTT is FM-only and additionally constrained by the selected TX profile. */
bool RADIO_TxFrequencyAllowed(uint32_t f10);
bool RADIO_TxStart(void);
void RADIO_TxStop(void);
bool RADIO_TxActive(void);

/* Direct setting of active parameters VFO (radio). */
void RADIO_SetMod(uint8_t mod);
void RADIO_SetBandwidth(uint8_t bw);
void RADIO_SetStep(uint8_t step);
uint8_t RADIO_SquelchValue(void);
void RADIO_SetSquelchValue(uint8_t v);
uint8_t RADIO_GainIndex(void);
void RADIO_SetGainIndex(uint8_t idx);

void RADIO_Poll(void);
/* Disabling the periodic survey RSSI screen-drawing. */
void RADIO_ToggleRssiUpdates(void);
void RADIO_SetRssiUpdates(bool on);
bool RADIO_RssiUpdatesEnabled(void);
uint16_t RADIO_RssiRawAt(uint8_t vfo);
uint8_t RADIO_NoiseAt(uint8_t vfo);
uint8_t RADIO_GlitchAt(uint8_t vfo);
int16_t RADIO_RssiDbmAt(uint8_t vfo);
/* Opening of the flag noise maker RX chip (BK4819 REG_0C bit1) — how k1-fw
 * RADIO_CheckSquelch (chip-bar, not UI-flag sql_open). */
bool RADIO_SquelchOpen(uint8_t i);

/* Scanner.: single-track management RADIO_Apply(). */
void RADIO_VfoTune(uint8_t vfo, uint32_t f10);
/* Foreground autofilter for frequency (writer REG_33 shift-only). */
void RADIO_VfoAutoFilter(uint8_t vfo, uint32_t f10);
void RADIO_VfoSetAudio(uint8_t vfo, bool on);
/* Recalculate AUDIO_PA_EN by current sound sources (BK/RDA). */
void RADIO_RefreshAudio(void);
void RADIO_VfoSetFilter(uint8_t vfo, uint8_t filter);
uint16_t RADIO_VfoRssi(uint8_t vfo);
void RADIO_VfoMeasure(uint8_t vfo, uint16_t *rssi, uint8_t *noise,
                      uint8_t *glitch);

/* Multi-band scanning: prepare (exit HF-regime,
 * FM/12k, mute) and apply the selected VFO range. */
void RADIO_ScanPrepare(void);
void RADIO_ApplyBand(uint32_t f10, uint8_t step_idx);
/* Best. RF-Frequency filter on a particular receiver. */
uint8_t RADIO_ScanFilter(uint8_t vfo, uint32_t f10);

uint32_t RADIO_Freq(void);
uint32_t RADIO_StepF10(void);
uint32_t RADIO_StepF10At(uint8_t step);
uint8_t RADIO_StepCount(void);

const char *RADIO_BandName(void);
const char *RADIO_ModName(uint8_t mod);
const char *RADIO_BandwidthName(uint8_t bw);
const char *RADIO_StepName(uint8_t step);
const char *RADIO_FilterName(uint8_t filter);

/* Active. VFO It now serves RDA5807 (FM 76..108 MHz). */
bool RADIO_IsRda(void);
/* Active. VFO into HF-mode: RX1 heterodin (TX), scan. */
bool RADIO_HfActive(void);
/* HF-path: RX0 on IF, RX1-heterodyne f + IF (analyzer). */
void RADIO_HfTune(uint32_t f10);
/* Easy restructuring HF: only RX1-heterodyne (RX0 stays IF/AM).
 * For the scanner. HF-broadcasting; requires already on HF-regime. */
void RADIO_HfScanTune(uint32_t f10);
void RADIO_HfSetAudio(bool on);

/* Multiwatch: switched off — along AF We only listen to active VFO (inactive
 * muffled, his sql_open don't touch); included — both ways
 * noisemakers. Long switch. MENU into VFO. */
bool RADIO_MultiwatchOn(void);
void RADIO_SetMultiwatch(bool on);

/* Inactive BK-quench (REG_30=0), if not involved VFO.
 * RADIO_ForceReceiver keeps track on for panorama; RADIO_ReceiverOn —
 * nutritionist, RADIO_ReceiverReg30 — realism
 * diagnostic register UART. */
void RADIO_ForceReceiver(uint8_t i, bool on);
bool RADIO_ReceiverOn(uint8_t i);
uint16_t RADIO_ReceiverReg30(uint8_t i);
uint16_t RADIO_ReceiverReg(uint8_t i, uint8_t reg);
bool RADIO_PaOn(void);

#endif /* APP_RADIO_H */
