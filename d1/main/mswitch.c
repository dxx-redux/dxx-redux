/*
 * Mission switch: the host of a netgame moves everyone to another mission without ending the game.
 *
 * 1. From the Esc menu (mswitch_host_menu) the host sets the game up again (game type, players, advanced
 *    options: net_udp_mswitch_options), then picks a mission and a level.
 * 2. The host asks each player and observer (UPID_MSWITCH_QUERY) whether it has that mission. A build
 *    without this feature drops the packet as unknown and never answers: the host is told who, and those
 *    are dropped if it goes ahead, since they couldn't follow.
 * 3. MULTI_MISSION_SWITCH, phase MSWITCH_PREPARE, tells everyone the mission, level, game type and
 *    difficulty. Whoever doesn't have the mission is asked whether to download it (auto-download), and
 *    gets it in the background while still playing. Each reports how it stands (UPID_MSWITCH_STATUS)
 *    every second.
 * 4. When everyone has it (or can't get it), or after MSWITCH_WAIT, the host sends phase MSWITCH_GO.
 *    Everyone ends the level as usual, with the scores, and AdvanceLevel loads the new mission and starts
 *    its level instead of the next one (mswitch_advance_level). The level sync that follows is the usual
 *    one, and carries the host's other new settings. Whoever couldn't get the mission leaves the game
 *    instead.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "mswitch.h"
#include "multi.h"
#include "net_udp.h"
#include "mission.h"
#include "autodl.h"
#include "sha256.h"
#include "newmenu.h"
#include "window.h"
#include "game.h"
#include "gameseq.h"
#include "endlevel.h"
#include "cntrlcen.h"
#include "object.h"
#include "player.h"
#include "hudmsg.h"
#include "timer.h"
#include "text.h"
#include "args.h"
#include "strutil.h"
#include "console.h"
#include "dxxerror.h"

#define MSWITCH_PREPARE 0
#define MSWITCH_GO      1

#define MSWITCH_QUERY_TIME   (F1_0 * 3)    // how long the host waits for answers
#define MSWITCH_WAIT         (F1_0 * 180)  // how long the host waits for downloads before switching anyway
#define MSWITCH_STATUS_EVERY (F1_0)        // how often a player says how it stands
#define MSWITCH_NOTE_EVERY   (F1_0 * 5)    // how often the host and downloaders say how it goes
#define MSWITCH_LEAVE_TIME   (F1_0 * 2)    // how long the host gives those who can't follow to leave, at the switch

enum { MS_IDLE, MS_PREPARE, MS_GO };

static struct
{
	int phase;
	char mission[9];
	ubyte sha256[SHA256_DIGEST_LEN];
	int level;
	int gamemode, difficulty;  // what the new level is played as (NETGAME_*, and the difficulty)
	int ending;                // the level is being ended for the switch
	int asking;                // the host is asking who can follow, or deciding
	// host
	char title[MISSION_NAME_LEN + 1];
	ubyte player_status[MAX_PLAYERS];
	ubyte obs_status[MAX_OBSERVERS];
	fix64 since, last_note, last_query, go_at;
	// player or observer
	int status;
	fix64 last_status;
	int asked;                 // asked the player whether to download
	newmenu *prompt;
} ms;

// The last query's answer, so repeated queries for the same mission don't search the missions again.
static char queried_mission[9];
static int queried_status;

static int can_autodownload(void)
{
#ifdef USE_AUTODL
	return !GameArg.MplNoAutoDownload;
#else
	return 0;
#endif
}

void mswitch_reset(void)
{
	if (ms.prompt)
		window_close(newmenu_get_window(ms.prompt));
#ifdef USE_AUTODL
	autodl_bg_cancel();
#endif
	memset(&ms, 0, sizeof(ms));
	queried_mission[0] = 0;
}

int mswitch_busy(void)
{
	return ms.phase != MS_IDLE || ms.asking;
}

int mswitch_ending(void)
{
	return ms.ending;
}

/* ---------- messages ---------- */

