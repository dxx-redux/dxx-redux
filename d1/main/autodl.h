/*
 * Auto-download: fetches a netgame's mission when the joining player doesn't have it.
 */

#ifndef _AUTODL_H
#define _AUTODL_H

#include "pstypes.h"

#ifdef USE_AUTODL
// DMDB's API, unless -autodownload_api names another site with the same API.
#define AUTODL_API_DEFAULT "https://descentmissiondb.com/api/v1"

// Looks up the mission named mission_name (as a netgame names it: the mission file's name without
// its extension) by the host's HOG checksum when it sent one (sha256 not all zeros),
// otherwise by name. Asks the player before downloading, then unpacks the mission into
// missions/dmdb/<id>/. Returns 1 if a mission was installed, 0 if not (the player has been told why).
int autodl_fetch_mission(const char *mission_name, const ubyte *sha256);
#endif

#endif
