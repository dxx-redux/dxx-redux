/*
 * Mission switch: the host of a netgame moves everyone to another mission without ending the game.
 * See mswitch.c.
 */

#ifndef _MSWITCH_H
#define _MSWITCH_H

#include "pstypes.h"

// How a player or observer stands with the mission being switched to (UPID_MSWITCH_STATUS).
#define MSWITCH_NONE     0 // no answer: a build that can't switch missions, or gone
#define MSWITCH_READY    1 // has the mission
#define MSWITCH_CAN_GET  2 // doesn't have it, but can download it
#define MSWITCH_GETTING  3 // is downloading it
#define MSWITCH_CANT     4 // doesn't have it and can't get it: will leave at the switch

// Whether the host can switch missions now (for the Esc menu).
int mswitch_host_can_switch(void);
// The host sets the game up again, picks a mission and a level, sees who can follow, and switches.
void mswitch_host_menu(void);

// Whether a switch is under way (no one may join then).
int mswitch_busy(void);
// The level is ending for a switch (the reactor still standing): the scores screen needs endlevel packets all the same
int mswitch_ending(void);
// Each frame of a netgame: downloads, answers, and ending the level when it's time. 1 if it ended the level
// (or left the game), and the rest of the frame is to be skipped.
int mswitch_frame(void);
// From AdvanceLevel, once the level has ended for everyone: -1 if no switch is due; otherwise loads the
// new mission and starts its level, and returns what AdvanceLevel returns (1 if the game is over for us).
int mswitch_advance_level(void);
// Forgets any switch (leaving or starting a game).
void mswitch_reset(void);

// From the network code.
void mswitch_got_query(const char *mission, const ubyte *sha256);
void mswitch_got_status(int pnum, int obsnum, int status);
void mswitch_do_message(const ubyte *buf);

#endif