static void send_message(int phase)
{
	ubyte buf[3 + 9 + SHA256_DIGEST_LEN + 2];

	memset(buf, 0, sizeof(buf));
	buf[0] = MULTI_MISSION_SWITCH;
	buf[1] = (ubyte)phase;
	buf[2] = (ubyte)ms.level;
	memcpy(buf + 3, ms.mission, 8);
	memcpy(buf + 12, ms.sha256, SHA256_DIGEST_LEN);
	buf[44] = (ubyte)ms.gamemode;
	buf[45] = (ubyte)ms.difficulty;
	multi_send_data(buf, sizeof(buf), 2);
	mswitch_do_message(buf); // and the host does as it says too
}

static void send_status(void)
{
	if (multi_i_am_master())
		return;
	net_udp_mswitch_send_status(ms.status);
	ms.last_status = timer_query();
}

// The query asks only whether the player has a mission of that name; the checksum matters when downloading it.
void mswitch_got_query(const char *mission, const ubyte *sha256)
{
	(void)sha256;
	if (multi_i_am_master())
		return;
	if (d_stricmp(mission, queried_mission) || !queried_mission[0])
	{
		snprintf(queried_mission, sizeof(queried_mission), "%s", mission);
		queried_status = mission_is_installed(mission) ? MSWITCH_READY : can_autodownload() ? MSWITCH_CAN_GET : MSWITCH_CANT;
	}
	net_udp_mswitch_send_status(queried_status);
}

void mswitch_got_status(int pnum, int obsnum, int status)
{
	if (!multi_i_am_master() || status < MSWITCH_READY || status > MSWITCH_CANT)
		return;
	if (pnum >= 0 && pnum < MAX_PLAYERS)
		ms.player_status[pnum] = (ubyte)status;
	else if (obsnum >= 0 && obsnum < MAX_OBSERVERS)
		ms.obs_status[obsnum] = (ubyte)status;
}

void mswitch_do_message(const ubyte *buf)
{
	int phase = buf[1];

	if (phase == MSWITCH_PREPARE)
	{
		if (ms.phase != MS_IDLE)
			return;
		ms.phase = MS_PREPARE;
		ms.level = buf[2];
		memcpy(ms.mission, buf + 3, 8);
		ms.mission[8] = 0;
		memcpy(ms.sha256, buf + 12, SHA256_DIGEST_LEN);
		ms.gamemode = buf[44];
		ms.difficulty = buf[45];
		ms.since = ms.last_note = timer_query();
		if (multi_i_am_master())
			return;

		HUD_init_message(HM_MULTI, "%s is switching to mission %s, level %d", Players[multi_who_is_master()].callsign,
			ms.mission[0] ? ms.mission : "Descent", ms.level); // the built-in mission's file has no name
#ifdef NETGAME_HOARD
		if ((ms.gamemode == NETGAME_HOARD || ms.gamemode == NETGAME_TEAM_HOARD) && !HoardEquipped())
		{
			HUD_init_message_literal(HM_MULTI, "The game becomes Hoard, which you don't have: you'll leave at the switch.");
			ms.status = MSWITCH_CANT;
		}
		else
#endif
		if (mission_is_installed(ms.mission))
			ms.status = MSWITCH_READY;
#ifdef USE_AUTODL
		else if (can_autodownload() && autodl_bg_start(ms.mission, ms.sha256))
		{
			ms.status = MSWITCH_GETTING;
			HUD_init_message_literal(HM_MULTI, "You don't have that mission: looking for it...");
		}
#endif
		else
		{
			ms.status = MSWITCH_CANT;
			HUD_init_message_literal(HM_MULTI, "You don't have that mission, and will leave when it starts.");
		}
		send_status();
	}
	else if (phase == MSWITCH_GO)
	{
		if (ms.phase != MS_PREPARE)
			return;
		ms.phase = MS_GO;
		ms.go_at = timer_query();
	}
}

/* ---------- the host ---------- */

int mswitch_host_can_switch(void)
{
	return (Game_mode & GM_NETWORK) && multi_i_am_master() && Network_status == NETSTAT_PLAYING &&
		ms.phase == MS_IDLE && !ms.asking && !Endlevel_sequence && !Control_center_destroyed;
}

