#pragma once
enum Gesture { GESTURE_NONE, GESTURE_PREV, GESTURE_NEXT, GESTURE_HOLD };
void    startTouch();
Gesture readGesture();   // call often; every gesture is returned once
int     holdPercent();   // progress of the current hold, 0 = none
