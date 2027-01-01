#ifndef APP_PANORAMA_H
#define APP_PANORAMA_H

#include "type.h"

/* Panorama around the center of the active VFO: inactive tract
 * 64 point (±32 step VFO), active. */
#define PANORAMA_POINTS 64u

bool PANORAMA_Start(void);
void PANORAMA_Stop(void);
bool PANORAMA_Active(void);

/* Arrow mode: spectrum, LEFT/RIGHT shoot down
 * point (step = current-step VFO) and tune in to it. VFO. */
void PANORAMA_ToggleArrow(void);
bool PANORAMA_ArrowMode(void);
uint8_t PANORAMA_Cursor(void);
bool PANORAMA_MoveArrow(int8_t dir);

/* One step of brute force per challenge; summon VFO. */
void PANORAMA_Update(void);

uint16_t PANORAMA_Point(uint8_t i);
/* Half-width of view in units 10 Hz (32 step). */
uint32_t PANORAMA_HalfSpan(void);

#endif /* APP_PANORAMA_H */
