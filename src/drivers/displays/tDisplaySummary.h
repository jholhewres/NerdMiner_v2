#ifndef T_DISPLAY_SUMMARY_H
#define T_DISPLAY_SUMMARY_H

#include <TFT_eSPI.h>

// Summary and startup screens. They draw on the shared sprite and push only
// the areas that changed.
void summaryInit(TFT_eSPI &tft, TFT_eSprite &sprite);
void summaryDraw(unsigned long mElapsed, bool fullRedraw);
void summaryAnimate(unsigned long frame);
void startupDraw(const char *status);

#ifdef SCREEN_DUMP
void dumpScreens(); // prints test screens on the serial port
#endif

#endif // T_DISPLAY_SUMMARY_H