// Whether the host can still go ahead after asking the players (as mswitch_host_can_switch, but mid-ask).
static int host_can_go_on(void)
{
	return (Game_mode & GM_NETWORK) && multi_i_am_master() && Network_status == NETSTAT_PLAYING &&
		ms.phase == MS_IDLE && !Endlevel_sequence && !Control_center_destroyed;
}

static int query_poll(newmenu *menu, d_event *event, void *userdata)
{
	fix64 now = timer_query();
	int i, waiting = 0;

	(void)menu;
	(void)userdata;
	if (event->type != EVENT_WINDOW_DRAW)
		return 0;
	for (i = 1; i < N_players; i++)
		if (Players[i].connected != CONNECT_DISCONNECTED && ms.player_status[i] == MSWITCH_NONE)
		{
			waiting++;
			if (now - ms.last_query > F1_0 / 2)
				net_udp_mswitch_send_query(i, -1, ms.mission, ms.sha256);
		}
	for (i = 0; i < Netgame.max_numobservers; i++)
		if (Netgame.observers[i].connected && ms.obs_status[i] == MSWITCH_NONE)
		{
			waiting++;
			if (now - ms.last_query > F1_0 / 2)
				net_udp_mswitch_send_query(-1, i, ms.mission, ms.sha256);
		}
	if (now - ms.last_query > F1_0 / 2)
		ms.last_query = now;
	if (!waiting || now - ms.since > MSWITCH_QUERY_TIME)
		return -2;
	return 0;
}

// Adds a name to a list ("A, B") in out.
static void add_name(char *out, size_t outlen, const char *name)
{
	size_t n = strlen(out);

	snprintf(out + n, outlen - n, "%s%s", n ? ", " : "", name);
}

