#ifndef _UPDATE_H
#define _UPDATE_H

#include "event.h"

// Asks GitHub for the newest version, without holding the game up. Call it before arch_init()
void update_look(void);

// The main menu's line that says there's one, if there is
void update_draw(void);

// The main menu's events, for U and clicks on that line. What the menu's own handler should return, or 0 to carry on:
// -2 closes the game, which then starts again updated
int update_event(d_event *event);

#endif
