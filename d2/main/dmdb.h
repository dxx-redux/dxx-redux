/*
 * DMDB, the Descent Mission Database (https://enspiar.com/dmdb): fetching a netgame's mission
 * when the joining player doesn't have it.
 */

#ifndef _DMDB_H
#define _DMDB_H

#include "pstypes.h"

#ifdef USE_DMDB
// DMDB's API. -dmdb_api points the game at another site that answers the same way instead.
#define DMDB_API_DEFAULT "https://enspiar.com/dmdb/api/v1"

// Looks up the mission named mission_name (as a netgame names it: the mission file's name without
// its extension) on DMDB, by the host's HOG checksum when it sent one (sha256 not all zeros),
// otherwise by name. Asks the player before downloading, then unpacks the mission into
// missions/dmdb/<id>/. Returns 1 if a mission was installed, 0 if not (the player has been told why).
int dmdb_fetch_mission(const char *mission_name, const ubyte *sha256);
#endif

#endif