static void host_picked(const char *filename, const char *title, const ubyte *sha256)
{
	newmenu_item m[2];
	char level_text[4] = "1", text[1024];
	char old[256] = "", getting[256] = "", cant[256] = "";
	int i, level, choice;

	if (!mswitch_host_can_switch())
		return;
	if (strlen(filename) > 8)
	{
		nm_messagebox(NULL, 1, TXT_OK, "%s can't be used in a netgame:\nits file name is longer\nthan 8 letters.", title);
		return;
	}

	memset(m, 0, sizeof(m));
	m[0].type = NM_TYPE_TEXT;
	m[0].text = "Start at level:";
	m[1].type = NM_TYPE_INPUT;
	m[1].text = level_text;
	m[1].text_len = 3;
	if (newmenu_do("Change Mission", (char *)title, 2, m, NULL, NULL) < 0)
		return;
	level = atoi(level_text);
	if (level < 1 || level > MAX_LEVELS_PER_MISSION)
		level = 1;

	// Who can follow?
	memset(&ms, 0, sizeof(ms));
	snprintf(ms.mission, sizeof(ms.mission), "%s", filename);
	snprintf(ms.title, sizeof(ms.title), "%s", title);
	memcpy(ms.sha256, sha256, SHA256_DIGEST_LEN);
	ms.level = level;
	ms.since = timer_query();
	ms.last_query = 0;
	ms.asking = 1; // no one joins until it's decided: they wouldn't have been asked
	memset(m, 0, sizeof(m));
	m[0].type = NM_TYPE_TEXT;
	m[0].text = "Asking the players...";
	newmenu_do(NULL, "Change Mission", 1, m, query_poll, NULL);
	if (!host_can_go_on())
	{
		memset(&ms, 0, sizeof(ms));
		return;
	}

	for (i = 1; i < N_players; i++)
	{
		if (Players[i].connected == CONNECT_DISCONNECTED)
			continue;
		switch (ms.player_status[i])
		{
			case MSWITCH_NONE: add_name(old, sizeof(old), Players[i].callsign); break;
			case MSWITCH_CAN_GET: add_name(getting, sizeof(getting), Players[i].callsign); break;
			case MSWITCH_CANT: add_name(cant, sizeof(cant), Players[i].callsign); break;
		}
	}
	for (i = 0; i < Netgame.max_numobservers; i++)
	{
		if (!Netgame.observers[i].connected)
			continue;
		switch (ms.obs_status[i])
		{
			case MSWITCH_NONE: add_name(old, sizeof(old), Netgame.observers[i].callsign); break;
			case MSWITCH_CAN_GET: add_name(getting, sizeof(getting), Netgame.observers[i].callsign); break;
			case MSWITCH_CANT: add_name(cant, sizeof(cant), Netgame.observers[i].callsign); break;
		}
	}

	snprintf(text, sizeof(text), "Switch everyone to %s,\nlevel %d? This level ends now.", title, level);
	if (net_udp_mswitch_gamemode() != Netgame.gamemode)
		snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n\nThe game becomes %s.", net_udp_gamemode_name(net_udp_mswitch_gamemode()));
	if (getting[0])
		snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n\nThey'll download it first:\n%s", getting);
	if (cant[0])
		snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n\nThey don't have it and will leave:\n%s", cant);
	if (old[0])
		snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n\nTheir game can't switch missions,\nso they'll be dropped:\n%s", old);
	choice = nm_messagebox("Change Mission", 2, "Switch", "Cancel", "%s", text);
	if (choice != 0 || !host_can_go_on())
	{
		memset(&ms, 0, sizeof(ms));
		return;
	}
	ms.asking = 0;
	ms.gamemode = net_udp_mswitch_gamemode();
	ms.difficulty = net_udp_mswitch_difficulty();

	// Go: drop whoever can't follow, then tell everyone.
	for (i = 1; i < N_players; i++)
		if (Players[i].connected != CONNECT_DISCONNECTED && ms.player_status[i] == MSWITCH_NONE)
			net_udp_mswitch_drop(i, -1);
	for (i = 0; i < Netgame.max_numobservers; i++)
		if (Netgame.observers[i].connected && ms.obs_status[i] == MSWITCH_NONE)
			net_udp_mswitch_drop(-1, i);
	// Those who can download it are now counted as downloading, until they report that they have it (or can't).
	for (i = 0; i < MAX_PLAYERS; i++)
		if (ms.player_status[i] == MSWITCH_CAN_GET)
			ms.player_status[i] = MSWITCH_GETTING;
	for (i = 0; i < MAX_OBSERVERS; i++)
		if (ms.obs_status[i] == MSWITCH_CAN_GET)
			ms.obs_status[i] = MSWITCH_GETTING;
	con_printf(CON_NORMAL, "Mission switch: to %s (%s), level %d\n", title, ms.mission, level);
	send_message(MSWITCH_PREPARE);
	HUD_init_message(HM_MULTI, "Switching to %s, level %d", title, level);
}

void mswitch_host_menu(void)
{
	if (!mswitch_host_can_switch())
		return;
	// The game's settings first: its type decides which missions there are to pick from
	if (!net_udp_mswitch_options() || !mswitch_host_can_switch())
		return;
	select_mission_to_switch(net_udp_mswitch_gamemode() != NETGAME_COOPERATIVE, host_picked);
}

// Host, while preparing: how many are still getting the mission.
static int host_waiting_for(void)
{
	int i, waiting = 0;

	for (i = 1; i < N_players; i++)
		if (Players[i].connected != CONNECT_DISCONNECTED && ms.player_status[i] != MSWITCH_READY && ms.player_status[i] != MSWITCH_CANT)
			waiting++;
	for (i = 0; i < Netgame.max_numobservers; i++)
		if (Netgame.observers[i].connected && ms.obs_status[i] != MSWITCH_READY && ms.obs_status[i] != MSWITCH_CANT)
			waiting++;
	return waiting;
}

/* ---------- a player or observer getting the mission ---------- */

#ifdef USE_AUTODL
static newmenu_item prompt_items[2];
static char prompt_text[512];

