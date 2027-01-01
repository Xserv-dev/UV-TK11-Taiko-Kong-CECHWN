#ifndef APP_ANALYSER_H
#define APP_ANALYSER_H

#include "../driver/keyboard.h"
#include "type.h"

/* Spectrum analyzer: The first receiver will swipe the selected range, second
 * hears the signals found (unlike k1-fw pass doesn't stop). */
bool ANALYSER_IsActive(void);
bool ANALYSER_Start(void);
void ANALYSER_Stop(void);
void ANALYSER_HandleKey(KEY_Code_t key, KEY_State_t event);
void ANALYSER_Update(void);
void ANALYSER_Render(void);

#endif /* end of include guard: APP_ANALYSER_H */
