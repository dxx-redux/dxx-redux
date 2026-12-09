/*
 * Auto-download: fetches a netgame's mission when the joining player doesn't have it.
 */

#ifndef _AUTODL_H
#define _AUTODL_H

#include <stddef.h>
#include "pstypes.h"

#ifdef USE_AUTODL
// DMDB's API, unless -autodownload_api names another site with the same API.
#define AUTODL_API_DEFAULT "https://descentmissiondb.com/api/v1"

// Looks up the mission named mission_name (as a netgame names it: the mission file's name without
// its extension) by the host's HOG checksum when it sent one (sha256 not all zeros),
// otherwise by name. Asks the player before downloading, then unpacks the mission into
// missions/dmdb/<id>/. Returns 1 if a mission was installed, 0 if not (the player has been told why).
int autodl_fetch_mission(const char *mission_name, const ubyte *sha256);

// The same in the background, for a host's mission switch while the player keeps playing. One at a time:
//   autodl_bg_start     looks the mission up (LOOKING, then FOUND or FAILED); 0 if it couldn't start
//   autodl_bg_describe  what was found, to ask the player about
//   autodl_bg_download  downloads it (DOWNLOADING, then DOWNLOADED or FAILED)
//   autodl_bg_finish    unpacks it, on the main thread and quickly: 1 if it's installed (DONE)
//   autodl_bg_error     why it FAILED, as a phrase: "couldn't reach DMDB (no answer)"
//   autodl_bg_cancel    stops it and forgets it
// autodl_bg_state says where it is, and never blocks.
enum { AUTODL_BG_IDLE, AUTODL_BG_LOOKING, AUTODL_BG_FOUND, AUTODL_BG_DOWNLOADING, AUTODL_BG_DOWNLOADED, AUTODL_BG_DONE, AUTODL_BG_FAILED };
int autodl_bg_start(const char *mission_name, const ubyte *sha256);
int autodl_bg_state(void);
void autodl_bg_describe(char *out, size_t outlen);
int autodl_bg_download(void);
void autodl_bg_progress(long long *got, long long *total);
int autodl_bg_finish(void);
const char *autodl_bg_error(void);
void autodl_bg_cancel(void);
#endif

#endif