static int prompt_handler(newmenu *menu, d_event *event, void *userdata)
{
	(void)userdata;
	switch (event->type)
	{
		case EVENT_NEWMENU_SELECTED:
			if (newmenu_get_citem(menu) == 0 && ms.phase == MS_PREPARE)
			{
				if (autodl_bg_download())
					HUD_init_message_literal(HM_MULTI, "Downloading the mission...");
				// else it FAILED, and download_frame says why
			}
			else
				autodl_bg_cancel();
			return 0;
		case EVENT_WINDOW_CLOSE:
			ms.prompt = NULL;
			if (ms.phase == MS_PREPARE && autodl_bg_state() == AUTODL_BG_FOUND)
				autodl_bg_cancel(); // Esc: no
			break;
		default:
			break;
	}
	return 0;
}

static void download_frame(void)
{
	fix64 now = timer_query();
	long long got, total;
	char found[256];

	if (ms.status != MSWITCH_GETTING)
		return;
	switch (autodl_bg_state())
	{
		case AUTODL_BG_FOUND:
			if (!ms.asked)
			{
				ms.asked = 1;
				autodl_bg_describe(found, sizeof(found));
				snprintf(prompt_text, sizeof(prompt_text), "The host is switching to a mission\nyou don't have.\n\n%s\n\nDownload it? You keep playing\nwhile it downloads.", found);
				memset(prompt_items, 0, sizeof(prompt_items));
				prompt_items[0].type = NM_TYPE_MENU;
				prompt_items[0].text = "Download";
				prompt_items[1].type = NM_TYPE_MENU;
				prompt_items[1].text = "No, leave at the switch";
				ms.prompt = newmenu_do3("Change Mission", prompt_text, 2, prompt_items, prompt_handler, NULL, 0, NULL);
			}
			break;
		case AUTODL_BG_DOWNLOADING:
			autodl_bg_progress(&got, &total);
			if (now - ms.last_note > MSWITCH_NOTE_EVERY)
			{
				if (total > 0)
					HUD_init_message(HM_MULTI, "Downloading the mission: %d%%", (int)(got * 100 / total));
				else
					HUD_init_message(HM_MULTI, "Downloading the mission: %lld KB", got / 1024);
				ms.last_note = now;
			}
			break;
		case AUTODL_BG_DOWNLOADED:
			if (autodl_bg_finish() && mission_is_installed(ms.mission))
			{
				ms.status = MSWITCH_READY;
				HUD_init_message_literal(HM_MULTI, "Got the mission.");
			}
			else
			{
				ms.status = MSWITCH_CANT;
				HUD_init_message(HM_MULTI, "Can't use the mission: %s. You'll leave when it starts.", autodl_bg_state() == AUTODL_BG_FAILED ? autodl_bg_error() : "it isn't the one the host has");
			}
			send_status();
			break;
		case AUTODL_BG_FAILED:
			ms.status = MSWITCH_CANT;
			HUD_init_message(HM_MULTI, "Can't get the mission: %s. You'll leave when it starts.", autodl_bg_error());
			send_status();
			break;
		case AUTODL_BG_IDLE:
			// The player said no.
			ms.status = MSWITCH_CANT;
			HUD_init_message_literal(HM_MULTI, "You'll leave the game when the new mission starts.");
			send_status();
			break;
	}
}
#endif

// A player or observer who couldn't get the mission leaves when it starts, as when kicked.
static void leave_for_switch(void)
{
	char mission[9];

	snprintf(mission, sizeof(mission), "%s", ms.mission);
	mswitch_reset();
	multi_leave_game();
	if (Game_wind)
		window_set_visible(Game_wind, 0);
	nm_messagebox(NULL, 1, TXT_OK, "The host switched to mission %s,\nwhich you don't have.\nYou've left the game.", mission);
	if (Game_wind)
		window_set_visible(Game_wind, 1);
	multi_quit_game = 1;
	game_leave_menus();
	multi_reset_stuff();
}

/* ---------- each frame ---------- */

