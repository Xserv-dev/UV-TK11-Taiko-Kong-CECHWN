#ifndef APP_CONSOLE_H
#define APP_CONSOLE_H

/* Textual debugging commands UART (115200 8N1, RX = A24).
 * CONSOLE_Init() postulate keyboard_init(), returner A24
 * into GPIO; Otherwise it won't work.. */
void CONSOLE_Init(void);
void CONSOLE_Poll(void);

#endif /* APP_CONSOLE_H */