int mswitch_frame(void)
{
	fix64 now = timer_query();
	int waiting;

	if (ms.phase == MS_IDLE || !(Game_mode & GM_NETWORK))
		return 0;

	if (ms.phase == MS_PREPARE)
	{
		if (multi_i_am_master())
		{
			waiting = host_waiting_for();
			if (!waiting || now - ms.since > MSWITCH_WAIT)
				send_message(MSWITCH_GO);
			else if (now - ms.last_note > MSWITCH_NOTE_EVERY)
			{
				HUD_init_message(HM_MULTI, "Waiting for %d to download the mission...", waiting);
				ms.last_note = now;
			}
		}
		else
		{
#ifdef USE_AUTODL
			download_frame();
#endif
			if (now - ms.last_status > MSWITCH_STATUS_EVERY)
				send_status();
		}
	}

	if (ms.phase == MS_GO && !ms.ending && !Endlevel_sequence)
	{
		if (ms.prompt)
			window_close(newmenu_get_window(ms.prompt));
		if (!multi_i_am_master() && ms.status != MSWITCH_READY)
		{
			leave_for_switch();
			return 1;
		}
		if (multi_i_am_master())
		{
			// Those who can't follow leave now. Their leaving is heard while the host is still playing, not on the
			// scores screen, where everyone would wait for them to time out: so a moment for them to go, then
			// whoever's still there is let go here.
			int i, staying = 0;

			for (i = 1; i < N_players; i++)
				if (Players[i].connected != CONNECT_DISCONNECTED && ms.player_status[i] != MSWITCH_READY)
					staying++;
			if (staying && now - ms.go_at < MSWITCH_LEAVE_TIME)
				return 0;
			for (i = 1; i < N_players; i++)
				if (Players[i].connected != CONNECT_DISCONNECTED && ms.player_status[i] != MSWITCH_READY)
					multi_disconnect_player(i);
		}
		// End the level as when it's over: scores, then AdvanceLevel, which starts the new mission.
		ms.ending = 1;
		if (Player_is_dead)
			dead_player_end();
		PlayerFinishedLevel(0);
		return 1;
	}
	return 0;
}

int mswitch_advance_level(void)
{
	char mission[9];
	ubyte sha256[SHA256_DIGEST_LEN];
	int level, gamemode, difficulty, host = multi_i_am_master();

	if (ms.phase != MS_GO)
		return -1;
	snprintf(mission, sizeof(mission), "%s", ms.mission);
	memcpy(sha256, ms.sha256, sizeof(sha256));
	level = ms.level;
	gamemode = ms.gamemode;
	difficulty = ms.difficulty;
	mswitch_reset();

	if (!mission_is_installed(mission) || !load_mission_by_name(mission))
	{
		// It was there when we said so, and the host picked it from its own: only if it was taken away since.
		Int3();
		multi_leave_game();
		nm_messagebox(NULL, 1, TXT_OK, "Couldn't load mission %s.\nYou've left the game.", mission);
		return 1;
	}
	if (level < 1 || level > Last_level)
		level = 1; // the same for everyone: they all have this mission

	strcpy(Netgame.mission_name, mission);
	snprintf(Netgame.mission_title, sizeof(Netgame.mission_title), "%s", Current_mission_longname);
	if (host)
		mission_hog_sha256(Netgame.mission_sha256);
	else
		memcpy(Netgame.mission_sha256, sha256, sizeof(Netgame.mission_sha256));
	Netgame.levelnum = level;
	con_printf(CON_NORMAL, "Mission switch: now %s (%s), level %d\n", Current_mission_longname, mission, level);

	// The host's new settings go into the game, and reach everyone with its sync for the level, as at any level's
	// start. The game type and difficulty everyone takes now: the level loads with them (its robots stay or go).
	if (host)
		net_udp_mswitch_apply();
	{
		int observing = Game_mode & GM_OBSERVER;

		Netgame.gamemode = gamemode;
		Netgame.difficulty = Difficulty_level = difficulty;
		net_udp_set_game_mode(gamemode, 0);
		Game_mode |= observing;
		if (Game_mode & GM_BOUNTY)
			Bounty_target = 0; // the host, as at a game's start
		con_printf(CON_NORMAL, "Mission switch: playing %s\n", net_udp_gamemode_name(gamemode));
	}

	StartNewLevel(level);
	if (host)
		net_udp_mswitch_switched();
	return 0;
}
