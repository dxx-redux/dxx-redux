/*
 * 
 * Routines for managing UDP-protocol network play.
 * 
 */

#ifdef HAVE_CONFIG_H
#include <conf.h>
#endif

#define PATCH12

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#ifdef __unix__
#include <sys/time.h>
#endif

#include "pstypes.h"
#include "window.h"
#include "strutil.h"
#include "args.h"
#include "timer.h"
#include "newmenu.h"
#include "key.h"
#include "gauges.h"
#include "object.h"
#include "dxxerror.h"
#include "laser.h"
#include "gamesave.h"
#include "gamemine.h"
#include "player.h"
#include "gameseq.h"
#include "fireball.h"
#include "net_udp.h"
#include "game.h"
#include "multi.h"
#include "endlevel.h"
#include "palette.h"
#include "cntrlcen.h"
#include "powerup.h"
#include "menu.h"
#include "sounds.h"
#include "text.h"
#include "kmatrix.h"
#include "newdemo.h"
#include "multibot.h"
#include "wall.h"
#include "bm.h"
#include "effects.h"
#include "physics.h"
#include "switch.h"
#include "automap.h"
#include "byteswap.h"
#include "playsave.h"
#include "gamefont.h"
#include "rbaudio.h"
#include "config.h"
#include "vers_id.h"
#include "mission.h"
#include "autodl.h"
#include "mswitch.h"

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif

#ifndef HAVE_SSIZE_T
#ifndef _SSIZE_T_
#define _SSIZE_T_
typedef long _ssize_t;
typedef _ssize_t ssize_t;
#endif
#endif

#if !defined(HAVE_STRUCT_TIMEVAL) || !HAVE_STRUCT_TIMEVAL
struct timeval
{
	long tv_sec;
	long tv_usec;
};
#endif

#if defined(_WIN32) || defined(macintosh)
int gettimeofday(struct timeval* tv, void* tz); // defined in mveplay for D2, but we still need the forward declaration
#endif //  defined(_WIN32) || defined(macintosh)

// Prototypes
void net_udp_init();
void net_udp_close();
void net_udp_request_game_info(struct _sockaddr game_addr, int lite);
void net_udp_listen();
int net_udp_show_game_info();
int net_udp_do_join_game(ubyte join_as_obs);
int net_udp_can_join_netgame(netgame_info *game, ubyte join_as_obs);
void net_udp_flush();
void net_udp_update_netgame(void);
void net_udp_send_objects(void);
void net_udp_send_rejoin_sync(int player_num);
void net_udp_send_game_info(struct _sockaddr sender_addr, ubyte info_upid, ubyte send_to_observers, uint player_token);
void net_udp_send_netgame_update();
void net_udp_do_refuse_stuff (UDP_sequence_packet *their);
void net_udp_read_sync_packet( ubyte * data, int data_len, struct _sockaddr sender_addr );
void net_udp_read_object_packet( ubyte *data, int data_len );
void net_udp_ping_frame(fix64 time);
void net_udp_p2p_ping_frame(fix64 time); 
void net_udp_process_ping(ubyte *data, int data_len, struct _sockaddr sender_addr);
void net_udp_process_pong(ubyte *data, int data_len, struct _sockaddr sender_addr);
int  net_udp_process_game_info(ubyte *data, int data_len, struct _sockaddr game_addr, int lite_info, ubyte is_sync);
void net_udp_read_endlevel_packet( ubyte *data, int data_len, struct _sockaddr sender_addr );
void net_udp_send_mdata_direct(ubyte *data, int data_len, int pnum, int needack);
void net_udp_send_mdata(int needack, fix64 time);
void net_udp_send_obs_mdata(fix64 time);
void net_udp_process_mdata (ubyte *data, int data_len, struct _sockaddr sender_addr, int needack);
void net_udp_process_obs_data(ubyte* data, int data_len, struct _sockaddr sender_addr);
void net_udp_send_pdata();
void net_udp_process_pdata ( ubyte *data, int data_len, struct _sockaddr sender_addr );
void net_udp_read_pdata_packet(UDP_frame_info *pd);
void net_udp_timeout_check(fix64 time);
int net_udp_get_new_player_num (UDP_sequence_packet *their);
void net_udp_noloss_add_queue_pkt(uint32_t pkt_num, fix64 time, ubyte *data, ushort data_size, ubyte pnum, ubyte player_ack[MAX_PLAYERS]);
void net_udp_noloss_obs_add_queue_pkt(uint32_t pkt_num, fix64 time, ubyte* data, ushort data_size, ubyte pnum, ubyte observer_ack[MAX_OBSERVERS]);
int net_udp_noloss_validate_mdata(uint32_t pkt_num, ubyte sender_pnum, struct _sockaddr sender_addr);
void net_udp_noloss_got_ack(ubyte* data, int data_len, struct _sockaddr sender_addr);
void net_udp_noloss_got_obs_ack(ubyte* data, int data_len);
void net_udp_noloss_init_mdata_queue(void);
void net_udp_noloss_clear_mdata_got(ubyte player_num);
void net_udp_noloss_process_queue(fix64 time);
void net_udp_send_extras ();
extern void multi_reset_object_texture(object *objp);

static void net_udp_broadcast_game_info(ubyte info_upid);
static void net_udp_mswitch_process_status(ubyte *data, struct _sockaddr sender_addr);

void net_udp_process_p2p_ping(ubyte *data, struct _sockaddr sender_addr, int data_len, int is_proxy);
void net_udp_process_p2p_pong(ubyte *data, struct _sockaddr sender_addr, int data_len, int is_proxy);
void net_udp_process_proxy(ubyte *data, struct _sockaddr sender_addr, int data_len);
void net_udp_send_to_player(ubyte* data, int len, int to_player);
void net_udp_send_to_player_direct(ubyte* data, int len, int to_player);
void net_udp_send_to_player_proxy(ubyte* data, int len, int to_player, int through_player);
void reattemptDirect(int pnum); 
void resetProxy(int pnum); 
void update_address_for_player(int pnum, struct _sockaddr new_addr); 
void net_udp_send_p2p_reattempt_direct (int to_player, int connect_to_player);
void net_udp_process_p2p_reattempt_direct (ubyte *data, struct _sockaddr sender_addr, int data_len);
void drop_rx_packet(ubyte  *data, char* reason); 

void forward_to_observers(ubyte *data, int data_len, int needack);
void check_observers(fix64 now);
void add_message_to_obs_buffer(ubyte *data, int data_len, int needack);
void check_obs_buffer(fix64 now);
void forward_to_observers_nodelay(ubyte *data, int data_len, int needack);
void net_udp_process_obs_quit(ubyte *data, int data_len, struct _sockaddr sender_addr);

void net_udp_reset_connection_statuses(); 

#define OBSERVER_DELAY 15
#define MAX_OBS_MESSAGES (OBSERVER_DELAY*8*60)
#define MAX_MESSAGE_SIZE 100 // Not really, but mdata bigger than that is rare

ubyte* observer_data_buffer;
fix64 observer_message_timestamps[MAX_OBS_MESSAGES];
int   observer_message_offsets[MAX_OBS_MESSAGES];
int   observer_message_lengths[MAX_OBS_MESSAGES];
int   observer_message_needack[MAX_OBS_MESSAGES];
int   cur_obs_msg = 0;
int   next_obs_msg_to_send = 0;

// Variables
int UDP_num_sendto = 0, UDP_len_sendto = 0, UDP_num_recvfrom = 0, UDP_len_recvfrom = 0;
UDP_mdata_info		UDP_MData;
UDP_sequence_packet UDP_Seq;
UDP_mdata_store UDP_mdata_queue[UDP_MDATA_STOR_QUEUE_SIZE];
UDP_mdata_obs_store UDP_mdata_obs_queue[UDP_MDATA_STOR_QUEUE_SIZE];
UDP_mdata_recv UDP_mdata_got[MAX_PLAYERS];
UDP_sequence_packet UDP_sync_player; // For rejoin object syncing
int UDP_sync_obsnum;
UDP_netgame_info_lite Active_udp_games[UDP_MAX_NETGAMES];
int num_active_udp_games = 0;
int num_active_udp_changed = 0;
static int UDP_Socket[3] = { -1, -1, -1 };
static char UDP_MyPort[6] = "";
struct _sockaddr GBcast; // global Broadcast address clients and hosts will use for lite_info exchange over LAN
#ifdef IPv6
struct _sockaddr GMcast_v6; // same for IPv6-only
#endif
#ifdef USE_TRACKER
struct _sockaddr TrackerSocket;
int iTrackerVerified = 0;
#endif
extern obj_position Player_init[MAX_PLAYERS];

uint netgame_token = 0; 
uint my_player_token = 0; 
uint player_tokens[MAX_PLAYERS+4];

const struct connection_status CONNECTION_NONE = {CONNT_NONE, 0, 0};
const char MAX_CONNECTIONS = 8; 
const ubyte MAX_HOLEPUNCH_ATTEMPTS = 30; 

// We put a secret in our pings that only the player who gets them knows. They send it back in the pong, so we can tell
// that the address a pong comes from is really theirs.
static uint64_t ping_secret[MAX_PLAYERS]; // 0 if we didn't send them a ping yet
static fix64 host_ping_data = 0, host_ping_time = 0; // From the last ping we got from the host

struct connection_status connection_statuses[8]; 

#define MAX_LOSS_BUFFER 128
#define MAX_LOSS_COUNTED 100
ubyte current_pdata = 0; 
ubyte pdata_received[MAX_PLAYERS][MAX_LOSS_BUFFER];
ubyte count_pdata_received[MAX_PLAYERS]; 
ubyte last_pdata_received[MAX_PLAYERS];
fix64 last_pdata_received_at[MAX_PLAYERS]; 

fix64 last_direct_attempt[MAX_PLAYERS][MAX_PLAYERS]; 

void clean_pdata(fix64 now); 

#define PRESET_EXT ".ngs"
#define GAME_PARAM_CHOICE_SHOW_AGAIN -3
int load_preset(newmenu *menu_settings);
void save_preset(void);

char* msg_name(int type)
{
	switch(type)
	{
		case UPID_VERSION_DENY:
			return "UPID_VERSION_DENY";
		case UPID_GAME_INFO_REQ:
			return "UPID_GAME_INFO_REQ";
		case UPID_GAME_INFO:
			return "UPID_GAME_INFO";
		case UPID_MSWITCH_QUERY:
			return "UPID_MSWITCH_QUERY";
		case UPID_MSWITCH_STATUS:
			return "UPID_MSWITCH_STATUS";
		case UPID_GAME_INFO_LITE_REQ:
			return "UPID_GAME_INFO_LITE_REQ";
		case UPID_GAME_INFO_LITE:
			return "UPID_GAME_INFO_LITE";
		case UPID_DUMP:
			return "UPID_DUMP";
		case UPID_ADDPLAYER:
			return "UPID_ADDPLAYER";
		case UPID_REQUEST:
			return "UPID_REQUEST";
		case UPID_QUIT_JOINING:
		    return "UPID_QUIT_JOINING";
		case UPID_SYNC:
			return "UPID_SYNC";
		case UPID_OBJECT_DATA:
			return "UPID_OBJECT_DATA";
		case UPID_PING:
			return "UPID_PING";
		case UPID_PONG:
			return "UPID_PONG";
		case UPID_ENDLEVEL_H:
			return "UPID_ENDLEVEL_H";
		case UPID_ENDLEVEL_C:
			return "UPID_ENDLEVEL_C";
		case UPID_PDATA:
			return "UPID_PDATA";
		case UPID_MDATA_PNORM:
			return "UPID_MDATA_PNORM";
		case UPID_MDATA_PNEEDACK:
			return "UPID_MDATA_PNEEDACK";
		case UPID_MDATA_ACK:
			return "UPID_MDATA_ACK";
		case UPID_TRACKER_VERIFY:
			return "UPID_TRACKER_VERIFY";			
		case UPID_TRACKER_INCGAME:
			return "UPID_TRACKER_INCGAME";

		case UPID_P2P_PING:
			return "UPID_P2P_PING";
		case UPID_P2P_PONG:
			return "UPID_P2P_PONG";

		case UPID_PROXY:
			return "UPID_PROXY";

		case UPID_REATTEMPT_DIRECT:
			return "UPID_REATTEMPT_DIRECT";
		case UPID_OBSDATA:
			return "UPID_OBSDATA";
		case UPID_OBSQUIT:
			return "UPID_OBSQUIT";

		default:
			return "UNKNOWN";
	}
}

static PHYSFS_file *netlog_fp=NULL;
static struct timeval program_start; 

static void net_log_close(void)
{
	if (netlog_fp)
		PHYSFS_close(netlog_fp);
	
	netlog_fp = NULL;
}

void net_log_init(void)
{
	if(! netlog_fp) {
		netlog_fp = PHYSFS_openWrite("netlog.txt");
		atexit(net_log_close);

		gettimeofday(&program_start, NULL);
	}
}



void net_log_log(char tx, const void* msg, int len, const struct sockaddr *address, socklen_t addrlen) {
	//return;
	if(! GameArg.LogNetTraffic) { return; }

	net_log_init();

	struct timeval t;
	gettimeofday(&t, NULL); 
	long usec = (t.tv_sec - program_start.tv_sec)*1000000L + t.tv_usec - program_start.tv_usec; 
	
	if(netlog_fp) {
		struct sockaddr_in *addrin = (struct sockaddr_in*) address;
		char *ip = inet_ntoa(addrin->sin_addr); 
		ushort port = SWAPSHORT(addrin->sin_port);

		if(tx) {
			PHYSFSX_printf(netlog_fp, "%d.%06d Tx ", usec/1000000L, usec%1000000L); 
		} else {
			PHYSFSX_printf(netlog_fp, "%d.%06d Rx ",  usec/1000000L, usec%1000000L); 
		}
		ubyte* cmsg = (ubyte*) msg; 

		PHYSFSX_printf(netlog_fp, "%d bytes  %s:%d  %s (%d)\n", len, ip, port, msg_name(cmsg[0]), cmsg[0]);

		
		for(int i = 0; i < len; i++) {
			PHYSFSX_printf(netlog_fp, "%03d ", cmsg[i]); 
		}
		PHYSFSX_printf(netlog_fp, "\n"); 
	}
}

void net_log_comment(char* comment) {
	//return;
	if(! GameArg.LogNetTraffic) { return; }

	net_log_init();

	struct timeval t;
	gettimeofday(&t, NULL); 
	long usec = (t.tv_sec - program_start.tv_sec)*1000000L + t.tv_usec - program_start.tv_usec; 
	
	if(netlog_fp) {
		PHYSFSX_printf(netlog_fp, "%d.%06d %s\n", usec/1000000L, usec%1000000L, comment); 
	}	
}

/* General UDP functions - START */
ssize_t dxx_sendto(int sockfd, const void *msg, int len, unsigned int flags, const struct sockaddr *to, socklen_t tolen)
{
	net_log_log(1, msg, len, to, tolen); 

	ssize_t rv = sendto(sockfd, msg, len, flags, to, tolen);

	UDP_num_sendto++;
	if (rv > 0)
		UDP_len_sendto += rv;

	return rv;
}

ssize_t dxx_recvfrom(int sockfd, void *buf, int len, unsigned int flags, struct sockaddr *from, socklen_t *fromlen)
{
	ssize_t rv = recvfrom(sockfd, buf, len, flags, from, fromlen);

	net_log_log(0, buf, rv, from, *fromlen);

	UDP_num_recvfrom++;
	UDP_len_recvfrom += rv;

	return rv;
}

void udp_traffic_stat()
{
	static fix64 last_traf_time = 0;

	if (timer_query() >= last_traf_time + F1_0)
	{
		last_traf_time = timer_query();
		con_printf(CON_VERBOSE, "P#%i TRAFFIC - OUT: %fKB/s %iPPS IN: %fKB/s %iPPS\n",Player_num, (float)UDP_len_sendto/1024, UDP_num_sendto, (float)UDP_len_recvfrom/1024, UDP_num_recvfrom);
		UDP_num_sendto = UDP_len_sendto = UDP_num_recvfrom = UDP_len_recvfrom = 0;
	}
}

// Resolve address
int udp_dns_filladdr( char *host, int port, struct _sockaddr *sAddr )
{
	// Variables
	struct addrinfo *result, hints;
	char sPort[6];
	
	// Build the port
	snprintf( sPort, 6, "%d", port );
	
	// Set up hints
	memset( &hints, 0, sizeof( hints ) );
	
	// Uncomment the following if we want ONLY what we compile for
	// hints.ai_family = _af;
	
	// We are always UDP
	hints.ai_socktype = SOCK_DGRAM;
	hints.ai_family = _af;
	
	// Resolve the domain name
	if( getaddrinfo( host, sPort, &hints, &result ) != 0 )
	{
		con_printf( CON_URGENT, "udp_dns_filladdr (getaddrinfo) failed\n" );
		nm_messagebox( TXT_ERROR, 1, TXT_OK, "Could not resolve address" );
		return -1;
	}
	
	// Zero out the target first
	memset( sAddr, 0, sizeof( struct _sockaddr ) );
	
	// Now copy it over
	memcpy( sAddr, result->ai_addr, result->ai_addrlen );
	
	/* WARNING:  NERDY CONTENT
	 *
	 * The above works, since result->ai_addr contains the socket family,
	 * which is copied into our struct.  Our struct will be read for sendto
	 * and recvfrom, using the sockaddr.sa_family member.  If we are IPv6,
	 * this already has enough space to read into.  If we are IPv4, we will
	 * not be able to get any IPv6 connections anyway, so we will be safe
	 * from an overflow.  The more you know, 'cause knowledge is power!
	 *
	 * -- Matt
	 */
	
	// Free memory
	freeaddrinfo( result );
	return 0;
}

// Closes an existing udp socket
void udp_close_socket(int socknum)
{
	if (UDP_Socket[socknum] != -1)
	{
#ifdef _WIN32
		closesocket(UDP_Socket[socknum]);
#else
		close (UDP_Socket[socknum]);
#endif
	}
	UDP_Socket[socknum] = -1;
}

// Open socket
int udp_open_socket(int socknum, int port)
{
	int bcast = 1;

	// close stale socket
	if( UDP_Socket[socknum] != -1 )
		udp_close_socket(socknum);

	{
#ifdef _WIN32
	struct _sockaddr sAddr;   // my address information

	memset( &sAddr, '\0', sizeof( sAddr ) );

	if ((UDP_Socket[socknum] = socket (_af, SOCK_DGRAM, 0)) < 0) {
		con_printf(CON_URGENT,"udp_open_socket: socket creation failed (port %i)\n", port);
		nm_messagebox(TXT_ERROR,1,TXT_OK,"Port: %i\nCould not create socket.", port);
		return -1;
	}

#ifdef IPv6
	sAddr.sin6_family = _pf; // host byte order
	sAddr.sin6_port = htons (port); // short, network byte order
	sAddr.sin6_flowinfo = 0;
	sAddr.sin6_addr = in6addr_any; // automatically fill with my IP
	sAddr.sin6_scope_id = 0;
#else
	sAddr.sin_family = _pf; // host byte order
	sAddr.sin_port = htons (port); // short, network byte order
	sAddr.sin_addr.s_addr = INADDR_ANY; // automatically fill with my IP
	memset (&(sAddr.sin_zero), '\0', 8); // zero the rest of the struct
#endif
	
	if (bind (UDP_Socket[socknum], (struct sockaddr *) &sAddr, sizeof (sAddr)) < 0) 
	{      
		con_printf(CON_URGENT,"udp_open_socket: bind name to socket failed (port %i)\n", port);
		nm_messagebox(TXT_ERROR,1,TXT_OK,"Port: %i\nCould not bind name to socket.", port);
		udp_close_socket(socknum);
		return -1;
	}
	(void)setsockopt( UDP_Socket[socknum], SOL_SOCKET, SO_BROADCAST, (const char *) &bcast, sizeof(bcast) );
#else
	struct addrinfo hints,*res,*sres;
	int err,ai_family_;
	char cport[6];
	
	memset (&hints, '\0', sizeof (struct addrinfo));
	memset(cport,'\0',sizeof(char)*6);
	
	hints.ai_flags = AI_PASSIVE;
	hints.ai_family = _pf;
	hints.ai_socktype = SOCK_DGRAM;
	
	ai_family_ = 0;

	sprintf(cport,"%i",port);

	if ((err = getaddrinfo (NULL, cport, &hints, &res)) == 0)
	{
		sres = res;
		while ((ai_family_ == 0) && (sres))
		{
			if (sres->ai_family == _pf || _pf == PF_UNSPEC)
				ai_family_ = sres->ai_family;
			else
				sres = sres->ai_next;
		}
	
		if (sres == NULL)
			sres = res;
	
		ai_family_ = sres->ai_family;
		if (ai_family_ != _pf && _pf != PF_UNSPEC)
		{
			// ai_family is not identic
			freeaddrinfo (res);
			con_printf(CON_URGENT,"udp_open_socket: ai_family not identic (port %i)\n", port);
			nm_messagebox(TXT_ERROR,1,TXT_OK,"Port: %i\nai_family_not identic.", port);
			return -1;
		}
	
		if ((UDP_Socket[socknum] = socket (sres->ai_family, SOCK_DGRAM, 0)) < 0)
		{
			con_printf(CON_URGENT,"udp_open_socket: socket creation failed (port %i)\n", port);
			nm_messagebox(TXT_ERROR,1,TXT_OK,"Port: %i\nCould not create socket.", port);
			freeaddrinfo (res);
			return -1;
		}
	
		if ((err = bind (UDP_Socket[socknum], sres->ai_addr, sres->ai_addrlen)) < 0)
		{
			con_printf(CON_URGENT,"udp_open_socket: bind name to socket failed (port %i)\n", port);
			nm_messagebox(TXT_ERROR,1,TXT_OK,"Port: %i\nCould not bind name to socket.", port);
			udp_close_socket(socknum);
			freeaddrinfo (res);
			return -1;
		}
	
		freeaddrinfo (res);
	}
	else {
		UDP_Socket[socknum] = -1;
		con_printf(CON_URGENT,"udp_open_socket (getaddrinfo):%s failed. port %i\n", gai_strerror (err), port);
		nm_messagebox(TXT_ERROR,1,TXT_OK,"Port: %i\nCould not get address information:\n%s", port, gai_strerror (err));
	}
	setsockopt( UDP_Socket[socknum], SOL_SOCKET, SO_BROADCAST, &bcast, sizeof(bcast) );
#endif

	return 0;
	}
}

int udp_general_packet_ready(int socknum)
{
	fd_set set;
	struct timeval tv;

	FD_ZERO(&set);
	FD_SET(UDP_Socket[socknum], &set);
	tv.tv_sec = tv.tv_usec = 0;
	if (select(UDP_Socket[socknum] + 1, &set, NULL, NULL, &tv) > 0)
		return 1;
	else
		return 0;
}

// Gets some text. Returns 0 if nothing on there.
int udp_receive_packet(int socknum, ubyte *text, int len, struct _sockaddr *sender_addr)
{
	socklen_t clen = sizeof (struct _sockaddr);
	ssize_t msglen = 0;

	if (UDP_Socket[socknum] == -1)
		return -1;

	if (udp_general_packet_ready(socknum))
	{
		msglen = dxx_recvfrom (UDP_Socket[socknum], text, len, 0, (struct sockaddr *)sender_addr, &clen);

		if (msglen < 0)
			return 0;

		if ((msglen >= 0) && (msglen < len))
			text[msglen] = 0;
	}

	return msglen;
}
/* General UDP functions - END */

/* Tracker stuff, begin! */
#ifdef USE_TRACKER

/* Tracker defines:  System stuff */
#define TRACKER_SYS_VERSION		0x00	/* Tracker protocol version */

/* Tracker defines:  Packet stuff */
#define TRACKER_PKT_REGISTER		0	/* Register a game */
#define TRACKER_PKT_UNREGISTER		1	/* Unregister our game */
#define TRACKER_PKT_GAMELIST		2	/* Request the game list */

/* Tracker initialization */
int udp_tracker_init()
{
	int tracker_port = d_rand() % 0xffff;

	while (tracker_port <= 1024)
		tracker_port = d_rand() % 0xffff;

	// Zero it out
	memset( &TrackerSocket, 0, sizeof( TrackerSocket ) );
	
	// Open the socket
	udp_open_socket( 2, tracker_port );
	
	// Fill the address
	if( udp_dns_filladdr( (char *)GameArg.MplTrackerAddr, GameArg.MplTrackerPort, &TrackerSocket ) < 0 )
		return -1;
	
	// Yay
	return 0;
}

/* Unregister from the tracker */
int udp_tracker_unregister()
{
	// Variables
	int iLen = 5;
	ubyte *pBuf;
	ssize_t result;

	pBuf = malloc( iLen );
	
	// Put the opcode
	pBuf[0] = TRACKER_PKT_UNREGISTER;
	
	// Put the GameID
	PUT_INTEL_INT( pBuf+1, Netgame.protocol.udp.GameID );
	
	// Send it off
	result = dxx_sendto( UDP_Socket[2], pBuf, iLen, 0, (struct sockaddr *)&TrackerSocket, sizeof( TrackerSocket ) );

	free( pBuf );

	return result;
}

/* Tell the tracker we're starting a game */
int udp_tracker_register()
{
	// Variables
	int iLen = 15;
	ubyte *pBuf;
	ssize_t result;

	pBuf = malloc( iLen );
	
	// Reset the last tracker message
	iTrackerVerified = 0;
	
	// Put the opcode
	pBuf[0] = TRACKER_PKT_REGISTER;
	
	// Put the protocol version
	pBuf[1] = TRACKER_SYS_VERSION;
	
	// Write the game version (d1 = 1, d2 = 2, x = oshiii)
	pBuf[2] = 0x02;
	
	// Write the port we're running on
	PUT_INTEL_SHORT( pBuf+3, atoi( UDP_MyPort ) );
	
	// Put the GameID
	PUT_INTEL_INT( pBuf+5, Netgame.protocol.udp.GameID );
	
	// Now, put the game version
	PUT_INTEL_SHORT( pBuf+9, DXX_VERSION_MAJORi );
	PUT_INTEL_SHORT( pBuf+11, DXX_VERSION_MINORi );
	PUT_INTEL_SHORT( pBuf+13, DXX_VERSION_MICROi );
	
	// Send it off
	result = dxx_sendto( UDP_Socket[2], pBuf, iLen, 0, (struct sockaddr *)&TrackerSocket, sizeof( TrackerSocket ) );

	free( pBuf );

	return result;
}

/* Ask the tracker to send us a list of games */
int udp_tracker_reqgames()
{
	// Variables
	int iLen = 3;
	ubyte *pBuf;
	ssize_t result;

	pBuf = malloc( iLen );
	
	// Put the opcode
	pBuf[0] = TRACKER_PKT_GAMELIST;
	
	// Put the game version (d2)
	pBuf[1] = 2;
	
	// If we're IPv6 ready, send that too
#ifdef IPv6
	pBuf[2] = 1;
#else
	pBuf[2] = 0;
#endif
	
	// Send it off
	result = dxx_sendto( UDP_Socket[2], pBuf, iLen, 0, (struct sockaddr *)&TrackerSocket, sizeof( TrackerSocket ) );

	free( pBuf );

	return result;
}

/* The tracker has sent us a game.  Let's list it. */
int udp_tracker_process_game( ubyte *data, int data_len )
{
	// All our variables
	struct _sockaddr sAddr;
	int iPos = 1;
	int iPort = 0;
	int bIPv6 = 0;
	char *sIP = NULL;
	
	// Zero it out
	memset( &sAddr, 0, sizeof( sAddr ) );
	
	// Get the IPv6 flag from the tracker
	bIPv6 = data[iPos++];
	(void)bIPv6; // currently unused
	
	// Get the IP
	sIP = (char *)&data[iPos];
	iPos += strlen( sIP ) + 1;
	
	// Get the port
	iPort = GET_INTEL_SHORT( &data[iPos] );
	iPos += 2;
	
	// Get the DNS stuff
	if( udp_dns_filladdr( sIP, iPort, &sAddr ) < 0 )
		return -1;
	
	// Now move on to BIGGER AND BETTER THINGS!
	net_udp_process_game_info( &data[iPos - 1], data_len - iPos, sAddr, 1, 0);
	return 0;
}

#endif /* USE_TRACKER */

typedef struct direct_join
{
	struct _sockaddr host_addr;
	int connecting;
	fix64 start_time, last_time;
	char addrbuf[128];
	char portbuf[6];
	ubyte join_as_obs;
} direct_join;


int generate_token() {
	int token;
#ifdef _WIN32
	// WIN32 cryptographically secure random
	HCRYPTPROV prov;
	if (CryptAcquireContext(&prov, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
		int ok = CryptGenRandom(prov, sizeof(token), (BYTE *)&token);
		CryptReleaseContext(prov, 0);
		if (ok)
			return token;
	}
#else
	// POSIX secure random
	FILE *f = fopen("/dev/urandom", "rb");
	if (f) {
		int ok = fread(&token, sizeof(token), 1, f) == 1;
		fclose(f);
		if (ok)
			return token;
	}
#endif

	// Not cryptographically secure, but apparently we can't do that
	static int seeded = 0;
	con_printf(CON_DEBUG, "Using cryptographically insecure token.\n");
	if (!seeded) {
		srand(time(NULL));
		seeded = 1;
	}
	return rand();
}

void drop_rx_packet(ubyte  *data, char* reason) {
	char comment[200];
	snprintf(comment, 199, "Dropped %s: %s\n", msg_name(data[0]), reason); 
	net_log_comment(comment);
	con_printf(CON_URGENT, comment); 
}

int is_same_addr(struct _sockaddr *addr1, struct _sockaddr *addr2) {
	return !memcmp(&addr1->sin_addr, &addr2->sin_addr, sizeof(struct in_addr)) &&
		addr1->sin_port == addr2->sin_port;
}

int is_master_ip(struct _sockaddr addr) {
	return is_same_addr(&Netgame.players[0].protocol.udp.addr, &addr);
}

int is_player_ip(struct _sockaddr addr, int pnum) {
	return is_same_addr(&Netgame.players[pnum].protocol.udp.addr, &addr);
}

int is_observer_ip(struct _sockaddr addr) {
	for (int i = 0; i < Netgame.max_numobservers; i++) {
		// Not while they are joining, or the host would ignore them when they give up and when they come back later
		if (Netgame.observers[i].connected && is_same_addr(&Netgame.observers[i].protocol.udp.addr, &addr)) {
			return 1;
		}
	}
	return 0;
}

int is_any_player_ip(struct _sockaddr addr) {
	for(int i = 0; i < MAX_PLAYERS; i++) {
		if(Players[i].connected == CONNECT_DISCONNECTED) continue;
		if(i == Player_num) continue;

		if(is_player_ip(addr, i)) return 1;
	}

	return 0; 
}

int valid_sender(ubyte *data, int data_len, struct _sockaddr sender_addr) {
	ubyte pid = data[0];

	switch(pid) {

		// Can only be sent by master
		case UPID_VERSION_DENY: 
		case UPID_GAME_INFO: 
		case UPID_DUMP: 
		case UPID_ADDPLAYER:
		case UPID_SYNC: 
		case UPID_OBJECT_DATA:
		case UPID_PING: 
		case UPID_ENDLEVEL_H:
		case UPID_REATTEMPT_DIRECT:
		case UPID_MSWITCH_QUERY:
			if(multi_i_am_master()) {
				drop_rx_packet(data, "received by game master");
				return 0;
			}
			break;

		// Can only be received by master
		case UPID_GAME_INFO_REQ:
		case UPID_GAME_INFO_LITE_REQ:
		case UPID_REQUEST:
		case UPID_QUIT_JOINING:
		case UPID_PONG:
		case UPID_ENDLEVEL_C:
		case UPID_MSWITCH_STATUS:
			if(! multi_i_am_master()) {
				drop_rx_packet(data, "received by non-game master"); 
				return 0; 				
			}

	}

	return 1;	
}


int valid_ip(ubyte *data, int data_len, struct _sockaddr sender_addr, int is_proxy) {
	ubyte pid = data[0];

	switch(pid) {

		// Can only be sent by master
		case UPID_VERSION_DENY: 
		case UPID_GAME_INFO: 
		case UPID_DUMP: 
		case UPID_ADDPLAYER:
		case UPID_SYNC:
		case UPID_OBJECT_DATA:
		case UPID_PING: 
		case UPID_ENDLEVEL_H:
		case UPID_REATTEMPT_DIRECT:
		case UPID_MSWITCH_QUERY:
			if(! is_master_ip(sender_addr)) {
				drop_rx_packet(data, "sent from ip not belonging to game master"); 
				return 0; 
			}
			if(is_proxy) {
				drop_rx_packet(data, "not sent by the game master itself");
				return 0;
			}

		// Player-based IP checking done in handle_ / process_ functions 
	}

	return 1;
}

int valid_size(ubyte *data, int data_len, struct _sockaddr sender_addr) {
	ubyte pid = data[0];
	int rv = 1; 

	switch(pid) {
		case UPID_VERSION_DENY:  		if(data_len != UPID_VERSION_DENY_SIZE      )  { rv = 0; }  break;
		case UPID_GAME_INFO_REQ: 		if(data_len != UPID_GAME_INFO_REQ_SIZE     ) { rv = 0; }  break;
		//case UPID_GAME_INFO_LITE_REQ: 	if(data_len != UPID_GAME_INFO_LITE_REQ_SIZE)  { rv = 0; }  break;
		case UPID_GAME_INFO_LITE:    	if(data_len != UPID_GAME_INFO_LITE_SIZE    )  { rv = 0; }  break;
		case UPID_DUMP:   			 	if(data_len != UPID_DUMP_SIZE              )  { rv = 0; }  break;
		case UPID_QUIT_JOINING: 
		case UPID_REQUEST:   		 	if(data_len != UPID_SEQUENCE_SIZE          )  { rv = 0; }  break;
		case UPID_OBJECT_DATA:   	 	if(data_len > UPID_MAX_SIZE         	   )  { rv = 0; }  break;
		case UPID_PING:   	 			if(data_len != UPID_PING_SIZE         	   )  { rv = 0; }  break;
		case UPID_PONG:   	 			if(data_len != UPID_PONG_SIZE        	   )  { rv = 0; }  break;
		case UPID_P2P_PING: 			if(data_len != UPID_P2P_PING_SIZE          )  { rv = 0; }  break;
		case UPID_P2P_PONG: 			if(data_len != UPID_P2P_PONG_SIZE          )  { rv = 0; }  break;
		case UPID_REATTEMPT_DIRECT: 	if(data_len != UPID_REATTEMPT_DIRECT_SIZE  )  { rv = 0; }  break;
		case UPID_MSWITCH_QUERY:		if(data_len != UPID_MSWITCH_QUERY_SIZE     )  { rv = 0; }  break;
		case UPID_MSWITCH_STATUS:		if(data_len != UPID_MSWITCH_STATUS_SIZE    )  { rv = 0; }  break;

		// Special cases
		case UPID_GAME_INFO:     		rv = 1; break; // Don't check, it varies
		case UPID_SYNC: 	    		rv = 1; break; 
		case UPID_ADDPLAYER:   			rv = 1; break;

		default: rv = 1; 
	}

	if(! rv ) {
		char err_mess[100];
		snprintf(err_mess, 100, "illegal packet size (%d bytes)", data_len); 
		drop_rx_packet(data, err_mess); 
	}

	return rv;
}

int valid_token(ubyte *data, int data_len, struct _sockaddr sender_addr) {
	ubyte pid = data[0];
	char err_mess[200];
	int rv; 

	switch(pid) {
		case UPID_ADDPLAYER:
		case UPID_ENDLEVEL_H:
		case UPID_PDATA:	
		case UPID_MDATA_PNORM:
		case UPID_OBSDATA:
		case UPID_OBSQUIT:
		case UPID_MDATA_PNEEDACK:
		case UPID_P2P_PING: 
		case UPID_P2P_PONG: 
		case UPID_PROXY:
		case UPID_REATTEMPT_DIRECT:
		case UPID_MSWITCH_QUERY:
		case UPID_MSWITCH_STATUS:
		// case UPID_SYNC: // Special case is handled in sync processing
			rv = GET_INTEL_INT(data + 1) == netgame_token; 

			if(! rv) {				
				sprintf(err_mess, "token %d != %d", GET_INTEL_INT(data + 1), netgame_token );
				drop_rx_packet(data, err_mess);
			}
			return rv; 


		case UPID_OBJECT_DATA:
			rv = GET_INTEL_INT(data + 1) == my_player_token; 

			if(! rv) {				
				sprintf(err_mess, "token %d != %d", GET_INTEL_INT(data + 1), my_player_token );
				drop_rx_packet(data, err_mess);
			}
			return rv; 

		case UPID_DUMP:		
		case UPID_ENDLEVEL_C:		
			rv = (GET_INTEL_INT(data + 1) == netgame_token) || (GET_INTEL_INT(data + 1) == my_player_token);

			if(! rv) {				
				sprintf(err_mess, "token %d != %d || %d", GET_INTEL_INT(data + 1), netgame_token, my_player_token );
				drop_rx_packet(data, err_mess);
			}
			return rv; 
	}

	return 1;
}

int valid_netgame_status(ubyte *data, int data_len, struct _sockaddr sender_addr) {
	ubyte pid = data[0];

	int rv = 1; 
	switch(pid) {
		case UPID_DUMP:
			if((Network_status == NETSTAT_WAITING) || (Network_status == NETSTAT_PLAYING)) {
				rv = 1;
			} else {
				rv = 0; 
			}
		break;

		// Not after the join failed or was refused
		case UPID_SYNC:
			rv = Network_status != NETSTAT_MENU;
		break;

		// Only while we join
		case UPID_OBJECT_DATA:
			rv = Network_status == NETSTAT_WAITING;
		break;

		case UPID_ENDLEVEL_H:
		case UPID_ENDLEVEL_C: 
			if((Network_status == NETSTAT_ENDLEVEL) || (Network_status == NETSTAT_PLAYING)) {
				rv = 1;
			} else {
				rv = 0; 
			}
		break;				
	}

	if(! rv ) {
		drop_rx_packet(data, "illegal netgame status"); 
	}

	return rv; 
}

int pass_security_check(ubyte *data, struct _sockaddr sender_addr, int data_len, int is_proxy) {
	return valid_ip(data, data_len, sender_addr, is_proxy) &&
	       valid_size(data, data_len, sender_addr) &&
	       valid_token(data, data_len, sender_addr) &&
	       valid_sender(data, data_len, sender_addr) &&
	       valid_netgame_status(data, data_len, sender_addr); 
}

// Connect to a game host and get full info. Eventually we join!
int net_udp_game_connect(direct_join *dj)
{
	// Get full game info so we can show it.

	// Timeout after 10 seconds
	if (timer_query() >= dj->start_time + (F1_0*10))
	{
		nm_messagebox(TXT_ERROR,1,TXT_OK,"No response by host.\n\nPossible reasons:\n* No game on this IP (anymore)\n* Port of Host not open\n  or different\n* Host uses a game version\n  I do not understand");
		dj->connecting = 0;
		return 0;
	}
	
	if (Netgame.protocol.udp.valid == -1)
	{
		nm_messagebox(TXT_ERROR,1,TXT_OK,"Version mismatch! Cannot join Game.\nHost game version: %i.%i.%i\nHost game protocol: %i\nYour game version: %s\nYour game protocol: %i",Netgame.protocol.udp.program_iver[0],Netgame.protocol.udp.program_iver[1],Netgame.protocol.udp.program_iver[2],Netgame.protocol.udp.program_iver[3],VERSION, MULTI_PROTO_VERSION);
		dj->connecting = 0;
		return 0;
	}
	
	if (timer_query() >= dj->last_time + F1_0)
	{
		net_udp_request_game_info(dj->host_addr, 0);
		dj->last_time = timer_query();
	}
	timer_delay2(5);
	net_udp_listen();

	if (Netgame.protocol.udp.valid != 1)
		return 0;		// still trying to connect

	if (dj->connecting == 1)
	{
		int show_info_result = net_udp_show_game_info();
		if (!show_info_result) // show info menu and check if we join
		{
			dj->connecting = 0;
			return 0;
		}
		else
		{
			// Get full game info again as it could have changed since we entered the info menu.
			dj->connecting = 2;
			Netgame.protocol.udp.valid = 0;
			dj->start_time = timer_query();

			if(show_info_result == 2) {
				dj->join_as_obs = 1;
			} else {
				dj->join_as_obs = 0;
			}

			return 0;
		}
	}
		
	dj->connecting = 0;

	return net_udp_do_join_game(dj->join_as_obs);
}

static char *connecting_txt = "Connecting...";
static char *blank = "";

static int manual_join_game_handler(newmenu *menu, d_event *event, direct_join *dj)
{
	newmenu_item *items = newmenu_get_items(menu);

	switch (event->type)
	{
		case EVENT_KEY_COMMAND:
			if (dj->connecting && event_key_get(event) == KEY_ESC)
			{
				dj->connecting = 0;
				items[6].text = blank;
				return 1;
			}
			break;
			
		case EVENT_IDLE:
			if (dj->connecting)
			{
				if (net_udp_game_connect(dj))
					return -2;	// Success!
				else if (!dj->connecting)
					items[6].text = blank;
			}
			break;

		case EVENT_NEWMENU_SELECTED:
		{
			int sockres = -1;

			net_udp_init(); // yes, redundant call but since the menu does not know any better it would allow any IP entry as long as Netgame-entry looks okay... my head hurts...
			
			if ((atoi(UDP_MyPort)) <= 1024 ||(atoi(UDP_MyPort)) > 65535)
			{
				snprintf (UDP_MyPort, sizeof(UDP_MyPort), "%d", UDP_PORT_DEFAULT);
				nm_messagebox(TXT_ERROR, 1, TXT_OK, "Illegal port");
				return 1;
			}
			
			sockres = udp_open_socket(0, atoi(UDP_MyPort));
			
			if (sockres != 0)
			{
				return 1;
			}
			
			// Resolve address
			if (udp_dns_filladdr(dj->addrbuf, atoi(dj->portbuf), &dj->host_addr) < 0)
			{
				return 1;
			}
			else
			{
				multi_new_game();
				net_udp_reset_connection_statuses();
				N_players = 0;
				change_playernum_to(1);
				dj->start_time = timer_query();
				dj->last_time = 0;
				
				memcpy((struct _sockaddr *)&Netgame.players[0].protocol.udp.addr, (struct _sockaddr *)&dj->host_addr, sizeof(struct _sockaddr));
				
				dj->connecting = 1;
				items[6].text = connecting_txt;
				return 1;
			}

			break;
		}
			
		case EVENT_WINDOW_CLOSE:
			if (!Game_wind) // they cancelled
				net_udp_close();
			d_free(dj);
			break;
			
		default:
			break;
	}
	
	return 0;
}

void net_udp_manual_join_game()
{
	direct_join *dj;
	newmenu_item m[7];
	int nitems = 0;

	CALLOC(dj, direct_join, 1);
	if (!dj)
		return;
	
	net_udp_init();

	snprintf(dj->addrbuf, sizeof(dj->addrbuf), "%s", GameArg.MplUdpHostAddr);

	if (GameArg.MplUdpHostPort != 0)
		snprintf(dj->portbuf, sizeof(dj->portbuf), "%d", GameArg.MplUdpHostPort);
	else
		snprintf(dj->portbuf, sizeof(dj->portbuf), "%d", UDP_PORT_DEFAULT);

	if (GameArg.MplUdpMyPort != 0)
		snprintf (UDP_MyPort, sizeof(UDP_MyPort), "%d", GameArg.MplUdpMyPort);
	else
		snprintf (UDP_MyPort, sizeof(UDP_MyPort), "%d", UDP_PORT_DEFAULT);

	nitems = 0;
	
	m[nitems].type = NM_TYPE_TEXT;  m[nitems].text="GAME ADDRESS OR HOSTNAME:";     	nitems++;
	m[nitems].type = NM_TYPE_INPUT; m[nitems].text=dj->addrbuf; m[nitems].text_len=128; 	nitems++;
	m[nitems].type = NM_TYPE_TEXT;  m[nitems].text="GAME PORT:";                    	nitems++;
	m[nitems].type = NM_TYPE_INPUT; m[nitems].text=dj->portbuf; m[nitems].text_len=5;   	nitems++;
	m[nitems].type = NM_TYPE_TEXT;  m[nitems].text="MY PORT:";	                    	nitems++;
	m[nitems].type = NM_TYPE_INPUT; m[nitems].text=UDP_MyPort; m[nitems].text_len=5;	nitems++;
	m[nitems].type = NM_TYPE_TEXT;  m[nitems].text=blank;								nitems++;	// for connecting_txt

	newmenu_do1( NULL, "ENTER GAME ADDRESS", nitems, m, (int (*)(newmenu *, d_event *, void *))manual_join_game_handler, dj, 0 );
}

static char *ljtext;

int net_udp_list_join_poll( newmenu *menu, d_event *event, direct_join *dj )
{
	// Polling loop for Join Game menu
	int i, newpage = 0;
	static int NLPage = 0;
	newmenu_item *menus = newmenu_get_items(menu);
	int citem = newmenu_get_citem(menu);

	switch (event->type)
	{
		case EVENT_WINDOW_ACTIVATED:
		{
			Netgame.protocol.udp.valid = 0;
			memset(Active_udp_games, 0, sizeof(UDP_netgame_info_lite)*UDP_MAX_NETGAMES);
			num_active_udp_changed = 1;
			num_active_udp_games = 0;
			net_udp_request_game_info(GBcast, 1);
#ifdef IPv6
			net_udp_request_game_info(GMcast_v6, 1);
#endif
#ifdef USE_TRACKER
			udp_tracker_reqgames();
#endif
			break;
		}
		case EVENT_IDLE:
			if (dj->connecting)
			{
				if (net_udp_game_connect(dj))
					return -2;	// Success!
			}
			break;
		case EVENT_KEY_COMMAND:
		{
			int key = event_key_get(event);
			if (key == KEY_PAGEUP)
			{
				NLPage--;
				newpage++;
				if (NLPage < 0)
					NLPage = UDP_NETGAMES_PAGES-1;
				key = 0;
				break;
			}
			if (key == KEY_PAGEDOWN)
			{
				NLPage++;
				newpage++;
				if (NLPage >= UDP_NETGAMES_PAGES)
					NLPage = 0;
				key = 0;
				break;
			}
			if( key == KEY_F4 )
			{
				// Empty the list
				memset(Active_udp_games, 0, sizeof(UDP_netgame_info_lite)*UDP_MAX_NETGAMES);
				num_active_udp_changed = 1;
				num_active_udp_games = 0;
				
				// Request LAN games
				net_udp_request_game_info(GBcast, 1);
#ifdef IPv6
				net_udp_request_game_info(GMcast_v6, 1);
#endif
				
#ifdef USE_TRACKER
				udp_tracker_reqgames();
#endif
				// All done
				break;
			}
			if (key == KEY_F5)
			{
				memset(Active_udp_games, 0, sizeof(UDP_netgame_info_lite)*UDP_MAX_NETGAMES);
				num_active_udp_changed = 1;
				num_active_udp_games = 0;
				net_udp_request_game_info(GBcast, 1);

#ifdef IPv6
				net_udp_request_game_info(GMcast_v6, 1);
#endif
				break;
			}
#ifdef USE_TRACKER
			if( key == KEY_F6 )
			{
				// Zero the list
				memset( Active_udp_games, 0, sizeof( UDP_netgame_info_lite ) * UDP_MAX_NETGAMES );
				num_active_udp_changed = 1;
				num_active_udp_games = 0;
				
				// Request from the tracker
				udp_tracker_reqgames();
				
				// Break off
				break;
			}
#endif
			if (key == KEY_ESC)
			{
				if (dj->connecting)
				{
					dj->connecting = 0;
					return 1;
				}
				break;
			}
			break;
		}
		case EVENT_NEWMENU_SELECTED:
		{
			if (((citem+(NLPage*UDP_NETGAMES_PPAGE)) >= 4) && (((citem+(NLPage*UDP_NETGAMES_PPAGE))-4) <= num_active_udp_games-1))
			{
				multi_new_game();
				net_udp_reset_connection_statuses();
				N_players = 0;
				change_playernum_to(1);
				dj->start_time = timer_query();
				dj->last_time = 0;
				memcpy((struct _sockaddr *)&dj->host_addr, (struct _sockaddr *)&Active_udp_games[(citem+(NLPage*UDP_NETGAMES_PPAGE))-4].game_addr, sizeof(struct _sockaddr));
				memcpy((struct _sockaddr *)&Netgame.players[0].protocol.udp.addr, (struct _sockaddr *)&dj->host_addr, sizeof(struct _sockaddr));
				dj->connecting = 1;
				return 1;
			}
			else
			{
				nm_messagebox(TXT_SORRY, 1, TXT_OK, TXT_INVALID_CHOICE);
				return -1; // invalid game selected - stay in the menu
			}
			break;
		}
		case EVENT_WINDOW_CLOSE:
		{
			d_free(ljtext);
			d_free(menus);
			d_free(dj);
			if(observer_data_buffer != 0) {
				d_free(observer_data_buffer);
			}
			if (!Game_wind)
			{
				net_udp_close();
				Network_status = NETSTAT_MENU;	// they cancelled
			}
			return 0;
		}
		default:
			break;
	}

	net_udp_listen();

	if (!num_active_udp_changed && !newpage)
		return 0;

	num_active_udp_changed = 0;

	// Copy the active games data into the menu options
	for (i = 0; i < UDP_NETGAMES_PPAGE; i++)
	{
		int game_status = Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].game_status;
		int j,x, k,tx,ty,ta,nplayers = 0;
		char levelname[8],MissName[25],GameName[25],thold[2],status[9];
		thold[1]=0;

		if ((i+(NLPage*UDP_NETGAMES_PPAGE)) >= num_active_udp_games)
		{
			snprintf(menus[i+4].text, sizeof(char)*74, "%d.                                                                      ",(i+(NLPage*UDP_NETGAMES_PPAGE))+1);
			continue;
		}

		// These next two loops protect against menu skewing
		// if missiontitle or gamename contain a tab

		for (x=0,tx=0,k=0,j=0;j<15;j++)
		{
			if (Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].mission_title[j]=='\t')
				continue;
			thold[0]=Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].mission_title[j];
			gr_get_string_size (thold,&tx,&ty,&ta);

			if ((x+=tx)>=FSPACX(55))
			{
				MissName[k]=MissName[k+1]=MissName[k+2]='.';
				k+=3;
				break;
			}

			MissName[k++]=Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].mission_title[j];
		}
		MissName[k]=0;

		for (x=0,tx=0,k=0,j=0;j<15;j++)
		{
			if (Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].game_name[j]=='\t')
				continue;
			thold[0]=Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].game_name[j];
			gr_get_string_size (thold,&tx,&ty,&ta);

			if ((x+=tx)>=FSPACX(55))
			{
				GameName[k]=GameName[k+1]=GameName[k+2]='.';
				k+=3;
				break;
			}
			GameName[k++]=Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].game_name[j];
		}
		GameName[k]=0;

		nplayers = Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].numconnected;

		if (Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].levelnum < 0)
			snprintf(levelname, sizeof(levelname), "S%d", -Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].levelnum);
		else
			snprintf(levelname, sizeof(levelname), "%d", Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].levelnum);

		if (game_status == NETSTAT_STARTING)
			snprintf(status, sizeof(status), "FORMING ");
		else if (game_status == NETSTAT_PLAYING)
		{
			if (Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].RefusePlayers)
				snprintf(status, sizeof(status), "RESTRICT");
			else if (Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].game_flags & NETGAME_FLAG_CLOSED)
				snprintf(status, sizeof(status), "CLOSED  ");
			else
				snprintf(status, sizeof(status), "OPEN    ");
		}
		else
			snprintf(status, sizeof(status), "BETWEEN ");
		
		unsigned gamemode = Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].gamemode;
		snprintf (menus[i+4].text,sizeof(char)*74,"%d.\t%s \t%s \t  %d/%d \t%s \t %s \t%s",(i+(NLPage*UDP_NETGAMES_PPAGE))+1,GameName,(gamemode < sizeof(GMNamesShrt) / sizeof(GMNamesShrt[0])) ? GMNamesShrt[gamemode] : "INVALID",nplayers, Active_udp_games[(i+(NLPage*UDP_NETGAMES_PPAGE))].max_numplayers,MissName,levelname,status);
			
		Assert(strlen(menus[i+4].text) < 75);
	}
	return 0;
}

void net_udp_list_join_game()
{
	int i = 0;
	newmenu_item *m;
	direct_join *dj;

	CALLOC(m, newmenu_item, ((UDP_NETGAMES_PPAGE+4)*2)+1);
	if (!m)
		return;
	MALLOC(ljtext, char, (((UDP_NETGAMES_PPAGE+4)*2)+1)*74);
	if (!ljtext)
	{
		d_free(m);
		return;
	}
	CALLOC(dj, direct_join, 1);
	if (!dj)
		return;

	net_udp_init();
	if (udp_open_socket(0, GameArg.MplUdpMyPort != 0?GameArg.MplUdpMyPort:UDP_PORT_DEFAULT) < 0)
		return;

	if (GameArg.MplUdpMyPort != 0)
		if (udp_open_socket(1, UDP_PORT_DEFAULT) < 0)
			nm_messagebox(TXT_WARNING, 1, TXT_OK, "Cannot open default port!\nYou can only scan for games\nmanually.");

	// prepare broadcast address to discover games
	memset(&GBcast, '\0', sizeof(struct _sockaddr));
	udp_dns_filladdr(UDP_BCAST_ADDR, UDP_PORT_DEFAULT, &GBcast);
#ifdef IPv6
	memset(&GMcast_v6, '\0', sizeof(struct _sockaddr));
	udp_dns_filladdr(UDP_MCASTv6_ADDR, UDP_PORT_DEFAULT, &GMcast_v6);
#endif

	change_playernum_to(1);
	N_players = 0;
	Network_send_objects = 0;
	Network_sending_extras=0;
	Network_rejoined=0;

	Network_status = NETSTAT_BROWSING; // We are looking at a game menu

	net_udp_flush();
	net_udp_listen();  // Throw out old info

	num_active_udp_games = 0;

	memset(Active_udp_games, 0, sizeof(UDP_netgame_info_lite)*UDP_MAX_NETGAMES);

	gr_set_fontcolor(BM_XRGB(15,15,23),-1);

	m[0].text = ljtext;
	m[0].type = NM_TYPE_TEXT;
	snprintf( m[0].text, sizeof(char)*74, "\tF4/F5/F6: (Re)Scan for all/LAN/Tracker Games." );
	m[1].text = ljtext + 74*1;
	m[1].type = NM_TYPE_TEXT;
	snprintf( m[1].text, sizeof(char)*74, "\tPgUp/PgDn: Flip Pages." );
	m[2].text = ljtext + 74*2;
	m[2].type = NM_TYPE_TEXT;
	snprintf( m[2].text, sizeof(char)*74, " " );
	m[3].text = ljtext + 74*3;
	m[3].type = NM_TYPE_TEXT;
	snprintf (m[3].text, sizeof(char)*74, "\tGAME \tMODE \t#PLYRS \tMISSION \tLEV \tSTATUS");

	for (i = 0; i < UDP_NETGAMES_PPAGE; i++) {
		m[i+4].text = ljtext + 74 * (i+4);
		m[i+4].type = NM_TYPE_MENU;
		snprintf(m[i+4].text,sizeof(char)*74,"%d.                                                                      ", i+1);
	}

	num_active_udp_changed = 1;
	newmenu_dotiny("NETGAMES", NULL,(UDP_NETGAMES_PPAGE+4), m, 1, (int (*)(newmenu *, d_event *, void *))net_udp_list_join_poll, dj);
}

int wing_color_used(int color, int ignore) {
	for(int i = 0; i < N_players; i++) {
		if(i == ignore) continue;

		if(Netgame.players[i].color == color)
			return 1;
	}

	return 0;
}

int color_used(int wingcolor, int missilecolor, int ignore) {
	for(int i = (Netgame.host_is_obs ? 1 : 0); i < N_players; i++) {
		if(i == ignore) continue;

		if(Netgame.players[i].color == wingcolor &&
		   Netgame.players[i].missilecolor == missilecolor )
			return 1;
	}

	return 0;
}

void resolve_color_conflicts(int np) { // New Player
	int new_wing_color = Netgame.players[np].color;
	int new_missile_color = Netgame.players[np].missilecolor;

	while(color_used(new_wing_color, new_missile_color, np)) {

		// Fix it
		new_wing_color    = rand() % 8;
		new_missile_color = rand() % 8;

		Netgame.players[np].color = new_wing_color;
		Netgame.players[np].missilecolor = new_missile_color; 
	}
}

void net_udp_send_sequence_packet(UDP_sequence_packet seq, struct _sockaddr recv_addr)
{
	int len = 0;
	ubyte buf[UPID_SEQUENCE_SIZE];

	len = 0;
	memset(buf, 0, sizeof(buf));
	buf[0] = seq.type;						len++;
	PUT_INTEL_INT(buf + len, netgame_token); len += 4; 
	memcpy(&buf[len], seq.player.callsign, CALLSIGN_LEN+1);		len += CALLSIGN_LEN+1;
	buf[len] = seq.player.connected;				len++;
	buf[len] = seq.player.rank;					len++;
	buf[len] = seq.player.color;                len++;
	buf[len] = seq.player.missilecolor;                len++;
	buf[len] = is_observer() ? 1 : 0;     len++; 
	memcpy(buf + len, &seq.player.protocol.udp.addr, sizeof(struct _sockaddr));  len += sizeof(struct _sockaddr); 
	
	dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&recv_addr, sizeof(struct _sockaddr));
}

void net_udp_receive_sequence_packet(ubyte *data, UDP_sequence_packet *seq, struct _sockaddr sender_addr)
{
	int len = 0;
	
	seq->type = data[0];						len++;
	seq->token = GET_INTEL_INT(data + len); len += 4;  
	multi_copy_text(seq->player.callsign, &(data[len]), CALLSIGN_LEN);	len += CALLSIGN_LEN+1;
	seq->player.connected = data[len];				len++;
	memcpy (&(seq->player.rank),&(data[len]),1);			len++;
	seq->player.color = data[len]; len++; 
	seq->player.missilecolor = data[len]; len++; 
	seq->player.observer = data[len]; len++;
	
	if(seq->type == UPID_ADDPLAYER ) {
		memcpy(&(seq->player.protocol.udp.addr), data + len, sizeof(struct _sockaddr)); len += sizeof(struct _sockaddr);

		struct sockaddr_in *addrin = (struct sockaddr_in*) &seq->player.protocol.udp.addr;
		char *ip = inet_ntoa(addrin->sin_addr); 
		ushort port = SWAPSHORT(addrin->sin_port);
		con_printf(CON_DEBUG, "New player joined from ip %s port %d\n", ip, port); 

	} else if (multi_i_am_master()) {
		memcpy(&seq->player.protocol.udp.addr, (struct _sockaddr *)&sender_addr, sizeof(struct _sockaddr));
	}
}

void net_udp_init()
{
	// So you want to play a netgame, eh?  Let's a get a few things straight

#ifdef _WIN32
{
	WORD wVersionRequested;
	WSADATA wsaData;
	wVersionRequested = MAKEWORD(2, 2);
	WSACleanup();
	if (WSAStartup( wVersionRequested, &wsaData))
		nm_messagebox( TXT_ERROR, 1, TXT_OK, "Cannot init Winsock!"); // no break here... game will fail at socket creation anyways...
}
#endif

	if( UDP_Socket[0] != -1 )
		udp_close_socket(0);
	if( UDP_Socket[1] != -1 )
		udp_close_socket(1);

	memset(&Netgame, 0, sizeof(netgame_info));
	memset(&UDP_Seq, 0, sizeof(UDP_sequence_packet));
	memset(&UDP_MData, 0, sizeof(UDP_mdata_info));
	net_udp_noloss_init_mdata_queue();
	UDP_Seq.type = UPID_REQUEST;
	memcpy(UDP_Seq.player.callsign, Players[Player_num].callsign, CALLSIGN_LEN+1);

	UDP_Seq.player.rank=GetMyNetRanking();	
	UDP_Seq.player.color = PlayerCfg.ShipColor;
	UDP_Seq.player.missilecolor = PlayerCfg.MissileColor;

	multi_new_game();
	net_udp_flush();
	
#ifdef USE_TRACKER
	// Initialize the tracker info
	udp_tracker_init();
#endif
}

void net_udp_close()
{
#ifdef _WIN32
	WSACleanup();
#endif

	if( UDP_Socket[0] != -1 )
		udp_close_socket(0);
	if( UDP_Socket[1] != -1 )
		udp_close_socket(1);
	if( UDP_Socket[2] != -1 )
		udp_close_socket(2);
}

// Send PID_ENDLEVEL in regular intervals and listen for them (host also does the packets for playing clients)
int net_udp_kmatrix_poll1( newmenu *menu, d_event *event, void *userdata )
{
	// Polling loop for End-of-level menu
	if (event->type != EVENT_WINDOW_DRAW)
		return 0;
	
	menu = menu;
	userdata = userdata;

	net_udp_do_frame(0, 1);
	
	return 0;
}

// Same as above but used when player pressed ESC during kmatrix (host also does the packets for playing clients)
extern fix64 StartAbortMenuTime;
int net_udp_kmatrix_poll2( newmenu *menu, d_event *event, void *userdata )
{
	int rval = 0;

	// Polling loop for End-of-level menu
	if (event->type != EVENT_WINDOW_DRAW)
		return 0;
	
	menu = menu;
	userdata = userdata;
	
	if (timer_query() > (StartAbortMenuTime+(F1_0*3)))
		rval = -2;

	net_udp_do_frame(0, 1);
	
	return rval;
}

int net_udp_endlevel(int *secret)
{
	// Do whatever needs to be done between levels

	int i;

	if (EMULATING_D1)
	{
		// We do not really check if a player has actually found a secret level... yeah, I am too lazy! So just go there and pretend we did!
		for (i = 0; i < N_secret_levels; i++)
		{
			if (Current_level_num == Secret_level_table[i])
			{
				*secret = 1;
				break;
			}
		}
	}
	else
		*secret = 0;

	Network_status = NETSTAT_ENDLEVEL; // We are between levels
	net_udp_listen();
	net_udp_send_endlevel_packet();

	for (i=0; i<N_players; i++) 
	{
		Netgame.players[i].LastPacketTime = timer_query();
	}

	net_udp_update_netgame();

	return(0);
}

int 
net_udp_can_join_netgame(netgame_info *game, ubyte join_as_obs)
{
	// Can this player rejoin a netgame in progress?

	int i, num_players;

	if (game->game_status == NETSTAT_STARTING)
		return 1;

	if (game->game_status != NETSTAT_PLAYING)
	{
		return 0;
	}

	if (join_as_obs) 
		return 1;

	// Game is in progress, figure out if this guy can re-join it

	num_players = game->numplayers;

	if (!(game->game_flags & NETGAME_FLAG_CLOSED)) {
		// Look for player that is not connected
		
		if (game->numconnected==game->max_numplayers)
			return (2);
		
		if (game->RefusePlayers)
			return (3);
		
		if (game->numplayers < game->max_numplayers)
			return 1;

		if (game->numconnected<num_players)
			return 1;
	}

	// Search to see if we were already in this closed netgame in progress

	for (i = 0; i < num_players; i++) {
		if ( (!d_stricmp(Players[Player_num].callsign, game->players[i].callsign)) && game->players[i].protocol.udp.isyou )
			break;
	}

	if (i != num_players)
		return 1;

	return 0;
}

// do UDP stuff to disconnect a player. Should ONLY be called from multi_disconnect_player()
void net_udp_disconnect_player(int playernum)
{
	// A player has disconnected from the net game, take whatever steps are
	// necessary 

	if (playernum == Player_num) 
	{
		Int3(); // Weird, see Rob
		return;
	}

	if (VerifyPlayerJoined==playernum)
		VerifyPlayerJoined=-1;

	net_udp_noloss_clear_mdata_got(playernum);
}

void
net_udp_new_player(UDP_sequence_packet *their)
{
	int pnum;

	pnum = their->player.connected;

	if (pnum < 0 || pnum >= MAX_PLAYERS)
		return;

	Assert(pnum < Netgame.max_numplayers);
	
	if (Newdemo_state == ND_STATE_RECORDING) {
		int new_player;

		if (pnum == N_players)
			new_player = 1;
		else
			new_player = 0;
		newdemo_record_multi_connect(pnum, new_player, their->player.callsign);
	}

	memcpy(Players[pnum].callsign, their->player.callsign, CALLSIGN_LEN+1);
	memcpy(Netgame.players[pnum].callsign, their->player.callsign, CALLSIGN_LEN+1);
	if(Netgame.AllowPreferredColors) { 
		Netgame.players[pnum].color = their->player.color; 
		if(their->player.color > 7) { Netgame.players[pnum].color = pnum; }

		Netgame.players[pnum].missilecolor = their->player.missilecolor; 		
		if(their->player.missilecolor > 7) { Netgame.players[pnum].missilecolor = Netgame.players[pnum].color; }

		resolve_color_conflicts(pnum);		
	} else {
		Netgame.players[pnum].color = pnum; 
		Netgame.players[pnum].missilecolor = pnum;
	}	
	//memcpy(&Netgame.players[pnum].protocol.udp.addr, &their->player.protocol.udp.addr, sizeof(struct _sockaddr));
	update_address_for_player(pnum, their->player.protocol.udp.addr);
	ping_secret[pnum] = 0; // The one who had this number before may know it

	if(multi_i_am_master()) {
		connection_statuses[pnum].type = CONNT_DIRECT;
		Netgame.players[pnum].ping = 0; 
	} else {
		connection_statuses[pnum].type = CONNT_PROXY;
		connection_statuses[pnum].proxy_through = 0; // host
		connection_statuses[pnum].holepunch_attempts = 0;
	}

	struct sockaddr_in *addrin = (struct sockaddr_in*) &their->player.protocol.udp.addr;
	char *ip = inet_ntoa(addrin->sin_addr); 
	ushort port = SWAPSHORT(addrin->sin_port);
	con_printf(CON_DEBUG, "Received new player num %d at ip %s port %d\n", pnum, ip, port); 


	ClipRank (&their->player.rank);
	Netgame.players[pnum].rank=their->player.rank;

	Players[pnum].connected = CONNECT_PLAYING;
	Players[pnum].net_kills_total = 0;
	Players[pnum].net_killed_total = 0;
	memset(kill_matrix[pnum], 0, MAX_PLAYERS*sizeof(short)); 
	Players[pnum].score = 0;
	Players[pnum].flags = 0;
	Players[pnum].KillGoalCount=0;

	if (pnum == N_players)
	{
		N_players++;
		Netgame.numplayers = N_players;
	}

	digi_play_sample(SOUND_HUD_MESSAGE, F1_0);

	ClipRank (&their->player.rank);

	if (PlayerCfg.NoRankings)
		HUD_init_message(HM_MULTI, "'%s' %s\n",their->player.callsign, TXT_JOINING);
	else
		HUD_init_message(HM_MULTI, "%s'%s' %s\n",RankStrings[their->player.rank],their->player.callsign, TXT_JOINING);
	
	multi_make_ghost_player(pnum);

	multi_send_score();
	multi_sort_kill_list();

	net_udp_noloss_clear_mdata_got(pnum);
}

void net_udp_welcome_player(UDP_sequence_packet *their)
{
	// Add a player to a game already in progress
	int player_num;
	int i;

	WaitForRefuseAnswer=0;

	// Don't accept new players if we're ending this level.  Its safe to
	// ignore since they'll request again later

	// Nor while the mission is about to change: they'd join the old one.
	if ((Endlevel_sequence) || (Control_center_destroyed) || mswitch_busy())
	{
		net_log_comment("new player dumped due to endlevel sequence");
		net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_ENDLEVEL);
		return; 
	}

	if (Network_send_objects || Network_sending_extras)
	{
		// Ignore silently, we're already responding to someone and we can't
		// do more than one person at a time.  If we don't dump them they will
		// re-request in a few seconds.
		net_log_comment("new player ignored due to player already joining");
		return;
	}

	if (their->player.connected != Current_level_num)
	{
		net_log_comment("new player dumped due to wrong level number");
		net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_LEVEL);
		return;
	}

	int obsnum = -1;
	if(their->player.observer) {
		// An observer who comes back, for the next level for example, gets the same place again
		for (i = 0; i < Netgame.max_numobservers; i++) {
			if (is_same_addr(&Netgame.observers[i].protocol.udp.addr, &their->player.protocol.udp.addr)) {
				obsnum = i;
				break;
			}
			if (obsnum == -1 && !Netgame.observers[i].connected)
				obsnum = i;
		}
		if(obsnum == -1) {
			net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_FULL);
			return;
		}
	}

	player_num = -1;
	memset(&UDP_sync_player, 0, sizeof(UDP_sequence_packet));
	Network_player_added = 0;

	if(their->player.observer) {
		UDP_sync_player = *their;
		UDP_sync_player.player.connected = OBSERVER_PLAYER_ID;
		UDP_sync_obsnum = obsnum;
		Network_send_objects = 1;
		Network_send_objnum = -1;
		int came_back = Netgame.observers[obsnum].connected;
		Netgame.observers[obsnum].LastPacketTime = timer_query();
		Netgame.observers[obsnum].connected = 0; // Not yet connected, see net_udp_send_rejoin_sync
		Netgame.observers[obsnum].protocol.udp.addr = their->player.protocol.udp.addr;
		memcpy(Netgame.observers[obsnum].callsign, their->player.callsign, CALLSIGN_LEN+1);

		// Take them off the players' lists until then too, in case they give up
		if (came_back)
			multi_send_obs_update(1, 0);

		HUD_init_message(HM_MULTI, "%s is now observing.", UDP_sync_player.player.callsign);

		net_udp_send_objects();

		return;
	}

	for (i = 0; i < N_players; i++)
	{
		if ((!d_stricmp(Players[i].callsign, their->player.callsign )) && !memcmp((struct _sockaddr *)&their->player.protocol.udp.addr, (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr)))
		{
			player_num = i;
			break;
		}
	}

	if (player_num == -1)
	{
		// Player is new to this game

		if ( !(Netgame.game_flags & NETGAME_FLAG_CLOSED) && (N_players < Netgame.max_numplayers))
		{
			// Add player in an open slot, game not full yet

			player_num = N_players;
			Network_player_added = 1;
		}
		else if (Netgame.game_flags & NETGAME_FLAG_CLOSED)
		{
			// Slots are open but game is closed
			net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_CLOSED);
			return;
		}
		else
		{
			// Slots are full but game is open, see if anyone is
			// disconnected and replace the oldest player with this new one
		
			int oldest_player = -1;
			fix64 oldest_time = timer_query();
			int activeplayers = 0;

			Assert(N_players == Netgame.max_numplayers);

			for (i = 0; i < Netgame.numplayers; i++)
				if (Netgame.players[i].connected)
					activeplayers++;

			if (activeplayers == Netgame.max_numplayers)
			{
				// Game is full.
				net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_FULL);
				return;
			}

			for (i = 0; i < N_players; i++)
			{
				if ( (!Players[i].connected) && (Netgame.players[i].LastPacketTime < oldest_time))
				{
					oldest_time = Netgame.players[i].LastPacketTime;
					oldest_player = i;
				}
			}

			if (oldest_player == -1)
			{
				// Everyone is still connected 
				net_udp_dump_player(their->player.protocol.udp.addr, their->token,  DUMP_FULL);
				return;
			}
			else
			{
				// Found a slot!

				player_num = oldest_player;
				Network_player_added = 1;
			}
		}
	}
	else
	{
		// Player is reconnecting
		
		if (Players[player_num].connected)
		{
			return;
		}

		if (Newdemo_state == ND_STATE_RECORDING)
			newdemo_record_multi_reconnect(player_num);

		Network_player_added = 0;

		digi_play_sample(SOUND_HUD_MESSAGE, F1_0);

		if (PlayerCfg.NoRankings)
			HUD_init_message(HM_MULTI, "'%s' %s", Players[player_num].callsign, TXT_REJOIN);
		else
			HUD_init_message(HM_MULTI, "%s'%s' %s", RankStrings[Netgame.players[player_num].rank],Players[player_num].callsign, TXT_REJOIN);

		multi_send_score();

		net_udp_noloss_clear_mdata_got(player_num);
	}

	Players[player_num].KillGoalCount=0;

	// Send updated Objects data to the new/returning player

	
	UDP_sync_player = *their;
	UDP_sync_player.player.connected = player_num;
	player_tokens[player_num] = UDP_sync_player.token; 	
	Network_send_objects = 1;
	Network_send_objnum = -1;
	Netgame.players[player_num].LastPacketTime = timer_query();

	net_udp_send_objects();
}

int net_udp_objnum_is_past(int objnum)
{
	// determine whether or not a given object number has already been sent
	// to a re-joining player.
	
	int player_num = UDP_sync_player.player.connected;
	int obj_mode = !((object_owner[objnum] == -1) || (object_owner[objnum] == player_num));

	if (!Network_send_objects)
		return 0; // We're not sending objects to a new player

	if (obj_mode > Network_send_object_mode)
		return 0;
	else if (obj_mode < Network_send_object_mode)
		return 1;
	else if (objnum < Network_send_objnum)
		return 1;
	else
		return 0;
}

void net_udp_send_door_updates(int pnum)
{
	// Send door status when new player joins
	
	int i;
   
   pnum=pnum;

//   Assert (pnum>-1 && pnum<N_players);

	for (i = 0; i < Num_walls; i++)
	{
      if ((Walls[i].type == WALL_DOOR) && ((Walls[i].state == WALL_DOOR_OPENING) || (Walls[i].state == WALL_DOOR_WAITING) || (Walls[i].state == WALL_DOOR_OPEN)))
			multi_send_door_open_specific(pnum,Walls[i].segnum, Walls[i].sidenum,Walls[i].flags);
		else if ((Walls[i].type == WALL_BLASTABLE) && (Walls[i].flags & WALL_BLASTED))
			multi_send_door_open_specific(pnum,Walls[i].segnum, Walls[i].sidenum,Walls[i].flags);
		else if ((Walls[i].type == WALL_BLASTABLE) && (Walls[i].hps != WALL_HPS))
			multi_send_hostage_door_status(i);
		else
			multi_send_wall_status_specific(pnum,i,Walls[i].type,Walls[i].flags,Walls[i].state);
	}
}

void net_udp_process_monitor_vector(int vector)
{
	int i, j;
	int count = 0;
	segment *seg;
	
	for (i=0; i <= Highest_segment_index; i++)
	{
		int tm, ec, bm;
		seg = &Segments[i];
		for (j = 0; j < 6; j++)
		{
			if ( ((tm = seg->sides[j].tmap_num2) != 0) &&
				  ((ec = TmapInfo[tm&0x3fff].eclip_num) != -1) &&
				  ((bm = Effects[ec].dest_bm_num) != -1) )
			{
				if (vector & (1 << count))
				{
					seg->sides[j].tmap_num2 = bm | (tm&0xc000);
				}
				count++;
				Assert(count < 32);
			}
		}
	}
}

int net_udp_create_monitor_vector(void)
{
	int i, j, k;
	int num_blown_bitmaps = 0;
	int monitor_num = 0;
	#define NUM_BLOWN_BITMAPS 20
	int blown_bitmaps[NUM_BLOWN_BITMAPS];
	int vector = 0;
	segment *seg;

	for (i=0; i < Num_effects; i++)
	{
		if (Effects[i].dest_bm_num > 0) {
			for (j = 0; j < num_blown_bitmaps; j++)
				if (blown_bitmaps[j] == Effects[i].dest_bm_num)
					break;
			if (j == num_blown_bitmaps) {
				blown_bitmaps[num_blown_bitmaps++] = Effects[i].dest_bm_num;
				Assert(num_blown_bitmaps < NUM_BLOWN_BITMAPS);
			}
		}
	}
		
	for (i=0; i <= Highest_segment_index; i++)
	{
		int tm, ec;
		seg = &Segments[i];
		for (j = 0; j < 6; j++)
		{
			if ((tm = seg->sides[j].tmap_num2) != 0) 
			{
				if ( ((ec = TmapInfo[tm&0x3fff].eclip_num) != -1) &&
					  (Effects[ec].dest_bm_num != -1) )
				{
					monitor_num++;
					Assert(monitor_num < 32);
				}
				else
				{
					for (k = 0; k < num_blown_bitmaps; k++)
					{
						if ((tm&0x3fff) == blown_bitmaps[k])
						{
							vector |= (1 << monitor_num);
							monitor_num++;
							Assert(monitor_num < 32);
							break;
						}
					}
				}
			}
		}
	}
	return(vector);
}

void net_udp_stop_resync(UDP_sequence_packet *their)
{
	if ( (!memcmp((struct _sockaddr *)&UDP_sync_player.player.protocol.udp.addr, (struct _sockaddr *)&their->player.protocol.udp.addr, sizeof(struct _sockaddr))) &&
		(!d_stricmp(UDP_sync_player.player.callsign, their->player.callsign)) )
	{
		Network_send_objects = 0;
		Network_sending_extras=0;
		Network_rejoined=0;
		Player_joining_extras=-1;
		Network_send_objnum = -1;
	}
}

ubyte object_buffer[UPID_MAX_SIZE];

void net_udp_send_objects(void)
{
	sbyte owner, player_num = UDP_sync_player.player.connected;

	if (UDP_sync_player.player.observer) {
		player_num = OBSERVER_PLAYER_ID;
	}

	static int obj_count = 0;
	int loc = 0, i = 0, remote_objnum = 0, obj_count_frame = 0;
	static fix64 last_send_time = 0;
	
	if (last_send_time + (F1_0/50) > timer_query())
		return;
	last_send_time = timer_query();

	// Send clear objects array trigger and send player num

	Assert(Network_send_objects != 0);
	Assert(player_num >= 0);
	Assert(UDP_sync_player.player.observer || player_num < Netgame.max_numplayers);

	if (Endlevel_sequence || Control_center_destroyed)
	{
		// Endlevel started before we finished sending the goods, we'll
		// have to stop and try again after the level.
		net_log_comment("sending objects stopped due to end level");
		net_udp_dump_player(UDP_sync_player.player.protocol.udp.addr, UDP_sync_player.token, DUMP_ENDLEVEL);
		Network_send_objects = 0; 
		return;
	}

	memset(object_buffer, 0, UPID_MAX_SIZE);
	object_buffer[0] = UPID_OBJECT_DATA;
	PUT_INTEL_INT(object_buffer + 1, UDP_sync_player.token); 
	loc = 9;

	if (Network_send_objnum == -1)
	{
		obj_count = 0;
		Network_send_object_mode = 0;
		PUT_INTEL_INT(object_buffer+loc, -1);                       loc += 4;
		object_buffer[loc] = player_num;                            loc += 1;
		/* Placeholder for remote_objnum, not used here */          loc += 4;
		Network_send_objnum = 0;
		obj_count_frame = 1;
	}
	
	for (i = Network_send_objnum; i <= Highest_object_index; i++)
	{
		if ((Objects[i].type != OBJ_POWERUP) && (Objects[i].type != OBJ_PLAYER) &&
				(Objects[i].type != OBJ_CNTRLCEN) && (Objects[i].type != OBJ_GHOST) &&
				(Objects[i].type != OBJ_ROBOT) && (Objects[i].type != OBJ_HOSTAGE) &&
				!(Objects[i].type==OBJ_WEAPON && Objects[i].id==PMINE_ID))
			continue;
		if ((Network_send_object_mode == 0) && ((object_owner[i] != -1) && (object_owner[i] != player_num)))
			continue;
		if ((Network_send_object_mode == 1) && ((object_owner[i] == -1) || (object_owner[i] == player_num)))
			continue;

		if ( loc + sizeof(object_rw) + 9 > UPID_MAX_SIZE-1 )
			break; // Not enough room for another object

		obj_count_frame++;
		obj_count++;

		remote_objnum = objnum_local_to_remote(i, &owner);
		Assert(owner == object_owner[i]);

		PUT_INTEL_INT(object_buffer+loc, i);                        loc += 4;
		object_buffer[loc] = owner;                                 loc += 1;
		PUT_INTEL_INT(object_buffer+loc, remote_objnum);            loc += 4;
		// use object_rw to send objects for now. if object sometime contains some day contains something useful the client should know about, we should use it. but by now it's also easier to use object_rw because then we also do not need fix64 timer values.
		multi_object_to_object_rw(&Objects[i], (object_rw *)&object_buffer[loc]);
#ifdef WORDS_BIGENDIAN
		object_rw_swap((object_rw *)&object_buffer[loc], 1);
#endif
		loc += sizeof(object_rw);
	}

	if (obj_count_frame) // Send any objects we've buffered
	{
		Network_send_objnum = i;
		PUT_INTEL_INT(object_buffer+5, obj_count_frame);

		Assert(loc <= UPID_MAX_SIZE);

		dxx_sendto (UDP_Socket[0], object_buffer, loc, 0, (struct sockaddr *)&UDP_sync_player.player.protocol.udp.addr, sizeof(struct _sockaddr));
	}

	if (i > Highest_object_index)
	{
		if (Network_send_object_mode == 0)
		{
			Network_send_objnum = 0;
			Network_send_object_mode = 1; // go to next mode
		}
		else 
		{
			Assert(Network_send_object_mode == 1); 

			// Send count so other side can make sure he got them all
			object_buffer[0] = UPID_OBJECT_DATA;
			PUT_INTEL_INT(object_buffer+5, 1);
			PUT_INTEL_INT(object_buffer+9, -2);
			object_buffer[13] = player_num;
			PUT_INTEL_INT(object_buffer+14, obj_count);
			dxx_sendto (UDP_Socket[0], object_buffer, 18, 0, (struct sockaddr *)&UDP_sync_player.player.protocol.udp.addr, sizeof(struct _sockaddr));


			// Send sync packet which tells the player who he is and to start!
			net_udp_send_rejoin_sync(player_num);

			// Turn off send object mode
			Network_send_objnum = -1;
			Network_send_objects = 0;
			obj_count = 0;

			Network_sending_extras=9; // start to send extras
			VerifyPlayerJoined = Player_joining_extras = player_num;

			if(UDP_sync_player.player.observer) {
				VerifyPlayerJoined = -1;
			}

			return;
		} // mode == 1;
	} // i > Highest_object_index
}

int net_udp_verify_objects(int remote, int local)
{
	int i, nplayers = 0;

	if ((remote-local) > 10)
		return(2);

	for (i = 0; i <= Highest_object_index; i++)
	{
		if ((Objects[i].type == OBJ_PLAYER) || (Objects[i].type == OBJ_GHOST))
			nplayers++;
	}

	if (Netgame.max_numplayers<=nplayers)
		return(0);

	return(1);
}

static void net_udp_object_sync_failed(void)
{
	Network_status = NETSTAT_MENU; // stop us from receiving more before message
	nm_messagebox(NULL, 1, TXT_OK, TXT_NET_SYNC_FAILED);
}

// Set while we get the level's objects and our own. They keep the host's object numbers, so they must all be in
// before we look for free ones for the other players' objects.
static int object_sync_numbered = 0;

static void net_udp_end_numbered_objects(void)
{
	if (object_sync_numbered)
	{
		special_reset_objects();
		object_sync_numbered = 0;
	}
}

void net_udp_read_object_packet( ubyte *data, int data_len )
{
	multi_received_objects = 1; 

	// Object from another net player we need to sync with
	object *obj;
	sbyte obj_owner;
	static int object_count = 0, my_pnum = 0;
	int i = 0, segnum = 0, objnum = 0, remote_objnum = 0, nobj = 0, loc = 9;
	
	if (data_len < loc)
		return;

	nobj = GET_INTEL_INT(data + 5);

	for (i = 0; i < nobj; i++)
	{
		if (loc + 9 > data_len)
		{
			net_udp_object_sync_failed();
			return;
		}

		objnum = GET_INTEL_INT(data + loc);                         loc += 4;
		obj_owner = data[loc];                                      loc += 1;
		remote_objnum = GET_INTEL_INT(data + loc);                  loc += 4;

		// The owner is a player, or -1 for objects that came with the level
		if (objnum != -2 && (obj_owner < (objnum == -1 ? 0 : -1) || obj_owner >= MAX_PLAYERS))
		{
			net_udp_object_sync_failed();
			return;
		}

		if (objnum == -1) 
		{
			// Clear object array
			init_objects();
			Network_rejoined = 1;
			my_pnum = obj_owner;
			if(!is_observer()) { change_playernum_to(my_pnum); }
			object_sync_numbered = 1;
			object_count = 0;
		}
		else if (objnum == -2)
		{
			// Special debug checksum marker for entire send
			net_udp_end_numbered_objects();
			if (remote_objnum != object_count) {
				Int3();
			}
			if (net_udp_verify_objects(remote_objnum, object_count))
			{
				// Failed to sync up 
				net_udp_object_sync_failed();
				return;
			}
		}
		else if (!object_sync_numbered && ((obj_owner == my_pnum) || (obj_owner == -1)))
		{
			// Too late, its number may be taken already. Don't count it, as if its packet got lost.
			loc += sizeof(object_rw);
		}
		else 
		{
			object_count++;
			if ((obj_owner == my_pnum) || (obj_owner == -1)) 
				objnum = remote_objnum;
			else {
				net_udp_end_numbered_objects();
				objnum = obj_allocate();
			}
			if (objnum != -1) {
				if (objnum < 0 || objnum >= MAX_OBJECTS || loc + sizeof(object_rw) > data_len)
				{
					net_udp_object_sync_failed();
					return;
				}
#ifdef WORDS_BIGENDIAN
				object_rw_swap((object_rw *)&data[loc], 1);
#endif
				if (!multi_check_object_rw((object_rw *)&data[loc]))
				{
					net_udp_object_sync_failed();
					return;
				}
				obj = &Objects[objnum];
				if (obj->segnum != -1)
					obj_unlink(objnum);
				Assert(obj->segnum == -1);
				Assert(objnum < MAX_OBJECTS);
				multi_object_rw_to_object((object_rw *)&data[loc], obj);
				loc += sizeof(object_rw);
				segnum = obj->segnum;
				obj->next = obj->prev = obj->segnum = -1;
				obj->attached_obj = -1;
				obj_link(obj-Objects,segnum);
				if (obj_owner == my_pnum) 
					map_objnum_local_to_local(objnum);
				else if (obj_owner != -1)
					map_objnum_local_to_remote(objnum, remote_objnum, obj_owner);
				else
					object_owner[objnum] = -1;
			}
			else
				loc += sizeof(object_rw); // no room for it, go on with the next one
		} // For a standard onbject
	} // For each object in packet
}

// Finished sending objects
void net_udp_send_rejoin_sync(int player_num)
{
	int i, j;

	if (Netgame.max_numobservers > 0 && player_num == OBSERVER_PLAYER_ID)
	{
		Network_player_added = 0;
		Netgame.observers[UDP_sync_obsnum].connected = 1;
		Netgame.observers[UDP_sync_obsnum].LastPacketTime = timer_query();
		multi_send_obs_update(0, UDP_sync_obsnum);
	}
	else
	{
		Players[player_num].connected = CONNECT_PLAYING; // connect the new guy
		Netgame.players[player_num].LastPacketTime = timer_query();
	}

	if (Endlevel_sequence || Control_center_destroyed)
	{
		// Endlevel started before we finished sending the goods, we'll
		// have to stop and try again after the level.

		net_log_comment("rejoin dumped due to end level sequence");
		net_udp_dump_player(UDP_sync_player.player.protocol.udp.addr, UDP_sync_player.token, DUMP_ENDLEVEL);

		Network_send_objects = 0; 
		Network_sending_extras=0;
		return;
	}

	if (Network_player_added)
	{
		UDP_sync_player.type = UPID_ADDPLAYER;
		UDP_sync_player.player.connected = player_num;
		net_udp_new_player(&UDP_sync_player);

		for (i = 0; i < N_players; i++)
		{
			if ((i != player_num) && (i != Player_num) && (Players[i].connected))
				net_udp_send_sequence_packet( UDP_sync_player, Netgame.players[i].protocol.udp.addr);
		}
	}

	// Send sync packet to the new guy

	net_udp_update_netgame();

	// Fill in the kill list
	for (j=0; j<MAX_PLAYERS; j++)
	{
		for (i=0; i<MAX_PLAYERS;i++)
			Netgame.kills[j][i] = kill_matrix[j][i];
		Netgame.killed[j] = Players[j].net_killed_total;
		Netgame.player_kills[j] = Players[j].net_kills_total;
		Netgame.player_score[j] = Players[j].score;
	}

	Netgame.level_time = Players[Player_num].time_level;
	Netgame.monitor_vector = net_udp_create_monitor_vector();

	net_udp_send_game_info(UDP_sync_player.player.protocol.udp.addr, UPID_SYNC, 1, UDP_sync_player.token);

	return;
}

void net_udp_resend_sync_due_to_packet_loss()
{
	int i,j;

	if (!multi_i_am_master())
		return;

	net_udp_update_netgame();

	// Fill in the kill list
	for (j=0; j<MAX_PLAYERS; j++)
	{
		for (i=0; i<MAX_PLAYERS;i++)
			Netgame.kills[j][i] = kill_matrix[j][i];
		Netgame.killed[j] = Players[j].net_killed_total;
		Netgame.player_kills[j] = Players[j].net_kills_total;
		Netgame.player_score[j] = Players[j].score;
	}

	Netgame.level_time = Players[Player_num].time_level;
	Netgame.monitor_vector = net_udp_create_monitor_vector();

	net_udp_send_game_info(UDP_sync_player.player.protocol.udp.addr, UPID_SYNC, 0, UDP_sync_player.token);
}

char * net_udp_get_player_name( int objnum )
{
	if ( objnum < 0 ) return NULL; 
	if ( Objects[objnum].type != OBJ_PLAYER ) return NULL;
	if ( Objects[objnum].id >= MAX_PLAYERS ) return NULL;
	if ( Objects[objnum].id >= N_players ) return NULL;
	
	return Players[Objects[objnum].id].callsign;
}

void net_udp_add_player(UDP_sequence_packet *p)
{
	int i;

	if (p->player.observer) {
		return;
	}

	for (i=0; i<N_players; i++ )
	{
		if ( !memcmp( (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, (struct _sockaddr *)&p->player.protocol.udp.addr, sizeof(struct _sockaddr)))
		{
			Netgame.players[i].LastPacketTime = timer_query();
			if(Netgame.RetroProtocol && (! multi_i_am_master()) && (! multi_who_is_master() == i)) {
				//memcpy(&Netgame.players[i].protocol.udp.addr, &p->player.protocol.udp.addr, sizeof(struct _sockaddr)); 
				update_address_for_player(i, p->player.protocol.udp.addr);
				player_tokens[i] = p->token;

				resetProxy(i); 
				reattemptDirect(i);
				if(Netgame.AllowPreferredColors) { 
					Netgame.players[i].color = p->player.color;
					if(Netgame.players[i].color > 7) { Netgame.players[i].color = i; }

					Netgame.players[i].missilecolor = p->player.missilecolor; 		
					if(p->player.missilecolor > 7) { Netgame.players[i].missilecolor = Netgame.players[i].color; }
				
					resolve_color_conflicts(i);
				} else { 
					Netgame.players[i].color = i; 
					Netgame.players[i].missilecolor = i; 
				}
			}
			return;		// already got them
		}
	}

	if ( N_players >= MAX_PLAYERS )
	{
		return;		// too many of em
	}

	ClipRank (&p->player.rank);
	memcpy( Netgame.players[N_players].callsign, p->player.callsign, CALLSIGN_LEN+1 );
	if(Netgame.AllowPreferredColors) {
		Netgame.players[N_players].color = p->player.color;
		if(Netgame.players[N_players].color > 7) { Netgame.players[N_players].color = N_players; }

		Netgame.players[N_players].missilecolor = p->player.missilecolor;
		if(Netgame.players[N_players].missilecolor > 7) { Netgame.players[N_players].missilecolor = Netgame.players[N_players].color; }

		resolve_color_conflicts(N_players);
	} else {
		Netgame.players[N_players].color = N_players;
		Netgame.players[N_players].missilecolor = N_players;
	}
	//memcpy( (struct _sockaddr *)&Netgame.players[N_players].protocol.udp.addr, (struct _sockaddr *)&p->player.protocol.udp.addr, sizeof(struct _sockaddr) );
	update_address_for_player(N_players, p->player.protocol.udp.addr);
	Netgame.players[N_players].rank=p->player.rank;
	Netgame.players[N_players].connected = CONNECT_PLAYING;
	Players[N_players].KillGoalCount=0;
	Players[N_players].connected = CONNECT_PLAYING;
	Netgame.players[N_players].LastPacketTime = timer_query();
	player_tokens[N_players] = p->token;

	N_players++;
	Netgame.numplayers = N_players;

	if(Netgame.RetroProtocol && (! multi_i_am_master()) && (! multi_who_is_master() == N_players)) {
		//memcpy(&Netgame.players[i].protocol.udp.addr, &p->player.protocol.udp.addr, sizeof(struct _sockaddr)); 
		update_address_for_player(i, p->player.protocol.udp.addr);
		resetProxy(i);
		reattemptDirect(i);
	}

	net_udp_send_netgame_update();
}

// One of the players decided not to join the game

void net_udp_remove_player(UDP_sequence_packet *p)
{
	int i,pn;
	
	pn = -1;
	for (i=0; i<N_players; i++ )
	{
		if (!memcmp((struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, (struct _sockaddr *)&p->player.protocol.udp.addr, sizeof(struct _sockaddr)))
		{
			pn = i;
			break;
		}
	}
	
	if (pn < 0 )
		return;

	for (i=pn; i<N_players-1; i++ )
	{
		memcpy( Netgame.players[i].callsign, Netgame.players[i+1].callsign, CALLSIGN_LEN+1 );
		//memcpy( (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, (struct _sockaddr *)&Netgame.players[i+1].protocol.udp.addr, sizeof(struct _sockaddr) );
		update_address_for_player(i, Netgame.players[i+1].protocol.udp.addr);
		Netgame.players[i].rank=Netgame.players[i+1].rank;		
		Netgame.players[i].color=Netgame.players[i+1].color;
		Netgame.players[i].missilecolor=Netgame.players[i+1].missilecolor;
		ClipRank (&Netgame.players[i].rank);
	}
		
	N_players--;
	Netgame.numplayers = N_players;

	net_udp_send_netgame_update();
}

void net_udp_dump_player(struct _sockaddr dump_addr, int their_token, int why)
{
	// Inform player that he was not chosen for the netgame

	ubyte buf[UPID_DUMP_SIZE];
	int i;
	
	if(their_token == 0) { 
		net_log_comment("Sending dump using netgame token"); 
		their_token = netgame_token; 
	} else {
		net_log_comment("Sending dump using player token"); 
	}

	buf[0] = UPID_DUMP;
	PUT_INTEL_INT(buf + 1, their_token); 
	buf[5] = why;
	
	dxx_sendto (UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&dump_addr, sizeof(struct _sockaddr));

	if (multi_i_am_master())
		for (i = 1; i < N_players; i++)
			if (!memcmp((struct _sockaddr *)&dump_addr, (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr)))
				multi_disconnect_player(i);
}

void net_udp_update_netgame(void)
{
	// Update the netgame struct with current game variables

	int i, j;

	Netgame.numconnected=0;
	for (i=0;i<N_players;i++)
		if (Players[i].connected)
			Netgame.numconnected++;

// This is great: D2 1.0 and 1.1 ignore upper part of the game_flags field of
//	the lite_info struct when you're sitting on the join netgame screen.  We can
//	"sneak" Hoard information into this field.  This is better than sending 
//	another packet that could be lost in transit.

	if (HoardEquipped())
	{
		if (Game_mode & GM_HOARD)
		{
			Netgame.game_flags |=NETGAME_FLAG_HOARD;
			if (Game_mode & GM_TEAM)
				Netgame.game_flags |=NETGAME_FLAG_TEAM_HOARD;
		}
		else
		{
			Netgame.game_flags &= ~NETGAME_FLAG_HOARD;
			Netgame.game_flags &= ~NETGAME_FLAG_TEAM_HOARD;
		}
	}
	
	if (Network_status == NETSTAT_STARTING)
		return;

	Netgame.numplayers = N_players;
	Netgame.game_status = Network_status;

	for (i = 0; i < MAX_PLAYERS; i++) 
	{
		Netgame.players[i].connected = Players[i].connected;
		for(j = 0; j < MAX_PLAYERS; j++)
			Netgame.kills[i][j] = kill_matrix[i][j];

		Netgame.killed[i] = Players[i].net_killed_total;
		Netgame.player_kills[i] = Players[i].net_kills_total;
		Netgame.player_score[i] = Players[i].score;
		Netgame.player_flags[i] = (Players[i].flags & (PLAYER_FLAGS_BLUE_KEY | PLAYER_FLAGS_RED_KEY | PLAYER_FLAGS_GOLD_KEY));
	}
	Netgame.team_kills[0] = team_kills[0];
	Netgame.team_kills[1] = team_kills[1];
	Netgame.levelnum = Current_level_num;
}

/* Send an updated endlevel status to everyone (if we are host) or host (if we are client)  */
void net_udp_send_endlevel_packet(void)
{
	int i = 0, j = 0, len = 0;

	if (is_observer() && !multi_i_am_master()) {
		// Don't send this packet as observer.  The host has to, even when observing: the players wait for it.
		return;
	}

	if (multi_i_am_master())
	{
		ubyte buf[UPID_MAX_SIZE];

		memset(buf, 0, sizeof(buf));

		buf[len] = UPID_ENDLEVEL_H;											len++;
		PUT_INTEL_INT(buf + len, netgame_token); 							len += 4; 
		buf[len] = Countdown_seconds_left;									len++;

		for (i = 0; i < MAX_PLAYERS; i++)
		{
			buf[len] = Players[i].connected;								len++;
			PUT_INTEL_SHORT(buf + len, Players[i].net_kills_total);			len += 2;
			PUT_INTEL_SHORT(buf + len, Players[i].net_killed_total);		len += 2;
		}

		for (i = 0; i < MAX_PLAYERS; i++)
		{
			for (j = 0; j < MAX_PLAYERS; j++)
			{
				PUT_INTEL_SHORT(buf + len, kill_matrix[i][j]);				len += 2;
			}
		}

		for (i = 1; i < MAX_PLAYERS; i++)
			if (Players[i].connected != CONNECT_DISCONNECTED)
				dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));

		forward_to_observers(buf, len, 1);
	}
	else
	{
		ubyte buf[UPID_MAX_SIZE];

		memset(buf, 0,  sizeof(buf));

		buf[len] = UPID_ENDLEVEL_C;											len++;
		PUT_INTEL_INT(buf + len, netgame_token); 							len += 4; 
		buf[len] = Player_num;												len++;
		buf[len] = Players[Player_num].connected;							len++;
		buf[len] = Countdown_seconds_left;									len++;
		PUT_INTEL_SHORT(buf + len, Players[Player_num].net_kills_total);	len += 2;
		PUT_INTEL_SHORT(buf + len, Players[Player_num].net_killed_total);	len += 2;

		for (i = 0; i < MAX_PLAYERS; i++)
		{
			PUT_INTEL_SHORT(buf + len, kill_matrix[Player_num][i]);			len += 2;
		}

		dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[0].protocol.udp.addr, sizeof(struct _sockaddr));
	}
}

void net_udp_send_version_deny(struct _sockaddr sender_addr)
{
	ubyte buf[UPID_VERSION_DENY_SIZE];
	
	buf[0] = UPID_VERSION_DENY;
	PUT_INTEL_SHORT(buf + 1, DXX_VERSION_MAJORi);
	PUT_INTEL_SHORT(buf + 3, DXX_VERSION_MINORi);
	PUT_INTEL_SHORT(buf + 5, DXX_VERSION_MICROi);
	PUT_INTEL_SHORT(buf + 7, MULTI_PROTO_VERSION);
	
	dxx_sendto (UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&sender_addr, sizeof(struct _sockaddr));
}

void net_udp_process_version_deny(ubyte *data, struct _sockaddr sender_addr)
{
	Netgame.protocol.udp.program_iver[0] = GET_INTEL_SHORT(&data[1]);
	Netgame.protocol.udp.program_iver[1] = GET_INTEL_SHORT(&data[3]);
	Netgame.protocol.udp.program_iver[2] = GET_INTEL_SHORT(&data[5]);
	Netgame.protocol.udp.program_iver[3] = GET_INTEL_SHORT(&data[7]);
	Netgame.protocol.udp.valid = -1;
}

void net_udp_request_game_info(struct _sockaddr game_addr, int lite)
{
	ubyte buf[UPID_GAME_INFO_REQ_SIZE];
	
	buf[0] = (lite?UPID_GAME_INFO_LITE_REQ:UPID_GAME_INFO_REQ);
	memcpy(&(buf[1]), UDP_REQ_ID, 4);
	PUT_INTEL_SHORT(buf + 5, DXX_VERSION_MAJORi);
	PUT_INTEL_SHORT(buf + 7, DXX_VERSION_MINORi);
	PUT_INTEL_SHORT(buf + 9, DXX_VERSION_MICROi);
	if (!lite)
		PUT_INTEL_SHORT(buf + 11, MULTI_PROTO_VERSION);
	
	dxx_sendto (UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&game_addr, sizeof(struct _sockaddr));
}

// Check request for game info. Return 1 if sucessful; -1 if version mismatch; 0 if wrong game or some other error - do not process
int net_udp_check_game_info_request(ubyte *data, int lite)
{
	short sender_iver[4] = { 0, 0, 0, 0 };
	char sender_id[4] = "";

	memcpy(&sender_id, &(data[1]), 4);
	sender_iver[0] = GET_INTEL_SHORT(&(data[5]));
	sender_iver[1] = GET_INTEL_SHORT(&(data[7]));
	sender_iver[2] = GET_INTEL_SHORT(&(data[9]));
	if (!lite)
		sender_iver[3] = GET_INTEL_SHORT(&(data[11]));
	
	if (memcmp(&sender_id, UDP_REQ_ID, 4))
		return 0;
	
	if ((sender_iver[0] != DXX_VERSION_MAJORi) || (sender_iver[1] != DXX_VERSION_MINORi) || (sender_iver[2] != DXX_VERSION_MICROi) || (!lite && sender_iver[3] != MULTI_PROTO_VERSION))
		return -1;
		
	return 1;
}

extern fix ThisLevelTime;

void net_udp_send_game_info(struct _sockaddr sender_addr, ubyte info_upid, ubyte send_to_observers, uint player_token)
{
	//static fix64 last_full_req_time = 0;
	//if (timer_query() < last_full_req_time+(F1_0/5)) // answer 5 times per second max
	//	break;
	//last_full_req_time = timer_query();

	//static fix64 last_lite_req_time = 0;
	//if (timer_query() < last_lite_req_time+(F1_0/8))// answer 8 times per second max
	//	break;
	//last_lite_req_time = timer_query();	

	// Send game info to someone who requested it

	int len = 0;
	
	net_udp_update_netgame(); // Update the values in the netgame struct
	
	if (info_upid == UPID_GAME_INFO_LITE)
	{
		ubyte buf[UPID_GAME_INFO_LITE_SIZE];
		int tmpvar = 0;

		memset(buf, 0, sizeof(buf));
		
		buf[0] = info_upid;								len++;				// 1
		PUT_INTEL_SHORT(buf + len, DXX_VERSION_MAJORi); 						len += 2;			// 3
		PUT_INTEL_SHORT(buf + len, DXX_VERSION_MINORi); 						len += 2;			// 5
		PUT_INTEL_SHORT(buf + len, DXX_VERSION_MICROi); 						len += 2;			// 7
		PUT_INTEL_INT(buf + len, Netgame.protocol.udp.GameID);				len += 4;			// 11
		memcpy(&(buf[len]), Netgame.game_name, NETGAME_NAME_LEN+1);			len += (NETGAME_NAME_LEN+1);	
		memcpy(&(buf[len]), Netgame.mission_title, MISSION_NAME_LEN+1);			len += (MISSION_NAME_LEN+1);
		memcpy(&(buf[len]), Netgame.mission_name, 9);				len += 9;
		PUT_INTEL_INT(buf + len, Netgame.levelnum);					len += 4;
		buf[len] = Netgame.gamemode;							len++;
		buf[len] = Netgame.RefusePlayers;						len++;
		buf[len] = Netgame.difficulty;							len++;
		tmpvar = Netgame.game_status;
		if (Endlevel_sequence || Control_center_destroyed)
			tmpvar = NETSTAT_ENDLEVEL;
		if (Netgame.PlayTimeAllowed)
		{
			if ( (f2i((i2f (Netgame.PlayTimeAllowed*5*60))-ThisLevelTime)) < 30 )
			{
				tmpvar = NETSTAT_ENDLEVEL;
			}
		}
		buf[len] = tmpvar;								len++;
		buf[len] = Netgame.numconnected;						len++;
		buf[len] = Netgame.max_numplayers;						len++;
		buf[len] = Netgame.game_flags;							len++;
		
		dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&sender_addr, sizeof(struct _sockaddr));
	}
	else
	{
		ubyte buf[UPID_GAME_INFO_SIZE];
		int i = 0, j = 0, tmpvar = 0;
		
		memset(buf, 0, sizeof(buf));

		buf[0] = info_upid;								len++;
		PUT_INTEL_SHORT(buf + len, DXX_VERSION_MAJORi); 						len += 2;
		PUT_INTEL_SHORT(buf + len, DXX_VERSION_MINORi); 						len += 2;
		PUT_INTEL_SHORT(buf + len, DXX_VERSION_MICROi); 						len += 2;
		for (i = 0; i < MAX_PLAYERS+4; i++)
		{
			memcpy(&buf[len], Netgame.players[i].callsign, CALLSIGN_LEN+1); 	len += CALLSIGN_LEN+1;
			buf[len] = Netgame.players[i].connected;				len++;
			buf[len] = Netgame.players[i].rank;					len++;
			buf[len] = Netgame.players[i].color;                 len++; 
			buf[len] = Netgame.players[i].missilecolor;				len++;
			if (!memcmp((struct _sockaddr *)&sender_addr, (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr))) {
				buf[len] = 1; len++; 
			} else {
				buf[len] = 0;							len++;
			}

			if(info_upid == UPID_SYNC && Netgame.RetroProtocol) {
				memcpy(&buf[len], &Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr)); len += sizeof(struct _sockaddr);
			} //else {
				//memset(buf + len, 0, sizeof(struct _sockaddr)); len += sizeof(struct _sockaddr);
			//}
			
		}

		memcpy(&(buf[len]), Netgame.game_name, NETGAME_NAME_LEN+1);			len += (NETGAME_NAME_LEN+1);
		memcpy(&(buf[len]), Netgame.mission_title, MISSION_NAME_LEN+1);			len += (MISSION_NAME_LEN+1);
		memcpy(&(buf[len]), Netgame.mission_name, 9);				len += 9;
		PUT_INTEL_INT(buf + len, Netgame.levelnum);					len += 4;
		buf[len] = Netgame.gamemode;							len++;
		buf[len] = Netgame.RefusePlayers;						len++;
		buf[len] = Netgame.difficulty;							len++;
		tmpvar = Netgame.game_status;
		if (Endlevel_sequence || Control_center_destroyed)
			tmpvar = NETSTAT_ENDLEVEL;
		if (Netgame.PlayTimeAllowed)
		{
			if ( (f2i((i2f (Netgame.PlayTimeAllowed*5*60))-ThisLevelTime)) < 30 )
			{
				tmpvar = NETSTAT_ENDLEVEL;
			}
		}
		buf[len] = tmpvar;								len++;
		buf[len] = Netgame.numplayers;							len++;
		buf[len] = Netgame.max_numplayers;						len++;
		buf[len] = Netgame.numconnected;						len++;
		buf[len] = Netgame.game_flags;							len++;
		buf[len] = Netgame.team_vector;							len++;
		PUT_INTEL_INT(buf + len, Netgame.AllowedItems);					len += 4;
		PUT_INTEL_SHORT(buf + len, Netgame.Allow_marker_view);				len += 2;
		PUT_INTEL_SHORT(buf + len, Netgame.AlwaysLighting);				len += 2;
		PUT_INTEL_SHORT(buf + len, Netgame.ShowEnemyNames);				len += 2;
		PUT_INTEL_SHORT(buf + len, Netgame.BrightPlayers);				len += 2;
		len += 2; // Spawn invul -- no longer used, but don't break tools
		memcpy(&buf[len], Netgame.team_name, 2*(CALLSIGN_LEN+1));			len += 2*(CALLSIGN_LEN+1);
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			PUT_INTEL_INT(buf + len, Netgame.locations[i]);				len += 4;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			for (j = 0; j < MAX_PLAYERS; j++)
			{
				PUT_INTEL_SHORT(buf + len, Netgame.kills[i][j]);		len += 2;
			}
		}
		PUT_INTEL_SHORT(buf + len, Netgame.segments_checksum);			len += 2;
		PUT_INTEL_SHORT(buf + len, Netgame.team_kills[0]);				len += 2;
		PUT_INTEL_SHORT(buf + len, Netgame.team_kills[1]);				len += 2;
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			PUT_INTEL_SHORT(buf + len, Netgame.killed[i]);				len += 2;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			PUT_INTEL_SHORT(buf + len, Netgame.player_kills[i]);			len += 2;
		}
		PUT_INTEL_INT(buf + len, Netgame.KillGoal);					len += 4;
		PUT_INTEL_INT(buf + len, Netgame.PlayTimeAllowed);				len += 4;
		PUT_INTEL_INT(buf + len, Netgame.level_time);					len += 4;
		PUT_INTEL_INT(buf + len, Netgame.control_invul_time);				len += 4;
		PUT_INTEL_INT(buf + len, Netgame.monitor_vector);				len += 4;
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			PUT_INTEL_INT(buf + len, Netgame.player_score[i]);			len += 4;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			buf[len] = Netgame.player_flags[i];					len++;
		}
		PUT_INTEL_SHORT(buf + len, Netgame.PacketsPerSec);				len += 2;
		buf[len] = Netgame.ShortPackets;						len++;
		buf[len] = Netgame.PacketLossPrevention;					len++;
		buf[len] = Netgame.NoFriendlyFire;						len++;
		buf[len] = Netgame.RetroProtocol;						len++;
		buf[len] = Netgame.RespawnConcs;						len++;
		buf[len] = Netgame.AllowColoredLighting; 				len++; 
		buf[len] = Netgame.FairColors;			 				len++; 		
		buf[len] = Netgame.BlackAndWhitePyros; 				len++; 
		buf[len] = Netgame.SpawnStyle;		                len++;
		buf[len] = Netgame.PrimaryDupFactor;                len++; 
		buf[len] = Netgame.SecondaryDupFactor;                len++; 
		buf[len] = Netgame.SecondaryCapFactor;                len++; 
		buf[len] = Netgame.DarkSmartBlobs;					len++; 
		buf[len] = Netgame.LowVulcan;					len++;
		buf[len] = Netgame.AllowPreferredColors;                len++;
		buf[len] = Netgame.BornWithBurner;						len++; 
		buf[len] = Netgame.GaussAmmoStyle;						len++; 
		buf[len] = Netgame.OriginalD1Weapons;                   len++;
		buf[len] = Netgame.obs_min; len++;
		buf[len] = Netgame.host_is_obs; len++;
		buf[len] = Netgame.HomingUpdateRate; len++;
		buf[len] = 1; len++; // was Netgame.RemoteHitSpark
		buf[len] = Netgame.AllowCustomModelsTextures; len++;
		buf[len] = Netgame.ReducedFlash; len++;
		buf[len] = Netgame.DisableGaussSplash; len++;
		buf[len] = Netgame.team_color[0];						len++;
		buf[len] = Netgame.team_color[1];						len++;
		buf[len] = Netgame.RebalancedWeapons; len++;
		buf[len] = Netgame.NewSpawnAlgorithm; len++;

		if(info_upid == UPID_SYNC) {
			PUT_INTEL_INT(buf + len, player_token); len += 4;
			PUT_INTEL_INT(buf + len, netgame_token); len += 4; 
		}

		if (info_upid == UPID_GAME_INFO) {
			PUT_INTEL_INT(buf + len, netgame_token); len += 4;
			// After everything older versions read, so they ignore it
			memcpy(buf + len, Netgame.mission_sha256, sizeof(Netgame.mission_sha256)); len += sizeof(Netgame.mission_sha256);
		}

		Assert(len <= sizeof(buf));

		if (send_to_observers != 2)
			dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&sender_addr, sizeof(struct _sockaddr));

		if (send_to_observers != 0)
			forward_to_observers(buf, len, 0);
	}
}

static void net_udp_broadcast_game_info(ubyte info_upid)
{
	net_udp_send_game_info(GBcast, info_upid, 0, 0);
#ifdef IPv6
	net_udp_send_game_info(GMcast_v6, info_upid, 0, 0);
#endif
}

/* Send game info to all players in this game. Also send lite_info for people watching the netlist */
void net_udp_send_netgame_update()
{
	int i = 0;
	
	for (i=1; i<N_players; i++ )
	{
		if (Players[i].connected == CONNECT_DISCONNECTED)
			continue;
		net_udp_send_game_info(Netgame.players[i].protocol.udp.addr, UPID_GAME_INFO, 0, 0);
	}
	net_udp_broadcast_game_info(UPID_GAME_INFO_LITE);
}

int net_udp_send_request(void)
{
	// Send a request to join a game 'Netgame'.  Returns 0 if we can join this
	// game, non-zero if there is some problem.
	int i;

	if (Netgame.numplayers < 1)
	 return 1;

	for (i = 0; i < MAX_PLAYERS; i++)
		if (Netgame.players[i].connected)
			break;

	Assert(i < MAX_PLAYERS);

	UDP_Seq.type = UPID_REQUEST;
	UDP_Seq.player.connected = Current_level_num;

	net_udp_send_sequence_packet(UDP_Seq, Netgame.players[0].protocol.udp.addr);

	return i;
}

int net_udp_process_game_info(ubyte *data, int data_len, struct _sockaddr game_addr, int lite_info, ubyte is_sync)
{
	int len = 0, i = 0, j = 0;
	
	if (lite_info)
	{
		UDP_netgame_info_lite recv_game;
		
		memcpy(&recv_game, &game_addr, sizeof(struct _sockaddr));
												len++; // skip UPID byte
		recv_game.program_iver[0] = GET_INTEL_SHORT(&(data[len]));			len += 2;
		recv_game.program_iver[1] = GET_INTEL_SHORT(&(data[len]));			len += 2;
		recv_game.program_iver[2] = GET_INTEL_SHORT(&(data[len]));			len += 2;
		
		recv_game.GameID = GET_INTEL_INT(&(data[len]));					len += 4;
		multi_copy_text(recv_game.game_name, &(data[len]), NETGAME_NAME_LEN);			len += (NETGAME_NAME_LEN+1);
		multi_copy_text(recv_game.mission_title, &(data[len]), MISSION_NAME_LEN);		len += (MISSION_NAME_LEN+1);
		multi_copy_text(recv_game.mission_name, &(data[len]), 8);				len += 9;
		recv_game.levelnum = GET_INTEL_INT(&(data[len]));				len += 4;
		recv_game.gamemode = data[len];							len++;
		recv_game.RefusePlayers = data[len];						len++;
		recv_game.difficulty = data[len];						len++;
		recv_game.game_status = data[len];						len++;
		recv_game.numconnected = data[len];						len++;
		recv_game.max_numplayers = data[len];						len++;
		recv_game.game_flags = data[len];						len++;
	
		num_active_udp_changed = 1;
		
		for (i = 0; i < num_active_udp_games; i++)
			if (!d_stricmp(Active_udp_games[i].game_name, recv_game.game_name) && Active_udp_games[i].GameID == recv_game.GameID)
				break;

		if (i == UDP_MAX_NETGAMES)
		{
			return 0;
		}
		
		memcpy(&Active_udp_games[i], &recv_game, sizeof(UDP_netgame_info_lite));
		
		// See if this is really a Hoard game
		// If so, adjust all the data accordingly
		if (HoardEquipped())
		{
			if (Active_udp_games[i].game_flags & NETGAME_FLAG_HOARD)
			{
				Active_udp_games[i].gamemode=NETGAME_HOARD;
				Active_udp_games[i].game_status=NETSTAT_PLAYING;
				
				if (Active_udp_games[i].game_flags & NETGAME_FLAG_TEAM_HOARD)
					Active_udp_games[i].gamemode=NETGAME_TEAM_HOARD;
				if (Active_udp_games[i].game_flags & NETGAME_FLAG_REALLY_ENDLEVEL)
					Active_udp_games[i].game_status=NETSTAT_ENDLEVEL;
				if (Active_udp_games[i].game_flags & NETGAME_FLAG_REALLY_FORMING)
					Active_udp_games[i].game_status=NETSTAT_STARTING;
			}
		}
		
		if (i == num_active_udp_games)
			num_active_udp_games++;

		if (Active_udp_games[i].numconnected == 0)
		{
			// Delete this game
			for (j = i; j < num_active_udp_games-1; j++)
				memcpy(&Active_udp_games[j], &Active_udp_games[j+1], sizeof(UDP_netgame_info_lite));
			num_active_udp_games--;
		}
	}
	else
	{
		memcpy((struct _sockaddr *)&Netgame.players[0].protocol.udp.addr, (struct _sockaddr *)&game_addr, sizeof(struct _sockaddr));

												len++; // skip UPID byte
		Netgame.protocol.udp.program_iver[0] = GET_INTEL_SHORT(&(data[len]));		len += 2;
		Netgame.protocol.udp.program_iver[1] = GET_INTEL_SHORT(&(data[len]));		len += 2;
		Netgame.protocol.udp.program_iver[2] = GET_INTEL_SHORT(&(data[len]));		len += 2;
		for (i = 0; i < MAX_PLAYERS+4; i++)
		{
			multi_copy_text(Netgame.players[i].callsign, &(data[len]), CALLSIGN_LEN);	len += CALLSIGN_LEN+1;
			Netgame.players[i].connected = data[len];				len++;
			Netgame.players[i].rank = data[len];					len++;
			Netgame.players[i].color = data[len];                   len++; 
			Netgame.players[i].missilecolor = data[len];					len++;
			Netgame.players[i].protocol.udp.isyou = data[len];			len++;
			if(is_sync && Netgame.RetroProtocol) {
				if(i != 0) { // Don't ever overwrite host addr
					//memcpy(&Netgame.players[i].protocol.udp.addr, data + len, sizeof(struct _sockaddr)); 
					struct _sockaddr new_address;
					memcpy(&new_address, data + len,  sizeof(struct _sockaddr) ); 
					update_address_for_player(i, new_address); 

					struct sockaddr_in *addrin = (struct sockaddr_in*) &Netgame.players[i].protocol.udp.addr;
					char *ip = inet_ntoa(addrin->sin_addr); 
					ushort port = SWAPSHORT(addrin->sin_port);
					con_printf(CON_DEBUG, "Received new player num (in game info) %d at ip %s port %d\n", i, ip, port); 	
				}		

				len += sizeof(struct _sockaddr);
			}
		}
		multi_copy_text(Netgame.game_name, &(data[len]), NETGAME_NAME_LEN);			len += (NETGAME_NAME_LEN+1);
		multi_copy_text(Netgame.mission_title, &(data[len]), MISSION_NAME_LEN);		len += (MISSION_NAME_LEN+1);
		multi_copy_text(Netgame.mission_name, &(data[len]), 8);					len += 9;

		Netgame.levelnum = GET_INTEL_INT(&(data[len]));					len += 4;
		Netgame.gamemode = data[len];							len++;
		Netgame.RefusePlayers = data[len];						len++;
		Netgame.difficulty = data[len];							len++;
		Netgame.game_status = data[len];						len++;
		Netgame.numplayers = data[len];							len++;
		Netgame.max_numplayers = data[len];						len++;
		Netgame.numconnected = data[len];						len++;
		Netgame.game_flags = data[len];							len++;
		Netgame.team_vector = data[len];						len++;
		Netgame.AllowedItems = GET_INTEL_INT(&(data[len]));				len += 4;
		Netgame.Allow_marker_view = GET_INTEL_SHORT(&(data[len]));			len += 2;
		Netgame.AlwaysLighting = GET_INTEL_SHORT(&(data[len]));				len += 2;
		Netgame.ShowEnemyNames = GET_INTEL_SHORT(&(data[len]));				len += 2;
		Netgame.BrightPlayers = GET_INTEL_SHORT(&(data[len]));				len += 2;
		len += 2; // Spawn invul -- no longer used, but don't break tools
		for (i = 0; i < 2; i++)
		{
			multi_copy_text(Netgame.team_name[i], &(data[len]), CALLSIGN_LEN);	len += CALLSIGN_LEN+1;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			Netgame.locations[i] = GET_INTEL_INT(&(data[len]));			len += 4;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			for (j = 0; j < MAX_PLAYERS; j++)
			{
				Netgame.kills[i][j] = GET_INTEL_SHORT(&(data[len]));		len += 2;
			}
		}
		Netgame.segments_checksum = GET_INTEL_SHORT(&(data[len]));			len += 2;
		Netgame.team_kills[0] = GET_INTEL_SHORT(&(data[len]));				len += 2;	
		Netgame.team_kills[1] = GET_INTEL_SHORT(&(data[len]));				len += 2;
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			Netgame.killed[i] = GET_INTEL_SHORT(&(data[len]));			len += 2;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			Netgame.player_kills[i] = GET_INTEL_SHORT(&(data[len]));		len += 2;
		}
		Netgame.KillGoal = GET_INTEL_INT(&(data[len]));					len += 4;
		Netgame.PlayTimeAllowed = GET_INTEL_INT(&(data[len]));				len += 4;
		Netgame.level_time = GET_INTEL_INT(&(data[len]));				len += 4;
		Netgame.control_invul_time = GET_INTEL_INT(&(data[len]));			len += 4;
		Netgame.monitor_vector = GET_INTEL_INT(&(data[len]));				len += 4;
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			Netgame.player_score[i] = GET_INTEL_INT(&(data[len]));			len += 4;
		}
		for (i = 0; i < MAX_PLAYERS; i++)
		{
			Netgame.player_flags[i] = data[len];					len++;
		}
		Netgame.PacketsPerSec = GET_INTEL_SHORT(&(data[len]));				len += 2;
		Netgame.ShortPackets = data[len];						len++;
		Netgame.PacketLossPrevention = data[len];					len++;
		Netgame.NoFriendlyFire = data[len];						len++;

		Netgame.RetroProtocol = data[len];						len++; 
		Netgame.RespawnConcs  = data[len];						len++; 
		Netgame.AllowColoredLighting = data[len];				len++; 
		Netgame.FairColors = data[len];							len++; 
		Netgame.BlackAndWhitePyros = data[len];				len++; 
		Netgame.SpawnStyle = data[len];				len++; 
		Netgame.PrimaryDupFactor = data[len];                len++; 
		Netgame.SecondaryDupFactor = data[len];                len++; 
		Netgame.SecondaryCapFactor = data[len];                len++; 
		Netgame.DarkSmartBlobs = data[len];                len++; 
		Netgame.LowVulcan = data[len];                len++; 
		Netgame.AllowPreferredColors = data[len];                len++; 
		Netgame.BornWithBurner = data[len];                len++; 		
		Netgame.GaussAmmoStyle = data[len];                len++;
		Netgame.OriginalD1Weapons = data[len];             len++;
		Netgame.obs_min = data[len]; len++;
		Netgame.host_is_obs = data[len]; len++;
		Netgame.HomingUpdateRate = data[len]; len++;
		len++; // was Netgame.RemoteHitSpark
		Netgame.AllowCustomModelsTextures = data[len]; len++;
		Netgame.ReducedFlash = data[len]; len++;
		Netgame.DisableGaussSplash = data[len]; len++;
		Netgame.team_color[0] = data[len];						len++;
		Netgame.team_color[1] = data[len];						len++;
		Netgame.RebalancedWeapons = data[len]; len++;
		Netgame.NewSpawnAlgorithm = data[len]; len++;

		multi_check_netgame(&Netgame);

		if (Netgame.host_is_obs) {
			multi_make_player_ghost(0);
		}

		if(is_sync && ! multi_i_am_master()) {
			uint my_token = GET_INTEL_INT(data + len);  len += 4;
			if(my_token == my_player_token || is_observer()) {
				netgame_token = GET_INTEL_INT(data + len); len += 4;
				con_printf(CON_DEBUG, "Set token %d in net_udp_process_game_info\n", netgame_token);
			} else {
				char err_mess[200];
				snprintf(err_mess, 200, "player token incorrect; received %u, expected %u",  my_token, my_player_token);
				drop_rx_packet(data, err_mess); 
				return 0; 
			}
		}

		if (data[0] == UPID_GAME_INFO) {
			netgame_token = my_player_token = GET_INTEL_INT(data + len); len += 4;
			con_printf(CON_DEBUG, "Set token %d for UPID_GAME_INFO in net_udp_process_game_info\n", netgame_token);
			// The mission's HOG checksum; older hosts don't send it
			if (data_len >= len + (int)sizeof(Netgame.mission_sha256)) {
				memcpy(Netgame.mission_sha256, data + len, sizeof(Netgame.mission_sha256)); len += sizeof(Netgame.mission_sha256);
			} else
				memset(Netgame.mission_sha256, 0, sizeof(Netgame.mission_sha256));
		}

		if (len > data_len) {
			char err_mess[200];
			snprintf(err_mess, sizeof(err_mess), "game info size incorrect; received %d, expected %d",  data_len, len);
			drop_rx_packet(data, err_mess);
			return 0;
		}

		Netgame.protocol.udp.valid = 1; // This game is valid! YAY!
	}

	return 1; 
}

void net_udp_process_dump(ubyte *data, int len, struct _sockaddr sender_addr)
{
	// Our request for join was denied.  Tell the user why.
	if (memcmp((struct _sockaddr *)&sender_addr,(struct _sockaddr *)&Netgame.players[0].protocol.udp.addr,sizeof(struct _sockaddr)))
		return;

	switch (data[5])
	{
		case DUMP_PKTTIMEOUT:
		case DUMP_KICKED:
			if (Network_status==NETSTAT_PLAYING)
				multi_leave_game();
			if (Game_wind)
				window_set_visible(Game_wind, 0);
			if (data[5] == DUMP_PKTTIMEOUT)
				nm_messagebox(NULL, 1, TXT_OK, "You were removed from the game.\nYou failed receiving important\npackets. Sorry.");
			if (data[5] == DUMP_KICKED)
				nm_messagebox(NULL, 1, TXT_OK, "You were kicked by Host!");
			if (Game_wind)
				window_set_visible(Game_wind, 1);
			multi_quit_game = 1;
			game_leave_menus();
			multi_reset_stuff();
			break;
		default:
			if (data[5] > DUMP_LEVEL) // invalid dump... heh
				break;
			Network_status = NETSTAT_MENU; // stop us from sending before message
			nm_messagebox(NULL, 1, TXT_OK, NET_DUMP_STRINGS(data[5]));
			Network_status = NETSTAT_MENU;
			multi_reset_stuff();
			break;
	}
}

void net_udp_process_request(UDP_sequence_packet *their)
{
	if(their->player.observer) { return; }

	// Player is ready to receieve a sync packet
	int i;

	for (i = 0; i < N_players; i++)
		if ( is_player_ip(their->player.protocol.udp.addr, i) && 
			(!d_stricmp(their->player.callsign, Netgame.players[i].callsign)))
		{
			Players[i].connected = CONNECT_PLAYING;
			Netgame.players[i].LastPacketTime = timer_query();

			break;
		}
}

void net_udp_process_packet(ubyte *data, struct _sockaddr sender_addr, int length, int is_proxy )
{
	UDP_sequence_packet their;
	memset(&their, 0, sizeof(UDP_sequence_packet));

	if(! pass_security_check(data, sender_addr, length, is_proxy)) {
		con_printf(CON_URGENT, "Dropped pid %s: failed security checks.\n", msg_name(data[0])); 
		return;
	}

	if (multi_i_am_master() && !is_any_player_ip(sender_addr) && is_observer_ip(sender_addr)) {
		switch (data[0]) {
			case UPID_P2P_PING:
			case UPID_REQUEST:
			case UPID_MDATA_ACK:
			case UPID_MDATA_PNEEDACK:
			case UPID_OBSDATA:
			case UPID_OBSQUIT:
			case UPID_MSWITCH_STATUS:
				break;
			default:
				con_printf(CON_URGENT, "Dropped pid %s: observer sent disallowed packet.\n", msg_name(data[0]));
				return;
		}
	}

	if (multi_i_am_master()) {
		switch (data[0])
		{
			case UPID_PDATA:
			case UPID_MDATA_PNORM:
				forward_to_observers(data, length, 0);
				break;

			case UPID_OBSDATA:
				forward_to_observers_nodelay(data, length, 0);
				break;

			case UPID_OBSQUIT:
				net_udp_process_obs_quit(data, length, sender_addr);
				break;

			case UPID_MDATA_PNEEDACK:
				forward_to_observers(data, length, 1);
				break;

			default:
				break;
		}
	}

	int result;

	switch (data[0])
	{
		case UPID_VERSION_DENY:
			net_udp_process_version_deny(data, sender_addr);
			break;

		case UPID_GAME_INFO_REQ:
			result = net_udp_check_game_info_request(data, 0);
			if (result == -1)
				net_udp_send_version_deny(sender_addr);
			else if (result == 1)
				net_udp_send_game_info(sender_addr, UPID_GAME_INFO, 0, 0);
			break;
		
		case UPID_GAME_INFO:
			net_udp_process_game_info(data, length, sender_addr, 0, 0);
			break;

		case UPID_GAME_INFO_LITE_REQ:
			if (net_udp_check_game_info_request(data, 1) == 1)
				net_udp_send_game_info(sender_addr, UPID_GAME_INFO_LITE, 0, 0);
			break;

		case UPID_GAME_INFO_LITE:
			net_udp_process_game_info(data, length, sender_addr, 1, 0);
			break;

		case UPID_DUMP:
			net_udp_process_dump(data, length, sender_addr);
			break;

		case UPID_ADDPLAYER:
			net_udp_receive_sequence_packet(data, &their, sender_addr);
			net_udp_new_player(&their);
			break;

		case UPID_REQUEST:
			net_udp_receive_sequence_packet(data, &their, sender_addr);
			if (Network_status == NETSTAT_STARTING) 
			{
				// Someone wants to join our game!
				net_udp_add_player(&their);
			}
			else if (Network_status == NETSTAT_WAITING)
			{
				// Someone is ready to recieve a sync packet
				net_udp_process_request(&their);
			}
			else if (Network_status == NETSTAT_PLAYING)
			{
				// Someone wants to join a game in progress!
				if (Netgame.RefusePlayers)
					net_udp_do_refuse_stuff (&their);
				else
					net_udp_welcome_player(&their);
			}
			break;

		case UPID_QUIT_JOINING:
			net_udp_receive_sequence_packet(data, &their, sender_addr);
			if (Network_status == NETSTAT_STARTING)
				net_udp_remove_player( &their );
			else if ((Network_status == NETSTAT_PLAYING) && (Network_send_objects))
				net_udp_stop_resync( &their );
			break;

		case UPID_SYNC:
			net_udp_read_sync_packet(data, length, sender_addr);
			break;

		case UPID_OBJECT_DATA:
			net_udp_read_object_packet(data, length);
			break;

		case UPID_PING:
			net_udp_process_ping(data, length, sender_addr);
			break;

		case UPID_PONG:
			net_udp_process_pong(data, length, sender_addr);
			break;

		case UPID_ENDLEVEL_H:
			net_udp_read_endlevel_packet( data, length, sender_addr );
			break;

		case UPID_ENDLEVEL_C:
			net_udp_read_endlevel_packet( data, length, sender_addr );
			break;

		case UPID_PDATA:
			net_udp_process_pdata( data, length, sender_addr );
			break;

		case UPID_MDATA_PNORM:
			net_udp_process_mdata( data, length, sender_addr, 0 );
			break;

		case UPID_OBSDATA:
			net_udp_process_obs_data(data, length, sender_addr);
			break;

		case UPID_MDATA_PNEEDACK:
			net_udp_process_mdata( data, length, sender_addr, 1 );
			break;

		case UPID_MDATA_ACK:
			net_udp_noloss_got_ack(data, length, sender_addr);
			break;

#ifdef USE_TRACKER
		case UPID_TRACKER_VERIFY:
			iTrackerVerified = 1;
			break;

		case UPID_TRACKER_INCGAME:
			udp_tracker_process_game( data, length );
			break;
#endif
		case UPID_P2P_PING:
			net_udp_process_p2p_ping( data, sender_addr, length, is_proxy );
			break;

		case UPID_P2P_PONG:
			net_udp_process_p2p_pong( data, sender_addr, length, is_proxy );
			break;			

		case UPID_PROXY:
			net_udp_process_proxy( data, sender_addr, length);
			break;

		case UPID_REATTEMPT_DIRECT:
			net_udp_process_p2p_reattempt_direct( data, sender_addr, length);
			break;

		case UPID_MSWITCH_QUERY:
			{
				char mission[9];
				memcpy(mission, data + 5, 8);
				mission[8] = 0;
				mswitch_got_query(mission, data + 14);
			}
			break;

		case UPID_MSWITCH_STATUS:
			net_udp_mswitch_process_status(data, sender_addr);
			break;

		default:
			con_printf(CON_DEBUG, "unknown packet type received - type %i\n", data[0]);
			break;
	}
}

// Packet for end of level syncing
void net_udp_read_endlevel_packet( ubyte *data, int data_len, struct _sockaddr sender_addr )
{
	int len = 0, i = 0, j = 0;
	ubyte tmpvar = 0;
	
	if (multi_i_am_master())
	{
		ubyte pnum = data[5];
		if(pnum < 1 || pnum >= MAX_PLAYERS || pnum == multi_who_is_master()) {
			drop_rx_packet(data, "invalid player number"); 
			return; 
		}

		if (! is_player_ip(sender_addr, pnum)) {
			drop_rx_packet(data, "received from incorrect player ip"); 			
			return;
		}

		len += 6;

		if ((int)data[len] == CONNECT_DISCONNECTED)
			multi_disconnect_player(pnum);

		if (Current_obs_player == pnum) {
			reset_obs();
		}

		Players[pnum].connected = data[len];					len++;
		tmpvar = data[len];							len++;
		if ((Network_status != NETSTAT_PLAYING) && (Players[pnum].connected == CONNECT_PLAYING) && (tmpvar < Countdown_seconds_left))
			Countdown_seconds_left = tmpvar;
		Players[pnum].net_kills_total = GET_INTEL_SHORT(&(data[len]));		len += 2;
		Players[pnum].net_killed_total = GET_INTEL_SHORT(&(data[len]));		len += 2;

		for (i = 0; i < MAX_PLAYERS; i++)
		{
			kill_matrix[pnum][i] = GET_INTEL_SHORT(&(data[len]));		len += 2;
		}
		if (Players[pnum].connected)
			Netgame.players[pnum].LastPacketTime = timer_query();
	}
	else
	{
		if (memcmp((struct _sockaddr *)&Netgame.players[0].protocol.udp.addr, (struct _sockaddr *)&sender_addr, sizeof(struct _sockaddr)))
			return;

		len++;
		len += 4; 

		tmpvar = data[len];							len++;
		if (is_observer() || (Network_status != NETSTAT_PLAYING) && (tmpvar < Countdown_seconds_left))
			Countdown_seconds_left = tmpvar;

		for (i = 0; i < MAX_PLAYERS; i++)
		{
			if (i == Player_num)
			{
				len += 5;
				continue;
			}

			if ((int)data[len] == CONNECT_DISCONNECTED)
				multi_disconnect_player(i);

			Players[i].connected = data[len];				len++;
			Players[i].net_kills_total = GET_INTEL_SHORT(&(data[len]));	len += 2;
			Players[i].net_killed_total = GET_INTEL_SHORT(&(data[len]));	len += 2;

			if (Players[i].connected)
				Netgame.players[i].LastPacketTime = timer_query();
		}

		for (i = 0; i < MAX_PLAYERS; i++)
		{
			for (j = 0; j < MAX_PLAYERS; j++)
			{
				if (i != Player_num)
				{
					kill_matrix[i][j] = GET_INTEL_SHORT(&(data[len]));
				}
											len += 2;
			}
		}
	}
}

/*
 * Polling loop waiting for sync packet to start game after having sent request
 */
int net_udp_sync_poll( newmenu *menu, d_event *event, void *userdata )
{
	static fix64 t1 = 0;
	int rval = 0;

	if (event->type != EVENT_WINDOW_DRAW)
		return 0;
	
	menu = menu;
	userdata = userdata;
	
	net_udp_listen();

	// Leave if Host disconnects
	if (Netgame.players[0].connected == CONNECT_DISCONNECTED)
		rval = -2;

	if (Network_status != NETSTAT_WAITING)	// Status changed to playing, exit the menu
		rval = -2;

	if (Network_status != NETSTAT_MENU && !Network_rejoined && (timer_query() > t1+F1_0*2))
	{
		int i;

		// Poll time expired, re-send request
		
		t1 = timer_query();

		i = net_udp_send_request();
		if (i < 0)
			rval = -2;
	}
	
	return rval;
}

int net_udp_start_poll( newmenu *menu, d_event *event, void *userdata )
{
	newmenu_item *menus = newmenu_get_items(menu);
	int nitems = newmenu_get_nitems(menu);
	int i,n,nm;

	if (event->type != EVENT_WINDOW_DRAW)
		return 0;
	
	userdata = userdata;
	
	Assert(Network_status == NETSTAT_STARTING);

	for (i=1; i<nitems; i++ ) {
		if ( (i>= N_players) && (menus[i].value) ) {
			menus[i].value = 0;
		}
	}

	nm = 0;
	for (i=0; i<nitems; i++ ) {
		if ( menus[i].value ) {
			nm++;
			if ( nm > N_players ) {
				menus[i].value = 0;
			}
		}
	}

	if ( nm > Netgame.max_numplayers ) {
		nm_messagebox( TXT_ERROR, 1, TXT_OK, "%s %d %s", TXT_SORRY_ONLY, Netgame.max_numplayers, TXT_NETPLAYERS_IN );
		// Turn off the last player highlighted
		for (i = N_players; i > 0; i--)
			if (menus[i].value == 1) 
			{
				menus[i].value = 0;
				break;
			}
	}

//       if (nitems > MAX_PLAYERS ) return; 
	
	n = Netgame.numplayers;
	net_udp_listen();

	if (n < Netgame.numplayers )
	{
		digi_play_sample (SOUND_HUD_MESSAGE,F1_0);

		if (PlayerCfg.NoRankings)
	      sprintf( menus[N_players-1].text, "%d. %-20s", N_players,Netgame.players[N_players-1].callsign );
		else
	      sprintf( menus[N_players-1].text, "%d. %s%-20s", N_players, RankStrings[Netgame.players[N_players-1].rank],Netgame.players[N_players-1].callsign );

		if (N_players <= Netgame.max_numplayers)
		{
			menus[N_players-1].value = 1;
		}
	} 
	else if ( n > Netgame.numplayers )
	{
		// One got removed...

      digi_play_sample (SOUND_HUD_KILL,F1_0);
  
		for (i=0; i<N_players; i++ )
		{
	 
	 if (PlayerCfg.NoRankings)	
		 sprintf( menus[i].text, "%d. %-20s", i+1, Netgame.players[i].callsign );
	 else
		 sprintf( menus[i].text, "%d. %s%-20s", i+1, RankStrings[Netgame.players[i].rank],Netgame.players[i].callsign );
			if (i < Netgame.max_numplayers)
				menus[i].value = 1;
			else
				menus[i].value = 0;
		}
		for (i=N_players; i<n; i++ )
		{
			sprintf( menus[i].text, "%d. ", i+1 );          // Clear out the deleted entries...
			menus[i].value = 0;
		}
   }

	return 0;
}

static int opt_cinvul, opt_show_on_map;
static int opt_setpower,opt_playtime,opt_killgoal,opt_port,opt_marker_view,opt_light;
static int opt_difficulty,opt_packets,opt_shortpack,opt_bright, opt_show_names, opt_ffire, opt_retroproto, opt_respawnconcs, opt_allowcolor, opt_faircolors, opt_blackwhite;
static int opt_primary_dup, opt_secondary_dup, opt_secondary_cap; 
static int opt_spawn_no_invul, opt_spawn_short_invul, opt_spawn_long_invul, opt_spawn_preview; 
static int opt_spawn_algorithm;
static int opt_burner_spawn; 
static int opt_allowprefcolor, opt_ow, opt_rw;
//static int opt_dark_smarts;
static int opt_low_vulcan;
static int opt_gauss_duplicating, opt_gauss_depleting, opt_gauss_steady_recharge, opt_gauss_steady_respawn; 
static int opt_homing_update_rate;
static int opt_allow_custom_models_textures;
static int opt_reduced_flash;
static int opt_disable_gauss_splash;

#ifdef USE_TRACKER
static int opt_tracker;
#endif

// The settings the options screens below edit (advanced options, objects allowed, teams): the game's own when it's
// set up, or a copy for a mission switch mid-game, put in place at the switch (net_udp_mswitch_options). Mid-game
// they leave out what can't change during a game: the port, the tracker and the protocol.
static netgame_info *opts_ng = &Netgame;
static int opts_midgame;

void net_udp_set_power (void)
{
	newmenu_item m[MULTI_ALLOW_POWERUP_MAX];
	int i;

	for (i = 0; i < MULTI_ALLOW_POWERUP_MAX; i++)
	{
		m[i].type = NM_TYPE_CHECK; m[i].text = multi_allow_powerup_text[i]; m[i].value = (opts_ng->AllowedItems >> i) & 1;
	}

	newmenu_do1( NULL, "Objects to allow", MULTI_ALLOW_POWERUP_MAX, m, NULL, NULL, 0 );

	opts_ng->AllowedItems &= ~NETFLAG_DOPOWERUP;
	for (i = 0; i < MULTI_ALLOW_POWERUP_MAX; i++)
		if (m[i].value)
			opts_ng->AllowedItems |= (1 << i);
}

int net_udp_more_options_handler( newmenu *menu, d_event *event, void *userdata );

void net_udp_more_game_options ()
{
	int opt=0,i;
	char PlayText[80],KillText[80],srinvul[50],packstring[5];
	char PrimDupText[80],SecDupText[80],SecCapText[80]; 
	char HomingUpdateRateText[80];
	
#ifdef USE_TRACKER
	newmenu_item m[50];
#else
	newmenu_item m[49];
#endif

	snprintf(packstring,sizeof(char)*4,"%d",opts_ng->PacketsPerSec);
	
	opt_difficulty = opt;
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->difficulty; m[opt].text=TXT_DIFFICULTY; m[opt].min_value=0; m[opt].max_value=(NDL-1); opt++;

	opt_cinvul = opt;
	sprintf( srinvul, "%s: %d %s", TXT_REACTOR_LIFE, opts_ng->control_invul_time/F1_0/60, TXT_MINUTES_ABBREV );
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->control_invul_time/5/F1_0/60; m[opt].text= srinvul; m[opt].min_value=0; m[opt].max_value=10; opt++;

	opt_playtime=opt;
	sprintf( PlayText, "Max time: %d %s", opts_ng->PlayTimeAllowed*5, TXT_MINUTES_ABBREV );
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->PlayTimeAllowed; m[opt].text= PlayText; m[opt].min_value=0; m[opt].max_value=10; opt++;

	opt_killgoal=opt;
	sprintf( KillText, "Kill Goal: %d kills", opts_ng->KillGoal*10);
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->KillGoal; m[opt].text= KillText; m[opt].min_value=0; m[opt].max_value=10; opt++;

	opt_primary_dup=opt;
	char xp[5];
	sprintf(xp, "x%d", opts_ng->PrimaryDupFactor); 
	sprintf( PrimDupText, "Extra Primaries: %s", opts_ng->PrimaryDupFactor < 2 ? "None" : xp);
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->PrimaryDupFactor - 1; m[opt].text= PrimDupText; m[opt].min_value=0; m[opt].max_value=3; opt++;

	opt_secondary_dup=opt;
	sprintf(xp, "x%d", opts_ng->SecondaryDupFactor); 
	sprintf( SecDupText, "Extra Secondaries: %s", opts_ng->SecondaryDupFactor < 2 ? "None" : xp);
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->SecondaryDupFactor - 1; m[opt].text= SecDupText; m[opt].min_value=0; m[opt].max_value=3; opt++;

	opt_secondary_cap=opt;
	sprintf( SecCapText, "Cap Secondaries: %s", opts_ng->SecondaryCapFactor == 0 ? "Uncapped" : (opts_ng->SecondaryCapFactor == 1 ? "Max Six" : "Max Two"));
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=opts_ng->SecondaryCapFactor; m[opt].text= SecCapText; m[opt].min_value=0; m[opt].max_value=2; opt++;

	opt_setpower = opt;
	m[opt].type = NM_TYPE_MENU;  m[opt].text = "Set Objects allowed..."; opt++;

	m[opt].type = NM_TYPE_TEXT; m[opt].text = ""; opt++;


	m[opt].type = NM_TYPE_TEXT; m[opt].text = "Spawn Style"; opt++;
	opt_spawn_no_invul = opt; 
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "No Invuln"; m[opt].value = opts_ng->SpawnStyle == SPAWN_STYLE_NO_INVUL; m[opt].group = 0; opt++;
	opt_spawn_short_invul = opt;
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Half Second Invuln"; m[opt].value = opts_ng->SpawnStyle == SPAWN_STYLE_SHORT_INVUL; m[opt].group = 0; opt++;
	opt_spawn_long_invul = opt;
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Two Second Invuln"; m[opt].value = opts_ng->SpawnStyle == SPAWN_STYLE_LONG_INVUL; m[opt].group = 0; opt++;
	opt_spawn_preview = opt; 
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Preview"; m[opt].value = opts_ng->SpawnStyle == SPAWN_STYLE_PREVIEW; m[opt].group = 0; opt++;
	opt_spawn_algorithm = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Use New Spawn Location Algorithm"; m[opt].value = opts_ng->NewSpawnAlgorithm; opt++;
		
	m[opt].type = NM_TYPE_TEXT; m[opt].text = ""; opt++;

	m[opt].type = NM_TYPE_TEXT; m[opt].text = "Gauss Ammo Style"; opt++;
	opt_gauss_duplicating = opt; 
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Original (Duplicating)"; m[opt].value = opts_ng->GaussAmmoStyle == GAUSS_STYLE_DUPLICATING; m[opt].group = 1; opt++;
	opt_gauss_depleting = opt;
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Depleting (D1)"; m[opt].value = opts_ng->GaussAmmoStyle == GAUSS_STYLE_DEPLETING; m[opt].group = 1; opt++;
	opt_gauss_steady_recharge = opt;
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Dropping Picked Up"; m[opt].value = opts_ng->GaussAmmoStyle == GAUSS_STYLE_STEADY_RECHARGING; m[opt].group = 1; opt++;
	opt_gauss_steady_respawn = opt;
	m[opt].type = NM_TYPE_RADIO; m[opt].text = "Respawning"; m[opt].value = opts_ng->GaussAmmoStyle == GAUSS_STYLE_STEADY_RESPAWNING; m[opt].group = 1; opt++;

	m[opt].type = NM_TYPE_TEXT; m[opt].text = ""; opt++;

	opt_low_vulcan = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Low Vulcan Ammo"; m[opt].value = opts_ng->LowVulcan; opt++;	

	opt_ow = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Original D1 Weapons"; m[opt].value = opts_ng->OriginalD1Weapons; opt++;

	opt_rw = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Rebalanced Weapons (beta)"; m[opt].value = opts_ng->RebalancedWeapons; opt++;


	m[opt].type = NM_TYPE_TEXT; m[opt].text = ""; opt++;

	opt_burner_spawn = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Spawn With Burner"; m[opt].value=opts_ng->BornWithBurner; opt++;	

	opt_respawnconcs = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Respawn Concussions"; m[opt].value = opts_ng->RespawnConcs; opt++;	

	opt_faircolors = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "All Players Blue"; m[opt].value = opts_ng->FairColors; opt++;		

	opt_allowcolor = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Allow Colored Dynamic Lighting"; m[opt].value = opts_ng->AllowColoredLighting; opt++;	

	opt_allowprefcolor = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Allow Players To Choose Their Colors"; m[opt].value = opts_ng->AllowPreferredColors; opt++;	



	//opt_dark_smarts = opt;
	//m[opt].type = NM_TYPE_CHECK; m[opt].text = "Dark Smart Blobs"; m[opt].value = Netgame.DarkSmartBlobs; opt++;	

	opt_marker_view = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Allow Marker camera views"; m[opt].value=opts_ng->Allow_marker_view; opt++;

	opt_light = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Indestructible lights"; m[opt].value=opts_ng->AlwaysLighting; opt++;

	m[opt].type = NM_TYPE_TEXT; m[opt].text = ""; opt++;

	m[opt].type = NM_TYPE_TEXT; m[opt].text = "Packets per second (10 - 30)"; opt++;
	opt_packets=opt;
	m[opt].type = NM_TYPE_INPUT; m[opt].text=packstring; m[opt].text_len=2; opt++;

	opt_port = opt_retroproto = -1;
#ifdef USE_TRACKER
	opt_tracker = -1;
#endif
	if (!opts_midgame) // the network itself can't change mid-game
	{
		m[opt].type = NM_TYPE_TEXT; m[opt].text = "Network port"; opt++;
		opt_port = opt;
		m[opt].type = NM_TYPE_INPUT; m[opt].text = UDP_MyPort; m[opt].text_len=5; opt++;

#ifdef USE_TRACKER
		opt_tracker = opt;
		m[opt].type = NM_TYPE_CHECK; m[opt].text = "Track this game"; m[opt].value = opts_ng->Tracker; opt++;
#endif


		opt_retroproto = opt;
		m[opt].type = NM_TYPE_CHECK; m[opt].text = "Retro Protocol (p2p, etc.)"; m[opt].value = opts_ng->RetroProtocol; opt++;
	}


	m[opt].type = NM_TYPE_TEXT; m[opt].text = ""; opt++;	


	opt_show_on_map=opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = TXT_SHOW_ON_MAP; m[opt].value=(opts_ng->game_flags & NETGAME_FLAG_SHOW_MAP); opt_show_on_map=opt; opt++;

	opt_bright = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Bright player ships"; m[opt].value=opts_ng->BrightPlayers; opt++;

	opt_show_names=opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Show enemy names on HUD"; m[opt].value=opts_ng->ShowEnemyNames; opt++;

	opt_ffire=opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "No friendly fire (Team, Coop)"; m[opt].value=opts_ng->NoFriendlyFire; opt++;


	//opt_shortpack=opt;
	//m[opt].type = NM_TYPE_CHECK; m[opt].text = "Short Packets (saves traffic)"; m[opt].value = Netgame.ShortPackets; opt++;

	opt_blackwhite = opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Alternate Colors (Ships 6 and 7)"; m[opt].value = opts_ng->BlackAndWhitePyros; opt++;	

	opt_homing_update_rate=opt;
	sprintf( HomingUpdateRateText, "Homing Update Rate: %d", opts_ng->HomingUpdateRate);
	m[opt].type = NM_TYPE_SLIDER; m[opt].value=max(0, opts_ng->HomingUpdateRate - 20); m[opt].text= HomingUpdateRateText; m[opt].min_value=0; m[opt].max_value=10; opt++;

	opt_allow_custom_models_textures=opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Allow custom models and textures"; m[opt].value = opts_ng->AllowCustomModelsTextures; opt++;

	opt_reduced_flash=opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Reduced flash effects"; m[opt].value = opts_ng->ReducedFlash; opt++;

	opt_disable_gauss_splash=opt;
	m[opt].type = NM_TYPE_CHECK; m[opt].text = "Disable Gauss Splash"; m[opt].value = opts_ng->DisableGaussSplash; opt++;

	Assert(opt <= SDL_arraysize(m));

menu:
	i = newmenu_do1( NULL, "Advanced netgame options", opt, m, net_udp_more_options_handler, NULL, 0 );

	opts_ng->control_invul_time = m[opt_cinvul].value*5*F1_0*60;

	if (i==opt_setpower)
	{
		net_udp_set_power ();
		goto menu;
	}

	opts_ng->PacketsPerSec=atoi(packstring);
	
	if (opts_ng->PacketsPerSec>30)
	{
		opts_ng->PacketsPerSec=30;
		nm_messagebox(TXT_ERROR, 1, TXT_OK, "Packet value out of range\nSetting value to 30");
	}

	if (opts_ng->PacketsPerSec<10)
	{
		nm_messagebox(TXT_ERROR, 1, TXT_OK, "Packet value out of range\nSetting value to 10");
		opts_ng->PacketsPerSec=10;
	}
	opts_ng->ShortPackets=m[opt_shortpack].value;

	if ((atoi(UDP_MyPort)) < 0 ||(atoi(UDP_MyPort)) > 65535)
	{
		snprintf (UDP_MyPort, sizeof(UDP_MyPort), "%d", UDP_PORT_DEFAULT);
		nm_messagebox(TXT_ERROR, 1, TXT_OK, "Illegal port");
	}

	opts_ng->BornWithBurner = m[opt_burner_spawn].value;
	opts_ng->BrightPlayers=m[opt_bright].value;
	opts_ng->ShowEnemyNames=m[opt_show_names].value;
	opts_ng->Allow_marker_view=m[opt_marker_view].value;   
	opts_ng->AlwaysLighting=m[opt_light].value;     
	opts_ng->difficulty = m[opt_difficulty].value;
	if (!opts_midgame)
		Difficulty_level = opts_ng->difficulty;
	if (m[opt_show_on_map].value)
		opts_ng->game_flags |= NETGAME_FLAG_SHOW_MAP;
	else
		opts_ng->game_flags &= ~NETGAME_FLAG_SHOW_MAP;
	opts_ng->NoFriendlyFire = m[opt_ffire].value;
	
#ifdef USE_TRACKER
	if (opt_tracker >= 0)
		opts_ng->Tracker = m[opt_tracker].value;
#endif

	if (opt_retroproto >= 0)
		opts_ng->RetroProtocol = m[opt_retroproto].value;
	opts_ng->RespawnConcs  = m[opt_respawnconcs].value;
	opts_ng->AllowColoredLighting  = m[opt_allowcolor].value;
	opts_ng->FairColors  = m[opt_faircolors].value;
	opts_ng->BlackAndWhitePyros  = m[opt_blackwhite].value;	
	//Netgame.DarkSmartBlobs = m[opt_dark_smarts].value;
	opts_ng->LowVulcan = m[opt_low_vulcan].value;
	opts_ng->AllowPreferredColors = m[opt_allowprefcolor].value;
	opts_ng->OriginalD1Weapons = m[opt_ow].value;
	opts_ng->HomingUpdateRate = m[opt_homing_update_rate].value + 20;
	opts_ng->AllowCustomModelsTextures = m[opt_allow_custom_models_textures].value;
	opts_ng->ReducedFlash = m[opt_reduced_flash].value;
	opts_ng->DisableGaussSplash = m[opt_disable_gauss_splash].value;
	opts_ng->RebalancedWeapons = m[opt_rw].value;
	opts_ng->NewSpawnAlgorithm = m[opt_spawn_algorithm].value;
}

int net_udp_more_options_handler( newmenu *menu, d_event *event, void *userdata )
{
	newmenu_item *menus = newmenu_get_items(menu);
	int citem = newmenu_get_citem(menu);
	
	switch (event->type)
	{
		case EVENT_NEWMENU_CHANGED:
			if (citem == opt_cinvul)
				sprintf( menus[opt_cinvul].text, "%s: %d %s", TXT_REACTOR_LIFE, menus[opt_cinvul].value*5, TXT_MINUTES_ABBREV );
			else if (citem == opt_playtime)
			{
				if (opts_midgame ? opts_ng->gamemode == NETGAME_COOPERATIVE : (Game_mode & GM_MULTI_COOP))
				{
					nm_messagebox ("Sorry",1,TXT_OK,"You can't change those for coop!");
					menus[opt_playtime].value=0;
					return 0;
				}
				
				opts_ng->PlayTimeAllowed=menus[opt_playtime].value;
				sprintf( menus[opt_playtime].text, "Max Time: %d %s", opts_ng->PlayTimeAllowed*5, TXT_MINUTES_ABBREV );
			}
			else if (citem == opt_killgoal)
			{
				if (opts_midgame ? opts_ng->gamemode == NETGAME_COOPERATIVE : (Game_mode & GM_MULTI_COOP))
				{
					nm_messagebox ("Sorry",1,TXT_OK,"You can't change those for coop!");
					menus[opt_killgoal].value=0;
					return 0;
				}
				
				opts_ng->KillGoal=menus[opt_killgoal].value;
				sprintf( menus[opt_killgoal].text, "Kill Goal: %d kills", opts_ng->KillGoal*10);
			}
			else if (citem == opt_primary_dup)
			{
				
				opts_ng->PrimaryDupFactor=menus[opt_primary_dup].value + 1;
				char xp[5];
				sprintf(xp, "x%d", opts_ng->PrimaryDupFactor); 
				sprintf( menus[opt_primary_dup].text, "Extra Primaries: %s", opts_ng->PrimaryDupFactor == 1 ? "None" : xp);

			}
			else if (citem == opt_secondary_dup)
			{
				char xp[5];
				opts_ng->SecondaryDupFactor=menus[opt_secondary_dup].value + 1;
				sprintf(xp, "x%d", opts_ng->SecondaryDupFactor); 
				sprintf( menus[opt_secondary_dup].text, "Extra Secondaries: %s", opts_ng->SecondaryDupFactor == 1 ? "None" : xp);

			}
			else if (citem == opt_secondary_cap)
			{
				
				opts_ng->SecondaryCapFactor=menus[opt_secondary_cap].value;

				sprintf( menus[opt_secondary_cap].text, "Cap Secondaries: %s", opts_ng->SecondaryCapFactor == 0 ? "Uncapped" : (opts_ng->SecondaryCapFactor == 1 ? "Max Six" : "Max Two"));

			}
			else if (citem == opt_homing_update_rate)
			{
				opts_ng->HomingUpdateRate=menus[opt_homing_update_rate].value + 20;
				sprintf( menus[opt_homing_update_rate].text, "Homing Update Rate: %d", opts_ng->HomingUpdateRate);
			} else if (citem == opt_spawn_no_invul) {
				opts_ng->SpawnStyle = SPAWN_STYLE_NO_INVUL;
			} else if (citem == opt_spawn_short_invul) {
				opts_ng->SpawnStyle = SPAWN_STYLE_SHORT_INVUL;
			} else if (citem == opt_spawn_long_invul) {
				opts_ng->SpawnStyle = SPAWN_STYLE_LONG_INVUL;
			} else if (citem == opt_spawn_preview) {
				opts_ng->SpawnStyle = SPAWN_STYLE_PREVIEW;
			} else if (citem == opt_gauss_duplicating) {
				opts_ng->GaussAmmoStyle = GAUSS_STYLE_DUPLICATING;
			}  else if (citem == opt_gauss_depleting) {
				opts_ng->GaussAmmoStyle = GAUSS_STYLE_DEPLETING;
			}  else if (citem == opt_gauss_steady_recharge) {
				opts_ng->GaussAmmoStyle = GAUSS_STYLE_STEADY_RECHARGING;
			}  else if (citem == opt_gauss_steady_respawn) {
				opts_ng->GaussAmmoStyle = GAUSS_STYLE_STEADY_RESPAWNING;
			}

			break;
			
		default:
			break;
	}
	
	userdata = userdata;
	
	return 0;
}

typedef struct param_opt
{
	int start_game, load_preset, save_preset, name, level, mode, mode_end, moreopts;
	int closed, refuse, maxnet, maxobs, obsdelay, obsmin, anarchy, team_anarchy, robot_anarchy, coop, capture, hoard, team_hoard, bounty;
} param_opt;

int net_udp_start_game(void);

int net_udp_game_param_handler( newmenu *menu, d_event *event, param_opt *opt )
{
	newmenu_item *menus = newmenu_get_items(menu);
	int citem = newmenu_get_citem(menu);

	switch (event->type)
	{
		case EVENT_NEWMENU_CHANGED:
			if (((HoardEquipped() && (citem == opt->team_hoard)) || ((citem == opt->team_anarchy) || (citem == opt->capture))) && !menus[opt->closed].value && !menus[opt->refuse].value) 
			{
				menus[opt->refuse].value = 1;
				menus[opt->refuse-1].value = 0;
				menus[opt->refuse-2].value = 0;
			}
			
			if (menus[opt->coop].value)
			{
				if (menus[opt->maxnet].value>2) 
				{
					menus[opt->maxnet].value=2;
				}
				
				if (menus[opt->maxnet].max_value>2)
				{
					menus[opt->maxnet].max_value=2;
				}
				sprintf( menus[opt->maxnet].text, "Maximum players: %d", menus[opt->maxnet].value+2 );
				Netgame.max_numplayers = menus[opt->maxnet].value+2;
				
				//if (!(Netgame.game_flags & NETGAME_FLAG_SHOW_MAP))
				//	Netgame.game_flags |= NETGAME_FLAG_SHOW_MAP;

				if (Netgame.PlayTimeAllowed || Netgame.KillGoal)
				{
					Netgame.PlayTimeAllowed=0;
					Netgame.KillGoal=0;
				}

			}
			else // if !Coop game
			{
				int max_players = 6;
				if(Netgame.max_numobservers > 0) {
					max_players = 5; 
				}
				if (menus[opt->maxnet].max_value<max_players)
				{
					menus[opt->maxnet].value=max_players;
					menus[opt->maxnet].max_value=max_players;
					sprintf( menus[opt->maxnet].text, "Maximum players: %d", menus[opt->maxnet].value+2 );
					Netgame.max_numplayers = menus[opt->maxnet].value+2;
				}
			}
			
			if (citem == opt->level)
			{
				char *slevel = menus[opt->level].text;
				Netgame.levelnum = atoi(slevel);
			}
			
			if (citem == opt->maxnet)
			{
				sprintf( menus[opt->maxnet].text, "Maximum players: %d", menus[opt->maxnet].value+2 );
				Netgame.max_numplayers = menus[opt->maxnet].value+2;
			}

			if (citem == opt->maxobs)
			{
				sprintf( menus[opt->maxobs].text, "Maximum observers: %d", menus[opt->maxobs].value*2 );
				Netgame.max_numobservers = menus[opt->maxobs].value*2;

				if(Netgame.max_numobservers > 0) {
					if(menus[opt->maxnet].max_value > 5) {
						menus[opt->maxnet].max_value = 5;
					}

					if(Netgame.max_numplayers > 7) {
						Netgame.max_numplayers = 7; 
					}

					sprintf( menus[opt->maxnet].text, "Maximum players: %d", Netgame.max_numplayers);
				} else {
					if (menus[opt->coop].value) {
						menus[opt->maxnet].max_value = 2;
					} else {
						menus[opt->maxnet].max_value = 6;
					}
				}
			}

			if ((citem >= opt->mode) && (citem <= opt->mode_end))
			{
				if ( menus[opt->anarchy].value )
					Netgame.gamemode = NETGAME_ANARCHY;
				
				else if (menus[opt->team_anarchy].value) {
					Netgame.gamemode = NETGAME_TEAM_ANARCHY;
				}
				else if (menus[opt->capture].value)
					Netgame.gamemode = NETGAME_CAPTURE_FLAG;
				else if (HoardEquipped() && menus[opt->hoard].value)
					Netgame.gamemode = NETGAME_HOARD;
				else if (HoardEquipped() && menus[opt->team_hoard].value)
					Netgame.gamemode = NETGAME_TEAM_HOARD;
				else if( menus[opt->bounty].value )
					Netgame.gamemode = NETGAME_BOUNTY;
				// This checks for "type = anarchy" in the mission file and blocks those missions
				// from being played with robots. Any new game modes that don't use robots should
				// be added ABOVE this line.
		 		else if (ANARCHY_ONLY_MISSION) {
					int i = 0;
		 			nm_messagebox(NULL, 1, TXT_OK, TXT_ANARCHY_ONLY_MISSION);
					for (i = opt->mode; i <= opt->mode_end; i++)
						menus[i].value = 0;
					menus[opt->anarchy].value = 1;
		 			return 0;
		 		}
				else if ( menus[opt->robot_anarchy].value ) 
					Netgame.gamemode = NETGAME_ROBOT_ANARCHY;
				else if ( menus[opt->coop].value ) 
					Netgame.gamemode = NETGAME_COOPERATIVE;
				else Int3(); // Invalid mode -- see Rob
			}

			if (menus[opt->closed].value)
				Netgame.game_flags |= NETGAME_FLAG_CLOSED;
			else
				Netgame.game_flags &= ~NETGAME_FLAG_CLOSED;
			Netgame.RefusePlayers=menus[opt->refuse].value;
			Netgame.obs_delay = menus[opt->obsdelay].value;
			Netgame.obs_min = menus[opt->obsmin].value;
			break;
			
		case EVENT_NEWMENU_SELECTED:
			if ((Netgame.levelnum < 1) || (Netgame.levelnum > Last_level))
			{
				char *slevel = menus[opt->level].text;
				nm_messagebox(TXT_ERROR, 1, TXT_OK, TXT_LEVEL_OUT_RANGE );
				sprintf(slevel, "1");
				return 1;
			}

			if (citem==opt->moreopts)
			{
				if ( menus[opt->coop].value )
					Game_mode=GM_MULTI_COOP;
				net_udp_more_game_options();
				Game_mode=0;
				return 1;
			}

			if (citem==opt->start_game)
				return !net_udp_start_game();

			if (citem==opt->load_preset) {
				load_preset(menu);
				return 1;
			}

			if (citem==opt->save_preset) {
				save_preset();
				return 1;
			}

			return 1;
			
		default:
			break;
	}
	
	return 0;
}

void netgame_set_defaults()
{
	Netgame.gamemode = 0;
	Netgame.max_numplayers = MAX_PLAYERS;
	Netgame.max_numobservers = 0;
	Netgame.obs_delay = 0;
	Netgame.obs_min = 0;
	Netgame.host_is_obs = 0;
	Netgame.game_flags = 0;
	Netgame.control_invul_time = 0;
	Netgame.KillGoal=0;
	Netgame.PlayTimeAllowed=0;
	Netgame.RefusePlayers=0;
	Netgame.Allow_marker_view=1;
	Netgame.AlwaysLighting=0;
	Netgame.difficulty=PlayerCfg.DefaultDifficulty;
	Netgame.PacketsPerSec=20;
	Netgame.ShortPackets=0;
	Netgame.ShowEnemyNames = 0;
	Netgame.BrightPlayers = 1;
	Netgame.SpawnStyle = SPAWN_STYLE_SHORT_INVUL;
	Netgame.AllowedItems = 0;
	Netgame.AllowedItems |= NETFLAG_DOPOWERUP;
	Netgame.PacketLossPrevention = 1;
	Netgame.NoFriendlyFire = 0;
	Netgame.RetroProtocol = 1;
	Netgame.RespawnConcs = 0;
	Netgame.AllowColoredLighting = 0;
	Netgame.FairColors = 0;
	Netgame.BlackAndWhitePyros = 1;
	Netgame.PrimaryDupFactor = 0;
	Netgame.SecondaryDupFactor = 0;
	Netgame.SecondaryCapFactor = 0;
	Netgame.BornWithBurner = 0;
	Netgame.GaussAmmoStyle = GAUSS_STYLE_STEADY_RECHARGING;
	Netgame.LowVulcan = 0; 
	Netgame.AllowPreferredColors = 0;
	Netgame.OriginalD1Weapons = 0;
	Netgame.HomingUpdateRate = 25;
	Netgame.AllowCustomModelsTextures = 0;
	Netgame.ReducedFlash = 0;
	Netgame.DisableGaussSplash = 0;
	Netgame.RebalancedWeapons = 0;
	Netgame.NewSpawnAlgorithm = 0;

#ifdef USE_TRACKER
	Netgame.Tracker = 1;
#endif
}

int load_preset_menu_handler( listbox *lb, d_event *event, void *userdata )
{
	char **items = listbox_get_items(lb);
	int citem = listbox_get_citem(lb);
	char filename[PATH_MAX];

	switch (event->type)
	{
		case EVENT_KEY_COMMAND:
			if (event_key_get(event) == KEY_CTRLED+KEY_R) {
				netgame_set_defaults();
				window_close(listbox_get_window(lb));
				newmenu_set_rval((newmenu *)userdata, GAME_PARAM_CHOICE_SHOW_AGAIN);
				window_close(newmenu_get_window((newmenu *)userdata));
				return 0;
			}
			if (event_key_get(event) == KEY_CTRLED+KEY_D && citem >= 0) {
				if (nm_messagebox(NULL, 2, TXT_YES, TXT_NO, "Delete preset %s?", items[citem]) != 0)
					return 1;
				snprintf(filename, sizeof(filename), "%s%s", items[citem], PRESET_EXT);
				if (PHYSFS_delete(filename))
					listbox_delete_item(lb, citem);
				else
					nm_messagebox(NULL, 1, TXT_OK, "Couldn't delete preset %s", items[citem]);
				return 1;
			}
			break;

		case EVENT_NEWMENU_SELECTED:
			if (citem < 0)
				return 0;		// shouldn't happen

			netgame_set_defaults();
			snprintf(filename, sizeof(filename), "%s%s", items[citem], PRESET_EXT);
			if (read_netgame_settings_file(filename, &Netgame, 1)) {
				nm_messagebox(NULL, 1, TXT_OK, "Failed to read preset file\n%s", filename);
				return 1;
			}
			newmenu_set_rval((newmenu *)userdata, GAME_PARAM_CHOICE_SHOW_AGAIN);
			window_close(newmenu_get_window((newmenu *)userdata));
			return 0;

		case EVENT_WINDOW_CLOSE:
			PHYSFS_freeList(items);
			break;

		default:
			break;
	}

	return 0;
}

int load_preset(newmenu *menu_settings)
{
	char **list, **newlist, *p;
	static const char *const types[] = { PRESET_EXT, NULL };
	int NumItems;

	list = PHYSFSX_findFiles("", types);
	if (!list)
		return 0;	// memory error

	for (NumItems = 0; list[NumItems] != NULL; NumItems++) {
		if ((p = strrchr(list[NumItems], '.')))
			*p = 0;
	}

	// Sort by name
	qsort(list, NumItems, sizeof(char *), (int (*)( const void *, const void * ))string_array_sort_func);

	newmenu_listbox1("Select preset\nCtrl+D to delete\nCtrl+R for defaults", NumItems, list, 1, 0, load_preset_menu_handler, menu_settings);

	return 1;
}

void save_preset()
{
	static char name[PATH_MAX - 4];
	char filename[PATH_MAX];
	newmenu_item m[1];
	int menu_ret;
	int len;

	m[0].type=NM_TYPE_INPUT; m[0].text_len = sizeof(name) - 1; m[0].text = name;
	menu_ret = newmenu_do( NULL, "Save preset as", 1, m, NULL, NULL );
	if (menu_ret == -1)
		return;

	snprintf(filename, sizeof(filename), "%s%s", name, PRESET_EXT);

	if (PHYSFS_exists(filename) &&
		nm_messagebox(NULL, 2, TXT_YES, TXT_NO, "Preset %s already exists.\nOverwrite?", name) != 0)
		return;

	if (write_netgame_settings_file(filename, &Netgame, 1))
		nm_messagebox(NULL, 1, TXT_OK, "Failed to write preset file\n%s", filename);
}

int net_udp_setup_game()
{
	int i;
	int optnum;
	param_opt opt;
	newmenu_item m[25];
	char slevel[5];
	char level_text[32];
	char srmaxnet[50];
	char srmaxobs[50];
	char srbdelay[50];
	int numplayers_limit;
	int choice;

	net_udp_init();

	net_udp_reset_connection_statuses();

	change_playernum_to(0);

	for (i=0;i<MAX_PLAYERS;i++)
		if (i!=Player_num)
			Players[i].callsign[0]=0;

	sprintf( Netgame.game_name, "%s%s", Players[Player_num].callsign, TXT_S_GAME );
	if (GameArg.MplUdpMyPort != 0)
		snprintf (UDP_MyPort, sizeof(UDP_MyPort), "%d", GameArg.MplUdpMyPort);
	else
		snprintf (UDP_MyPort, sizeof(UDP_MyPort), "%d", UDP_PORT_DEFAULT);

	netgame_set_defaults();

	read_netgame_profile(&Netgame);

	if (Netgame.gamemode == NETGAME_COOPERATIVE) // did we restore Coop as default? then fix max players right now!
		Netgame.max_numplayers = 4;
	if (!HoardEquipped() && (Netgame.gamemode == NETGAME_HOARD || Netgame.gamemode == NETGAME_TEAM_HOARD)) // did we restore a hoard mode but don't have hoard installed right now? then fall back to anarchy!
		Netgame.gamemode = NETGAME_ANARCHY;

	strcpy(Netgame.mission_name, Current_mission_filename);
	strcpy(Netgame.mission_title, Current_mission_longname);
	mission_hog_sha256(Netgame.mission_sha256);

	sprintf( slevel, "1" ); Netgame.levelnum = 1;

	choice = 0;
	for (;;) {
		optnum = 0;
		opt.start_game=optnum;
		m[optnum].type = NM_TYPE_MENU;  m[optnum].text = "Start Game"; optnum++;

		opt.load_preset=optnum;
		m[optnum].type = NM_TYPE_MENU;  m[optnum].text = "Load Preset"; optnum++;

		opt.save_preset=optnum;
		m[optnum].type = NM_TYPE_MENU;  m[optnum].text = "Save Preset"; optnum++;

		m[optnum].type = NM_TYPE_TEXT; m[optnum].text = TXT_DESCRIPTION; optnum++;

		opt.name = optnum;
		m[optnum].type = NM_TYPE_INPUT; m[optnum].text = Netgame.game_name; m[optnum].text_len = NETGAME_NAME_LEN; optnum++;

		sprintf(level_text, "%s (1-%d)", TXT_LEVEL_, Last_level);

		Assert(strlen(level_text) < 32);

		m[optnum].type = NM_TYPE_TEXT; m[optnum].text = level_text; optnum++;

		opt.level = optnum;
		m[optnum].type = NM_TYPE_INPUT; m[optnum].text = slevel; m[optnum].text_len=4; optnum++;
		m[optnum].type = NM_TYPE_TEXT; m[optnum].text = TXT_OPTIONS; optnum++;

		opt.mode = optnum;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = TXT_ANARCHY; m[optnum].value=(Netgame.gamemode == NETGAME_ANARCHY); m[optnum].group=0; opt.anarchy=optnum; optnum++;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = TXT_TEAM_ANARCHY; m[optnum].value=(Netgame.gamemode == NETGAME_TEAM_ANARCHY); m[optnum].group=0; opt.team_anarchy=optnum; optnum++;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = TXT_ANARCHY_W_ROBOTS; m[optnum].value=(Netgame.gamemode == NETGAME_ROBOT_ANARCHY); m[optnum].group=0; opt.robot_anarchy=optnum; optnum++;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = TXT_COOPERATIVE; m[optnum].value=(Netgame.gamemode == NETGAME_COOPERATIVE); m[optnum].group=0; opt.coop=optnum; optnum++;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = "Capture the flag"; m[optnum].value=(Netgame.gamemode == NETGAME_CAPTURE_FLAG); m[optnum].group=0; opt.capture=optnum; optnum++;

		if (HoardEquipped())
		{
			m[optnum].type = NM_TYPE_RADIO; m[optnum].text = "Hoard"; m[optnum].value=(Netgame.gamemode == NETGAME_HOARD); m[optnum].group=0; opt.hoard=optnum; optnum++;
			m[optnum].type = NM_TYPE_RADIO; m[optnum].text = "Team Hoard"; m[optnum].value=(Netgame.gamemode == NETGAME_TEAM_HOARD); m[optnum].group=0; opt.team_hoard=optnum; optnum++;
		}
		else
		{
			opt.hoard = opt.team_hoard = 0; // NOTE: Make sure if you use these, use them in connection with HoardEquipped() only!
		}
		
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = "Bounty"; m[optnum].value = ( Netgame.gamemode & NETGAME_BOUNTY ); m[optnum].group = 0; opt.mode_end=opt.bounty=optnum; optnum++;

		m[optnum].type = NM_TYPE_TEXT; m[optnum].text = ""; optnum++;

		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = "Open game"; m[optnum].group=1; m[optnum].value=(!Netgame.RefusePlayers && !Netgame.game_flags & NETGAME_FLAG_CLOSED); optnum++;
		opt.closed = optnum;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = TXT_CLOSED_GAME; m[optnum].group=1; m[optnum].value=Netgame.game_flags & NETGAME_FLAG_CLOSED; optnum++;
		opt.refuse = optnum;
		m[optnum].type = NM_TYPE_RADIO; m[optnum].text = "Restricted Game              "; m[optnum].group=1; m[optnum].value=Netgame.RefusePlayers; optnum++;

		numplayers_limit = Netgame.gamemode == NETGAME_COOPERATIVE ? 4 : Netgame.max_numobservers ? 7 : 8;
		if (Netgame.max_numplayers > numplayers_limit)
			Netgame.max_numplayers = numplayers_limit;

		opt.maxnet = optnum;
		sprintf( srmaxnet, "Maximum players: %d", Netgame.max_numplayers);
		m[optnum].type = NM_TYPE_SLIDER; m[optnum].value=Netgame.max_numplayers-2; m[optnum].text= srmaxnet; m[optnum].min_value=0;
		m[optnum].max_value=numplayers_limit-2; optnum++;

		opt.maxobs = optnum;
		sprintf( srmaxobs, "Maximum observers: %d", Netgame.max_numobservers);
		m[optnum].type = NM_TYPE_SLIDER; m[optnum].value=Netgame.max_numobservers/2; m[optnum].text= srmaxobs; m[optnum].min_value=0; 
		m[optnum].max_value=MAX_OBSERVERS/2; optnum++;

		opt.obsdelay = optnum;
		sprintf( srbdelay, "Broadcast delay %d seconds", OBSERVER_DELAY);
		m[optnum].type = NM_TYPE_CHECK; m[optnum].text = srbdelay; m[optnum].value = Netgame.obs_delay;
		optnum++;

		opt.obsmin = optnum;
		m[optnum].type = NM_TYPE_CHECK; m[optnum].text = "Minimal Observer Info"; m[optnum].value = Netgame.obs_min;
		optnum++;

		opt.moreopts = optnum;
		m[optnum].type = NM_TYPE_MENU;  m[optnum].text = "Advanced Options"; optnum++;

		Assert(optnum <= SDL_arraysize(m));

		choice = newmenu_do1( NULL, TXT_NETGAME_SETUP, optnum, m, (int (*)( newmenu *, d_event *, void * ))net_udp_game_param_handler, &opt, choice );

		if (choice != GAME_PARAM_CHOICE_SHOW_AGAIN)
			break;
		choice = opt.load_preset;
	}

	if (choice < 0)
		net_udp_close();

	write_netgame_profile(&Netgame);

	return choice >= 0;
}

void net_udp_reset_connection_statuses() {
	for(int i = 0; i < MAX_PLAYERS; i++) {
		connection_statuses[i] = CONNECTION_NONE;
		connection_statuses[i].holepunch_attempts = 0;
		connection_statuses[i].proxy_through = 0;
		connection_statuses[i].last_direct_pong = 0;
		ping_secret[i] = 0;

		count_pdata_received[i] = 0;
		last_pdata_received_at[0] = 0; 
		for(int j = 0; j < MAX_LOSS_BUFFER; j++) {
			pdata_received[i][j] = 0;
		}

		for(int j = 0; j < MAX_PLAYERS; j++) {
			last_direct_attempt[i][j] = 0; 
		}
	}

	host_ping_time = 0;

	netgame_token = my_player_token = generate_token(); 
	con_printf(CON_DEBUG, "Generated token %d in net_udp_reset_connection_statuses\n", netgame_token); 
}


void
net_udp_set_game_mode(int gamemode, ubyte join_as_obs)
{
	Show_kill_list = 1;

	if ( gamemode == NETGAME_ANARCHY )
		Game_mode = GM_NETWORK;
	else if ( gamemode == NETGAME_ROBOT_ANARCHY )
		Game_mode = GM_NETWORK | GM_MULTI_ROBOTS;
	else if ( gamemode == NETGAME_COOPERATIVE ) 
		Game_mode = GM_NETWORK | GM_MULTI_COOP | GM_MULTI_ROBOTS;
	else if (gamemode == NETGAME_CAPTURE_FLAG)
		{
		 Game_mode = GM_NETWORK | GM_TEAM | GM_CAPTURE;
		 Show_kill_list=3;
		}

	else if (HoardEquipped() && gamemode == NETGAME_HOARD)
		 Game_mode = GM_NETWORK | GM_HOARD;
	else if (HoardEquipped() && gamemode == NETGAME_TEAM_HOARD)
		 {
		  Game_mode = GM_NETWORK | GM_HOARD | GM_TEAM;
 		  Show_kill_list=3;
		 }
	else if( gamemode == NETGAME_BOUNTY )
		Game_mode = GM_NETWORK | GM_BOUNTY;
	else if ( gamemode == NETGAME_TEAM_ANARCHY )
	{
		Game_mode = GM_NETWORK | GM_TEAM;
		Show_kill_list = 3;
	}
	else
	{
		Int3();
		Game_mode = GM_NETWORK;
	}

	if(join_as_obs) {
		Game_mode |= GM_OBSERVER;
		change_playernum_to(OBSERVER_PLAYER_ID);
	}
}

// Do we have the objects of all players? If some of the packets got lost, or the host sent something else, we may not.
static int net_udp_got_player_objects(void)
{
	int i;

	for (i = 0; i < MAX_PLAYERS; i++)
	{
		object *obj = &Objects[Players[i].objnum];

		if (obj->type != OBJ_PLAYER && obj->type != OBJ_GHOST)
			return 0;
		obj->id = i;
	}
	return 1;
}

void net_udp_read_sync_packet( ubyte * data, int data_len, struct _sockaddr sender_addr )
{
	int i, j;
	char temp_callsign[CALLSIGN_LEN+1];

	// Observers get every sync the host sends.  While they are in a level, that is how they hear about a player
	// who joins.  Once the level is over it is for the next one, and they ask for their own when they get there.
	if (data && is_observer() && Network_status != NETSTAT_WAITING &&
		(Network_status != NETSTAT_PLAYING || Control_center_destroyed))
		return;

	if (data)
	{
		int packet_valid = net_udp_process_game_info(data, data_len, sender_addr, 0, 1);
		if(! packet_valid ) {
			return; 
		}
	}

	N_players = Netgame.numplayers;
	Difficulty_level = Netgame.difficulty;
	Network_status = Netgame.game_status;

	if (Netgame.segments_checksum != my_segments_checksum)
	{
		Network_status = NETSTAT_MENU;
		net_udp_close();
		nm_messagebox(TXT_ERROR, 1, TXT_OK, TXT_NETLEVEL_NMATCH);
#ifdef RELEASE
		return;
#endif
	}

	// Discover my player number

	memcpy(temp_callsign, Players[Player_num].callsign, CALLSIGN_LEN+1);
	
	if (is_observer())
		Player_num = data ? OBSERVER_PLAYER_ID : 0; // No data means this is the host reading its own sync
	else
		Player_num = -1;

	for (i=0; i<MAX_PLAYERS; i++ )
	{
		Players[i].net_kills_total = 0;
		Players[i].net_killed_total = 0;
	}

	for (i=0; i<N_players; i++ ) {
		if ( Netgame.players[i].protocol.udp.isyou == 1 && (!d_stricmp( Netgame.players[i].callsign, temp_callsign)) )
		{
			if(!is_observer()) {
				if (Player_num!=-1) {
					Int3(); // Hey, we've found ourselves twice
					Network_status = NETSTAT_MENU;
					return;
				}
				change_playernum_to(i);
			}
		}
		memcpy( Players[i].callsign, Netgame.players[i].callsign, CALLSIGN_LEN+1 );

		Players[i].connected = Netgame.players[i].connected;

		if (Current_obs_player == i && Players[i].connected != CONNECT_PLAYING) {
			reset_obs();
		}

		Players[i].net_kills_total = Netgame.player_kills[i];
		Players[i].net_killed_total = Netgame.killed[i];
		if ((Network_rejoined) || (i != Player_num))
			Players[i].score = Netgame.player_score[i];
		for (j = 0; j < MAX_PLAYERS; j++)
		{
			kill_matrix[i][j] = Netgame.kills[i][j];
		}

		if(! Netgame.players[i].protocol.udp.isyou) {
			if(multi_i_am_master()) {
				connection_statuses[i].type = CONNT_DIRECT;
			} else if (i == multi_who_is_master()) {
				connection_statuses[i].type = CONNT_DIRECT;
			} else {
				connection_statuses[i].type = CONNT_PROXY;
				connection_statuses[i].proxy_through = 0;
				connection_statuses[i].holepunch_attempts = 0;
				connection_statuses[i].last_direct_pong = 0;
			}
		}
	}

	if ( Player_num < 0 && !is_observer()) {
		Network_status = NETSTAT_MENU;
		return;
	}

	if (Network_rejoined)
		for (i=0; i<N_players;i++)
			Players[i].net_killed_total = Netgame.killed[i];

	net_udp_end_numbered_objects(); // In case the end of the objects got lost

	if (Network_rejoined && !net_udp_got_player_objects())
	{
		net_udp_object_sync_failed();
		return;
	}

	if (Network_rejoined)
	{
		net_udp_process_monitor_vector(Netgame.monitor_vector);
		Players[Player_num].time_level = Netgame.level_time;
	}

	team_kills[0] = Netgame.team_kills[0];
	team_kills[1] = Netgame.team_kills[1];
	
	if(!is_observer()) {
		Players[Player_num].connected = CONNECT_PLAYING;
		Netgame.players[Player_num].connected = CONNECT_PLAYING;
		Netgame.players[Player_num].rank=GetMyNetRanking();

		if (!Network_rejoined)
		{
			for (i=0; i<NumNetPlayerPositions; i++)
			{
				Objects[Players[i].objnum].pos = Player_init[Netgame.locations[i]].pos;
				Objects[Players[i].objnum].orient = Player_init[Netgame.locations[i]].orient;
				obj_relink(Players[i].objnum,Player_init[Netgame.locations[i]].segnum);
			}
		}

		Objects[Players[Player_num].objnum].type = OBJ_PLAYER;
	}

	Network_status = NETSTAT_PLAYING;
	multi_sort_kill_list();
}

int net_udp_send_sync(void)
{
	int i, j, np;

	// Check if there are enough starting positions
	if (NumNetPlayerPositions < Netgame.max_numplayers)
	{
		nm_messagebox(TXT_ERROR, 1, TXT_OK, "Not enough start positions\n(set %d got %d)\nNetgame aborted", Netgame.max_numplayers, NumNetPlayerPositions);
		// Tell everyone we're bailing
		Netgame.numplayers = 0;
		for (i=1; i<N_players; i++)
		{
			if (Players[i].connected == CONNECT_DISCONNECTED)
				continue;
			net_udp_dump_player(Netgame.players[i].protocol.udp.addr, player_tokens[i], DUMP_ABORTED);
			net_udp_send_game_info(Netgame.players[i].protocol.udp.addr, UPID_GAME_INFO, 0, 0);
		}
		net_udp_broadcast_game_info(UPID_GAME_INFO_LITE);
		return -1;
	}

	// Randomize their starting locations...
	d_srand( (fix)timer_query() );
	for (i=0; i<NumNetPlayerPositions; i++ )        
	{
		if (Players[i].connected)
			Players[i].connected = CONNECT_PLAYING; // Get rid of endlevel connect statuses

		if (Game_mode & GM_MULTI_COOP)
			Netgame.locations[i] = i;
		else {
			do 
			{
				np = d_rand() % NumNetPlayerPositions;
				for (j=0; j<i; j++ )    
				{
					if (Netgame.locations[j]==np)   
					{
						np =-1;
						break;
					}
				}
			} while (np<0);
			// np is a location that is not used anywhere else..
			Netgame.locations[i]=np;
		}
	}

	// Push current data into the sync packet

	net_udp_update_netgame();
	Netgame.game_status = NETSTAT_PLAYING;
	Netgame.segments_checksum = my_segments_checksum;

	if (multi_i_am_master())
		net_udp_send_game_info(Netgame.players[0].protocol.udp.addr, UPID_SYNC, 2, player_tokens[0]);

	for (i=0; i<N_players; i++ )
	{
		if ((!Players[i].connected) || (i == Player_num))
			continue;

		net_udp_send_game_info(Netgame.players[i].protocol.udp.addr, UPID_SYNC, 0, player_tokens[i]);
		connection_statuses[i].type = CONNT_DIRECT;
	}

	// Observers' packets are ignored while waiting for slow players.  Don't time them out for that.
	for (i=0; i<Netgame.max_numobservers; i++ )
		Netgame.observers[i].LastPacketTime = timer_query();

	net_udp_read_sync_packet(NULL, 0, Netgame.players[0].protocol.udp.addr); // Read it myself, as if I had sent it

	return 0;
}

int net_udp_menu_select_teams_handler(newmenu* menu, d_event* event, void* userdata);

struct select_teams_menu_data {
	char team_names[2][CALLSIGN_LEN + 1];
	ubyte team_colors[2];
	int opt_team_a_color;
	int opt_team_b_color;
};

int
net_udp_select_teams(void)
{
	newmenu_item m[MAX_PLAYERS+7];
	int choice, opt, opt_team_b;
	ubyte team_vector = 0;
	struct select_teams_menu_data menu_data;
	int i;
	int pnums[MAX_PLAYERS+2];

	// One-time initialization

	for (i = N_players/2; i < N_players; i++) // Put first half of players on team A
	{
		team_vector |= (1 << i);
	}

	sprintf(menu_data.team_names[0], "%s", TXT_BLUE);
	sprintf(menu_data.team_names[1], "%s", TXT_RED);
	menu_data.team_colors[0] = menu_data.team_colors[1] = 8; // 8 = default

	// Here comes da menu
	while (1) {
		opt = 0;

		menu_data.opt_team_a_color = opt;
		m[opt].type = NM_TYPE_SLIDER;
		m[opt].value = menu_data.team_colors[0];
		m[opt].min_value = 0;
		m[opt].max_value = 8;
		m[opt].text = "Team 1 color: ";
		opt++;

		m[opt].type = NM_TYPE_INPUT;
		m[opt].text = menu_data.team_names[0];
		m[opt].text_len = CALLSIGN_LEN;
		opt++;

		// Team A player list
		for (i = 0; i < N_players; i++)
		{
			if (!(team_vector & (1 << i)))
			{
				m[opt].type = NM_TYPE_MENU;
				m[opt].text = opts_ng->players[i].callsign;
				pnums[opt] = i;
				opt++;
			}
		}

		opt_team_b = opt;

		m[opt].type = NM_TYPE_TEXT;
		m[opt].text = "";
		opt++;

		menu_data.opt_team_b_color = opt;
		m[opt].type = NM_TYPE_SLIDER;
		m[opt].value = menu_data.team_colors[1];
		m[opt].min_value = 0;
		m[opt].max_value = 8;
		m[opt].text = "Team 2 color: ";
		opt++;

		m[opt].type = NM_TYPE_INPUT;
		m[opt].text = menu_data.team_names[1];
		m[opt].text_len = CALLSIGN_LEN;
		opt++;

		// Team B player list
		for (i = 0; i < N_players; i++)
		{
			if (team_vector & (1 << i))
			{
				m[opt].type = NM_TYPE_MENU;
				m[opt].text = opts_ng->players[i].callsign;
				pnums[opt] = i;
				opt++;
			}
		}

		m[opt].type = NM_TYPE_TEXT;
		m[opt].text = "";
		opt++;

		m[opt].type = NM_TYPE_MENU;
		m[opt].text = TXT_ACCEPT;
		opt++;

		Assert(opt <= SDL_arraysize(m));
	
		choice = newmenu_do(NULL, TXT_TEAM_SELECTION, opt, m, net_udp_menu_select_teams_handler, &menu_data);

		if (choice == opt-1)
		{
			opts_ng->team_vector = team_vector;
			strcpy(opts_ng->team_name[0], menu_data.team_names[0]);
			strcpy(opts_ng->team_name[1], menu_data.team_names[1]);
			opts_ng->team_color[0] = menu_data.team_colors[0];
			opts_ng->team_color[1] = menu_data.team_colors[1];
			return 1;
		}

		else if ((choice > 0) && (choice < opt_team_b)) {
			team_vector |= (1 << pnums[choice]);
		}
		else if ((choice > opt_team_b) && (choice < opt-2)) {
			team_vector &= ~(1 << pnums[choice]);
		}
		else if (choice == -1)
			return 0;
	}
}

int net_udp_menu_select_teams_handler(newmenu* menu, d_event* event, void* userdata)
{
	newmenu_item* menus = newmenu_get_items(menu);
	int citem = newmenu_get_citem(menu);
	struct select_teams_menu_data* menu_data = (struct select_teams_menu_data*)userdata;

	if (event->type == EVENT_NEWMENU_CHANGED) {
		if (citem == menu_data->opt_team_a_color) {
			menu_data->team_colors[0] = menus[citem].value;
			if (menu_data->team_colors[0] == 8)
				sprintf(menu_data->team_names[0], "%s", TXT_BLUE);
			else
				get_color_name(menu_data->team_names[0], SDL_arraysize(menu_data->team_names[0]),
					menu_data->team_colors[0], opts_ng->BlackAndWhitePyros);
		} else if (citem == menu_data->opt_team_b_color) {
			menu_data->team_colors[1] = menus[citem].value;
			if (menu_data->team_colors[1] == 8)
				sprintf(menu_data->team_names[1], "%s", TXT_RED);
			else
				get_color_name(menu_data->team_names[1], SDL_arraysize(menu_data->team_names[1]),
					menu_data->team_colors[1], opts_ng->BlackAndWhitePyros);
		}
	}

	return 0;
}

int
net_udp_select_players(void)
{
	int i, j;
	newmenu_item m[MAX_PLAYERS+4];
	char text[MAX_PLAYERS+4][45];
	char title[50];
	int save_nplayers;              //how may people would like to join

	net_udp_add_player( &UDP_Seq );
		
	for (i=0; i< MAX_PLAYERS+4; i++ ) {
		sprintf( text[i], "%d.  %-20s", i+1, "" );
		m[i].type = NM_TYPE_CHECK; m[i].text = text[i]; m[i].value = 0;
	}

	m[0].value = 1;                         // Assume server will play...

	if (PlayerCfg.NoRankings)
		sprintf( text[0], "%d. %-20s", 1, Players[Player_num].callsign );
	else
		sprintf( text[0], "%d. %s%-20s", 1, RankStrings[Netgame.players[Player_num].rank],Players[Player_num].callsign );

	sprintf( title, "%s %d %s", TXT_TEAM_SELECT, Netgame.max_numplayers, TXT_TEAM_PRESS_ENTER );

GetPlayersAgain:
#ifdef USE_TRACKER
	if( Netgame.Tracker )
		udp_tracker_register();
#endif

	j=newmenu_do1( NULL, title, MAX_PLAYERS+4, m, net_udp_start_poll, NULL, 1 );

	save_nplayers = N_players;

	if (j<0) 
	{
		// Aborted!
		// Dump all players and go back to menu mode
#ifdef USE_TRACKER
		if( Netgame.Tracker )
			udp_tracker_unregister();
#endif

abort:
		// Tell everyone we're bailing
		Netgame.numplayers = 0;
		for (i=1; i<save_nplayers; i++) {
			if (Players[i].connected == CONNECT_DISCONNECTED)
				continue;
			net_udp_dump_player(Netgame.players[i].protocol.udp.addr, player_tokens[i], DUMP_ABORTED);
			net_udp_send_game_info(Netgame.players[i].protocol.udp.addr, UPID_GAME_INFO, 0, 0);
		}
		net_udp_broadcast_game_info(UPID_GAME_INFO_LITE);
		Netgame.numplayers = save_nplayers;

		Network_status = NETSTAT_MENU;
		return(0);
	}
	// Count number of players chosen

	N_players = 0;
	for (i=0; i<save_nplayers; i++ )
	{
		if (m[i].value)
			N_players++;
	}
	
	if ( N_players > Netgame.max_numplayers) {
		nm_messagebox( TXT_ERROR, 1, TXT_OK, "%s %d %s", TXT_SORRY_ONLY, Netgame.max_numplayers, TXT_NETPLAYERS_IN );
		N_players = save_nplayers;
		goto GetPlayersAgain;
	}

// Let host join without Client available. Let's see if our players like that
#if 0 //def RELEASE
	if ( N_players < 2 )    {
		nm_messagebox( TXT_ERROR, 1, TXT_OK, TXT_TEAM_ATLEAST_TWO );
		N_players = save_nplayers;
		goto GetPlayersAgain;
	}
#endif

#if 0 //def RELEASE
	if ( (Netgame.gamemode == NETGAME_TEAM_ANARCHY || Netgame.gamemode == NETGAME_CAPTURE_FLAG || Netgame.gamemode == NETGAME_TEAM_HOARD) && (N_players < 2) )
	{
		nm_messagebox(TXT_ERROR, 1, TXT_OK, "You must select at least two\nplayers to start a team game" );
		N_players = save_nplayers;
		goto GetPlayersAgain;
	}
#endif

	// Remove players that aren't marked.
	N_players = 0;
	for (i=0; i<save_nplayers; i++ )
	{
		if (m[i].value) 
		{
			if (i > N_players)
			{
				memcpy(Netgame.players[N_players].callsign, Netgame.players[i].callsign, CALLSIGN_LEN+1);
				Netgame.players[N_players].rank=Netgame.players[i].rank;
				ClipRank (&Netgame.players[N_players].rank);
			}
			Players[N_players].connected = CONNECT_PLAYING;
			N_players++;
		}
		else
		{
			if (i == 0) {
				Netgame.host_is_obs = 1;
				N_players++;
				Game_mode |= GM_OBSERVER;
				Current_obs_player = 0;
			} else {
				net_udp_dump_player(Netgame.players[i].protocol.udp.addr, player_tokens[i], DUMP_DORK);
			}
		}
	}

	for (i = N_players; i < MAX_PLAYERS; i++) {
		memset(Netgame.players[i].callsign, 0, CALLSIGN_LEN+1);
		Netgame.players[i].rank=0;
	}

	if (Netgame.gamemode == NETGAME_TEAM_ANARCHY ||
	    Netgame.gamemode == NETGAME_CAPTURE_FLAG ||
		 Netgame.gamemode == NETGAME_TEAM_HOARD)
		 if (!net_udp_select_teams())
			goto abort;

	return(1);
}

int net_udp_start_game(void)
{
	int i;

	i = udp_open_socket(0, atoi(UDP_MyPort));

	if (i != 0)
		return 0;
	
	if (atoi(UDP_MyPort) != UDP_PORT_DEFAULT)
		i = udp_open_socket(1, UDP_PORT_DEFAULT); // Default port open for Broadcasts

	if (i != 0)
		return 0;

	// prepare broadcast address to announce our game
	memset(&GBcast, '\0', sizeof(struct _sockaddr));
	udp_dns_filladdr(UDP_BCAST_ADDR, UDP_PORT_DEFAULT, &GBcast);
#ifdef IPv6
	memset(&GMcast_v6, '\0', sizeof(struct _sockaddr));
	udp_dns_filladdr(UDP_MCASTv6_ADDR, UDP_PORT_DEFAULT, &GMcast_v6);
#endif
	d_srand( (fix)timer_query() );
	Netgame.protocol.udp.GameID=d_rand();

	N_players = 0;
	memset(Netgame.observers, 0, sizeof(Netgame.observers));

	Endlevel_sequence = Control_center_destroyed = 0; 	
	Netgame.game_status = NETSTAT_STARTING;
	Netgame.numplayers = 0;
	Netgame.numobservers = 0;

	// Forget the delayed messages of the last game
	next_obs_msg_to_send = cur_obs_msg = 0;
	observer_message_offsets[0] = observer_message_lengths[0] = 0;

	Network_status = NETSTAT_STARTING;

	net_udp_set_game_mode(Netgame.gamemode, 0);

	Netgame.players[0].protocol.udp.isyou = 1; // I am Host. I need to know that y'know? For syncing later.
	
	netgame_token = generate_token();
	con_printf(CON_DEBUG, "Generated token %d in net_udp_start_game\n", netgame_token);

	if(net_udp_select_players())
	{
		StartNewLevel(Netgame.levelnum);
	}
	else
	{
		Game_mode = GM_GAME_OVER;
		return 0;	// see if we want to tweak the game we setup
	}
	net_udp_broadcast_game_info(UPID_GAME_INFO_LITE); // game started. broadcast our current status to everyone who wants to know

	return 1;	// don't keep params menu or mission listbox (may want to join a game next time)
}

int net_udp_wait_for_sync(void)
{
	char text[60];
	newmenu_item m[2];
	int i, choice=0;
	
	Network_status = NETSTAT_WAITING;

	m[0].type=NM_TYPE_TEXT; m[0].text = text;
	m[1].type=NM_TYPE_TEXT; m[1].text = TXT_NET_LEAVE;
	
	i = net_udp_send_request();

	if (i < 0)
		return(-1);

	sprintf( m[0].text, "%s\n'%s' %s", TXT_NET_WAITING, Netgame.players[i].callsign, TXT_NET_TO_ENTER );

	while (choice > -1)
	{
		timer_update();
		choice=newmenu_do( NULL, TXT_WAIT, 2, m, net_udp_sync_poll, NULL );
	}

	if (Network_status != NETSTAT_PLAYING)
	{
		UDP_sequence_packet me;

		memset(&me, 0, sizeof(UDP_sequence_packet));
		me.type = UPID_QUIT_JOINING;
		memcpy( me.player.callsign, Players[Player_num].callsign, CALLSIGN_LEN+1 );
		me.player.color = PlayerCfg.ShipColor;
		me.player.missilecolor = PlayerCfg.MissileColor;
		net_udp_send_sequence_packet(me, Netgame.players[0].protocol.udp.addr);
		N_players = 0;
		Game_mode = GM_GAME_OVER;
		return(-1);     // they cancelled
	}
	return(0);
}

int net_udp_request_poll( newmenu *menu, d_event *event, void *userdata )
{
	// Polling loop for waiting-for-requests menu

	int i = 0;
	int num_ready = 0;

	if (event->type != EVENT_WINDOW_DRAW)
		return 0;
	
	menu = menu;
	userdata = userdata;
	
	net_udp_listen();
	net_udp_timeout_check(timer_query());

	// With the broadcast delay on, observers are still in the last level.  Don't make them wait for its end.
	check_obs_buffer(timer_query());

	for (i = 0; i < N_players; i++)
	{
		if ((Players[i].connected == CONNECT_PLAYING) || (Players[i].connected == CONNECT_DISCONNECTED))
			num_ready++;
	}

	if (num_ready == N_players) // All players have checked in or are disconnected
	{
		return -2;
	}
	
	return 0;
}

int net_udp_wait_for_requests(void)
{
	// Wait for other players to load the level before we send the sync
	int choice, i;
	newmenu_item m[1];
	
	Network_status = NETSTAT_WAITING;

	m[0].type=NM_TYPE_TEXT; m[0].text = TXT_NET_LEAVE;

	net_udp_flush();

	Players[Player_num].connected = CONNECT_PLAYING;

menu:
	choice = newmenu_do(NULL, TXT_WAIT, 1, m, net_udp_request_poll, NULL);	

	if (choice == -1)
	{
		// User aborted
		choice = nm_messagebox(NULL, 3, TXT_YES, TXT_NO, TXT_START_NOWAIT, TXT_QUITTING_NOW);
		if (choice == 2) {
			N_players = 1;
			return 0;
		}
		if (choice != 0)
			goto menu;
		
		// User confirmed abort
		
		for (i=0; i < N_players; i++) {
			if ((Players[i].connected != CONNECT_DISCONNECTED) && (i != Player_num)) {
				net_udp_dump_player(Netgame.players[i].protocol.udp.addr, player_tokens[i], DUMP_ABORTED);
			}
		}
		return -1;
	}
	else if (choice != -2)
		goto menu;

	return 0;
}

/* Do required syncing after each level, before starting new one */
int
net_udp_level_sync(void)
{
	int result = 0;

	memset(&UDP_MData, 0, sizeof(UDP_mdata_info));
	net_udp_noloss_init_mdata_queue();
	object_sync_numbered = 0;

	net_udp_flush(); // Flush any old packets

	if (N_players == 0)
		result = net_udp_wait_for_sync();
	else if (multi_i_am_master())
	{
		result = net_udp_wait_for_requests();
		if (!result)
			result = net_udp_send_sync();
	}
	else
		result = net_udp_wait_for_sync();

	multi_powcap_count_powerups_in_mine();

	if (result)
	{
		Players[Player_num].connected = CONNECT_DISCONNECTED;

		if (Current_obs_player == Player_num) {
			reset_obs();
		}

		net_udp_send_endlevel_packet();
		if (Game_wind)
			window_close(Game_wind);
		show_menus();
		net_udp_close();
		return -1;
	}
	return(0);
}

int net_udp_do_join_game(ubyte join_as_obs)
{

	if (Netgame.game_status == NETSTAT_ENDLEVEL)
	{
		nm_messagebox(TXT_SORRY, 1, TXT_OK, TXT_NET_GAME_BETWEEN2);
		return 0;
	}

	// Check for valid mission name
	if (!load_mission_by_name(Netgame.mission_name))
	{
		int fetched = 0;
#ifdef USE_AUTODL
		if (!GameArg.MplNoAutoDownload)
		{
			// If it can't get the mission, the player has been told why
			if (!autodl_fetch_mission(Netgame.mission_name, Netgame.mission_sha256))
				return 0;
			fetched = load_mission_by_name(Netgame.mission_name);
		}
#endif
		if (!fetched)
		{
			nm_messagebox(NULL, 1, TXT_OK, TXT_MISSION_NOT_FOUND);
			return 0;
		}
	}

	if (is_D2_OEM)
	{
		if (Netgame.levelnum>8)
		{
			nm_messagebox(NULL, 1, TXT_OK, "This OEM version only supports\nthe first 8 levels!");
			return 0;
		}
	}

	if (is_MAC_SHARE)
	{
		if (Netgame.levelnum > 4)
		{
			nm_messagebox(NULL, 1, TXT_OK, "This SHAREWARE version only supports\nthe first 4 levels!");
			return 0;
		}
	}

	if (Netgame.levelnum == 0 || Netgame.levelnum > Last_level || Netgame.levelnum < Last_secret_level)
	{
		nm_messagebox(NULL, 1, TXT_OK, TXT_NETLEVEL_NMATCH);
		return 0;
	}

	if ( !HoardEquipped() && (Netgame.gamemode == NETGAME_HOARD || Netgame.gamemode == NETGAME_TEAM_HOARD) )
	{
		nm_messagebox(TXT_SORRY, 1, TXT_OK, "HOARD(.ham) not installed. You can't join.");
		return 0;
	}

	Network_status = NETSTAT_BROWSING; // We are looking at a game menu

	switch (net_udp_can_join_netgame(&Netgame, join_as_obs))
	{
		case 0:
			if (Netgame.numplayers == Netgame.max_numplayers)
				nm_messagebox(TXT_SORRY, 1, TXT_OK, TXT_GAME_FULL);
			else
				nm_messagebox(TXT_SORRY, 1, TXT_OK, TXT_IN_PROGRESS);
			return 0;
	}

	// Choice is valid, prepare to join in
	Difficulty_level = Netgame.difficulty;
	if(! join_as_obs) { change_playernum_to(1); }

	net_udp_set_game_mode(Netgame.gamemode, join_as_obs);

	StartNewLevel(Netgame.levelnum);
	
	return 1;     // look ma, we're in a game!!!
}

void net_udp_leave_game()
{
	int nsave, i;

	net_udp_do_frame(1, 1);

	if ((multi_i_am_master()))
	{
		while (Network_sending_extras>1 && Player_joining_extras!=-1)
		{
			timer_update();
			net_udp_send_extras();
		}

		Netgame.numplayers = 0;
		nsave=N_players;
		N_players=0;
		for (i=1; i<nsave; i++ )
		{
			if (Players[i].connected == CONNECT_DISCONNECTED)
				continue;
			net_udp_send_game_info(Netgame.players[i].protocol.udp.addr, UPID_GAME_INFO, 0, 0);
		}
		net_udp_broadcast_game_info(UPID_GAME_INFO_LITE);
		N_players=nsave;
#ifdef USE_TRACKER
		if( Netgame.Tracker )
			udp_tracker_unregister();
#endif
	}

	Players[Player_num].connected = CONNECT_DISCONNECTED;

	if (Current_obs_player == Player_num) {
		reset_obs();
	}

	change_playernum_to(0);
	write_player_file();

	net_udp_flush();
	net_udp_close();
}

void net_udp_flush()
{
	ubyte packet[UPID_MAX_SIZE];
	struct _sockaddr sender_addr; 

	if (UDP_Socket[0] != -1)
		while (udp_receive_packet( 0, packet, UPID_MAX_SIZE, &sender_addr) > 0);

	if (UDP_Socket[1] != -1)
		while (udp_receive_packet( 1, packet, UPID_MAX_SIZE, &sender_addr) > 0);
}

void net_udp_listen()
{
	int size;
	ubyte packet[UPID_MAX_SIZE];
	struct _sockaddr sender_addr;

	if (UDP_Socket[0] != -1)
	{
		size = udp_receive_packet( 0, packet, UPID_MAX_SIZE, &sender_addr );
		while ( size > 0 )	{
			net_udp_process_packet( packet, sender_addr, size, 0 );
			size = udp_receive_packet( 0, packet, UPID_MAX_SIZE, &sender_addr );
		}
	}

	if (UDP_Socket[1] != -1)
	{
		size = udp_receive_packet( 1, packet, UPID_MAX_SIZE, &sender_addr );
		while ( size > 0 )	{
			net_udp_process_packet( packet, sender_addr, size, 0 );
			size = udp_receive_packet( 1, packet, UPID_MAX_SIZE, &sender_addr );
		}
	}
	
#ifdef USE_TRACKER
	if( UDP_Socket[2] != -1 )
	{
		size = udp_receive_packet( 2, packet, UPID_MAX_SIZE, &sender_addr );
		while ( size > 0 )	{
			net_udp_process_packet( packet, sender_addr, size, 0 );
			size = udp_receive_packet( 2, packet, UPID_MAX_SIZE, &sender_addr );
		}
	}
#endif
}

void net_udp_send_data(const ubyte * ptr, int len, int priority )
{
	char check;

	if (Endlevel_sequence)
		return;

	if ((UDP_MData.mbuf_size+len) > UPID_MDATA_MAX_DATA )
	{
		check = ptr[0];
		net_udp_send_mdata(0, timer_query());
		if (UDP_MData.mbuf_size != 0)
			Int3();
		Assert(check == ptr[0]);
		(void)check;
	}

	Assert(UDP_MData.mbuf_size+len <= UPID_MDATA_MAX_DATA);

	memcpy( &UDP_MData.mbuf[UDP_MData.mbuf_size], ptr, len );
	UDP_MData.mbuf_size += len;

	if (priority)
		net_udp_send_mdata((priority==2)?1:0, timer_query());
}

void net_udp_timeout_check(fix64 time)
{
	if (!multi_i_am_master() && is_observer()) { return; }

	int i = 0;
	static fix64 last_timeout_time = 0;
	
	if (time>=last_timeout_time+F1_0)
	{
		// Check for player timeouts
		for (i = 0; i < N_players; i++)
		{
			if ((i != Player_num) && (Players[i].connected != CONNECT_DISCONNECTED))
			{
				if ((Netgame.players[i].LastPacketTime == 0) || (Netgame.players[i].LastPacketTime > time))
				{
					Netgame.players[i].LastPacketTime = time;
				}
				else if ((time - Netgame.players[i].LastPacketTime) > UDP_TIMEOUT)
				{
					if((! Netgame.RetroProtocol) || multi_i_am_master() || i == 0) {
						multi_disconnect_player(i);
					} else if ((time - Netgame.players[i].LastPacketTime) > UDP_TIMEOUT*2) {
						multi_disconnect_player(i);
					} else {
						if(connection_statuses[i].type == CONNT_DIRECT) {
							connection_statuses[i].type = CONNT_PROXY;
							connection_statuses[i].proxy_through = 0;  // Start looking for efficient proxy?
						}
					}
				}
			}
		}
		last_timeout_time = time;
	}
}

void net_udp_do_frame(int force, int listen)
{
	fix64 time = 0;
	static fix64 last_pdata_time = 0, last_mdata_time = 16, last_endlevel_time = 32, last_bcast_time = 48, last_resync_time = 64;

	if (!(Game_mode&GM_NETWORK) || UDP_Socket[0] == -1)
		return;

	time = timer_query();

	if (WaitForRefuseAnswer && time>(RefuseTimeLimit+(F1_0*12)))
		WaitForRefuseAnswer=0;

	// Send positional update either in the regular PPS interval OR if forced AND at least every 66.6ms (nice for firing)
	if ((force && time >= (last_pdata_time+(F1_0/15))) || (time >= (last_pdata_time+(F1_0/Netgame.PacketsPerSec))))
	{
		last_pdata_time = time;
		net_udp_send_pdata();
	}
	
	if (force || (time >= (last_mdata_time+(F1_0/10))))
	{
		last_mdata_time = time;
		multi_send_robot_frame(0);
		net_udp_send_mdata(0, time);
	}

	net_udp_noloss_process_queue(time);

	if (VerifyPlayerJoined!=-1 && time >= last_resync_time+F1_0)
	{
		last_resync_time = time;
		net_udp_resend_sync_due_to_packet_loss(); // This will resend to UDP_sync_player
	}

	// The scores screen lives on these (they also keep everyone from timing out there). A level ends with the reactor
	// destroyed, but for a mission switch, which ends it as it stands
	if ((time>=last_endlevel_time+F1_0) && (Control_center_destroyed || mswitch_ending()))
	{
		last_endlevel_time = time;
		net_udp_send_endlevel_packet();
	}

	// broadcast lite_info every 10 seconds
	if (multi_i_am_master() && time>=last_bcast_time+(F1_0*10))
	{
		last_bcast_time = time;
		net_udp_broadcast_game_info(UPID_GAME_INFO_LITE);
	}

#ifdef USE_TRACKER
	// If we use the tracker, tell the tracker about us every 10 seconds
	if( Netgame.Tracker )
	{
		// Static variable... the last time we sent to the tracker
		static fix64 iLastQuery = 0;
		static int iAttempts = 0;
		fix64 iNow = timer_query();
		
		// Set the last query to now if we must
		if( iLastQuery == 0 )
			iLastQuery = iNow;
		
		// Test it
		if( iTrackerVerified == 0 && iNow >= iLastQuery + ( F1_0 * 3 ) )
		{
			// Update it
			iLastQuery = iNow;
			iAttempts++;
		}
		
		// Have we had all our attempts?
		if( iTrackerVerified == 0 && iAttempts > 3 )
		{
			// Turn off tracker
			Netgame.Tracker = 0;
			
			// Reset the static variables for next time
			iLastQuery = 0;
			iAttempts = 0;
			
			// Warn
			nm_messagebox( TXT_WARNING, 1, TXT_OK, "No response from tracker!\nPossible causes:\nTracker is down\nYour port is likely not open!\n\nTracker: %s\nGame port: %s", GameArg.MplTrackerAddr, UDP_MyPort );
		}
	}
#endif

	if(Netgame.RetroProtocol) {
		net_udp_p2p_ping_frame(time); 
	} else {
		net_udp_ping_frame(time);
	}

	clean_pdata(time); 

	check_observers(time);
	check_obs_buffer(time);

	if (listen)
	{
		net_udp_timeout_check(time);
		net_udp_listen();
		if (Network_send_objects)
			net_udp_send_objects();
		if (Network_sending_extras && VerifyPlayerJoined==-1)
			net_udp_send_extras();
	}

	udp_traffic_stat();
}

/* CODE FOR PACKET LOSS PREVENTION - START */
/*
 * Adds a packet to our queue. Should be called when an IMPORTANT mdata packet is created.
 * player_ack is an array which should contain 0 for each player that needs to send an ACK signal.
 */
void net_udp_noloss_add_queue_pkt(uint32_t pkt_num, fix64 time, ubyte *data, ushort data_size, ubyte pnum, ubyte player_ack[MAX_PLAYERS])
{
	int i, found = 0;

	if (!(Game_mode&GM_NETWORK) || UDP_Socket[0] == -1)
		return;

	if (!Netgame.PacketLossPrevention)
		return;

	for (i = 0; i < UDP_MDATA_STOR_QUEUE_SIZE; i++) // look for unused or oldest slot
	{
		if (UDP_mdata_queue[i].used)
		{
			if (UDP_mdata_queue[i].pkt_initial_timestamp > UDP_mdata_queue[found].pkt_initial_timestamp)
				found = i;
		}
		else
		{
			found = i;
			break;
		}
	}

	if (UDP_mdata_queue[found].used) // seems the slot we found is used (list is full) so screw  those who still need ack's.
	{
		con_printf(CON_VERBOSE, "P#%i: MData store list is full!\n", Player_num);
		if (multi_i_am_master())
		{
			for ( i=1; i<N_players; i++ )
				if (UDP_mdata_queue[found].player_ack[i] == 0)
					net_udp_dump_player(Netgame.players[i].protocol.udp.addr, player_tokens[i], DUMP_PKTTIMEOUT);
		}
		else
		{
			Netgame.PacketLossPrevention = 0; // Disable PLP - otherwise we get stuck in an infinite loop here. NOTE: We could as well clean the whole queue to continue protect our disconnect signal bit it's not that important - we just wanna leave.
			if (Network_status==NETSTAT_PLAYING)
				multi_leave_game();
			if (Game_wind)
				window_set_visible(Game_wind, 0);
			nm_messagebox(NULL, 1, TXT_OK, "You left the game. You failed\nsending important packets.\nSorry.");
			if (Game_wind)
				window_set_visible(Game_wind, 1);
			multi_quit_game = 1;
			game_leave_menus();
			multi_reset_stuff();
		}
	}

	con_printf(CON_VERBOSE, "P#%i: Adding MData pkt_num %i, type %i from P#%i to MData store list\n", Player_num, pkt_num, data[0], pnum);
	UDP_mdata_queue[found].used = 1;
	UDP_mdata_queue[found].pkt_initial_timestamp = time;
	for (i = 0; i < MAX_PLAYERS; i++)
		UDP_mdata_queue[found].pkt_timestamp[i] = time;
	UDP_mdata_queue[found].pkt_num = pkt_num;
	UDP_mdata_queue[found].Player_num = pnum;
	memcpy( &UDP_mdata_queue[found].player_ack, player_ack, sizeof(ubyte)*MAX_PLAYERS); 
	memcpy( &UDP_mdata_queue[found].data, data, sizeof(char)*data_size );
	UDP_mdata_queue[found].data_size = data_size;
}

void net_udp_noloss_obs_add_queue_pkt(uint32_t pkt_num, fix64 time, ubyte* data, ushort data_size, ubyte pnum, ubyte observer_ack[MAX_OBSERVERS])
{
	int i, found = 0;

	if (!(Game_mode & GM_NETWORK) || UDP_Socket[0] == -1)
		return;

	if (!Netgame.PacketLossPrevention)
		return;

	for (i = 0; i < UDP_MDATA_STOR_QUEUE_SIZE; i++) // look for unused or oldest slot
	{
		if (UDP_mdata_obs_queue[i].used)
		{
			if (UDP_mdata_obs_queue[i].pkt_initial_timestamp > UDP_mdata_obs_queue[found].pkt_initial_timestamp)
				found = i;
		}
		else
		{
			found = i;
			break;
		}
	}

	if (UDP_mdata_obs_queue[found].used) // seems the slot we found is used (list is full) so screw  those who still need ack's.
	{
		con_printf(CON_VERBOSE, "P#%i: MData store list is full!\n", Player_num);
		if (multi_i_am_master())
		{
			for (i = 1; i < Netgame.max_numobservers; i++)
				if (UDP_mdata_obs_queue[found].observer_ack[i] == 0)
					net_udp_dump_player(Netgame.observers[i].protocol.udp.addr, 0, DUMP_PKTTIMEOUT);
		}
		else
		{
			Netgame.PacketLossPrevention = 0; // Disable PLP - otherwise we get stuck in an infinite loop here. NOTE: We could as well clean the whole queue to continue protect our disconnect signal bit it's not that important - we just wanna leave.
			if (Network_status == NETSTAT_PLAYING)
				multi_leave_game();
			if (Game_wind)
				window_set_visible(Game_wind, 0);
			nm_messagebox(NULL, 1, TXT_OK, "You left the game. You failed\nsending important packets (queue full).\nSorry.");
			if (Game_wind)
				window_set_visible(Game_wind, 1);
			multi_quit_game = 1;
			game_leave_menus();
			multi_reset_stuff();
		}
	}

	con_printf(CON_VERBOSE, "Observer: Adding MData pkt_num %i, type %i from P#%i to MData store list\n", pkt_num, data[0], pnum);
	UDP_mdata_obs_queue[found].used = 1;
	UDP_mdata_obs_queue[found].pkt_initial_timestamp = time;
	for (i = 0; i < MAX_PLAYERS; i++)
		UDP_mdata_obs_queue[found].pkt_timestamp[i] = time;
	UDP_mdata_obs_queue[found].pkt_num = pkt_num;
	UDP_mdata_obs_queue[found].Player_num = pnum;
	memcpy(&UDP_mdata_obs_queue[found].observer_ack, observer_ack, sizeof(ubyte) * MAX_OBSERVERS);
	memcpy(&UDP_mdata_obs_queue[found].data, data, sizeof(char) * data_size);
	UDP_mdata_obs_queue[found].data_size = data_size;
}

/*
 * We have received a MDATA packet. Send ACK response to sender!
 * Also check in our UDP_mdata_got list, if we got this packet already. If yes, return 0 so do not process it!
 */
int net_udp_noloss_validate_mdata(uint32_t pkt_num, ubyte sender_pnum, struct _sockaddr sender_addr)
{
	ubyte buf[7];
	int i = 0, len = 0;

	// Check if this comes from a valid IP
	/*
	if (multi_i_am_master())
	{
		if (memcmp((struct _sockaddr *)&sender_addr, (struct _sockaddr *)&Netgame.players[sender_pnum].protocol.udp.addr, sizeof(struct _sockaddr)))
			return 0;
	}
	else
	{
		if (memcmp((struct _sockaddr *)&sender_addr, (struct _sockaddr *)&Netgame.players[0].protocol.udp.addr, sizeof(struct _sockaddr)))
			return 0;
	}
	*/
	con_printf(CON_VERBOSE, "P#%i: Sending MData ACK for pkt %i - pnum %i\n",Player_num, pkt_num, sender_pnum);
	memset(&buf,0,sizeof(buf));
	buf[len] = UPID_MDATA_ACK;													len++;
	buf[len] = Player_num;														len++;
	buf[len] = sender_pnum;														len++;
	PUT_INTEL_INT(buf + len, pkt_num);											len += 4;
	dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&sender_addr, sizeof(struct _sockaddr));
	
	for (i = 0; i < UDP_MDATA_STOR_QUEUE_SIZE; i++)
	{
		if (pkt_num == UDP_mdata_got[sender_pnum].pkt_num[i])
			return 0; // we got this packet already
	}
	UDP_mdata_got[sender_pnum].cur_slot++;
	if (UDP_mdata_got[sender_pnum].cur_slot >= UDP_MDATA_STOR_QUEUE_SIZE)
		UDP_mdata_got[sender_pnum].cur_slot = 0;
	UDP_mdata_got[sender_pnum].pkt_num[UDP_mdata_got[sender_pnum].cur_slot] = pkt_num;
	return 1;
}

/* We got an ACK by a player. Set this player slot to positive! */
void net_udp_noloss_got_ack(ubyte *data, int data_len, struct _sockaddr sender_addr)
{
	int i = 0, len = 0;
	uint32_t pkt_num = 0;
	ubyte sender_pnum = 0, dest_pnum = 0;

	if (data_len != 7)
		return;

																				len++;
	sender_pnum = data[len];													len++;
	dest_pnum = data[len];														len++;
	pkt_num = GET_INTEL_INT(&data[len]);										len += 4;

	if (sender_pnum >= MAX_PLAYERS)
		return;

	if (Netgame.max_numobservers > 0 && sender_pnum == OBSERVER_PLAYER_ID) {
		for (i = 0; i < UDP_MDATA_STOR_QUEUE_SIZE; i++)
		{
			if ((pkt_num == UDP_mdata_obs_queue[i].pkt_num) && (dest_pnum == UDP_mdata_obs_queue[i].Player_num))
			{
				int obsnum = -1;
				for (int j = 0; j < Netgame.max_numobservers; j++) {
					if (!memcmp(&Netgame.observers[j].protocol.udp.addr, &sender_addr, sizeof(struct _sockaddr))) {
						obsnum = j;
						break;
					}
				}
				if (obsnum == -1) {
					return;
				}

				con_printf(CON_VERBOSE, "P#%i: Got MData ACK for pkt_num %i from observer %i for pnum %i\n", Player_num, pkt_num, obsnum, dest_pnum);
				UDP_mdata_obs_queue[i].observer_ack[obsnum] = 1;
				break;
			}
		}
	}
	else {
		for (i = 0; i < UDP_MDATA_STOR_QUEUE_SIZE; i++)
		{
			if ((pkt_num == UDP_mdata_queue[i].pkt_num) && (dest_pnum == UDP_mdata_queue[i].Player_num))
			{
				con_printf(CON_VERBOSE, "P#%i: Got MData ACK for pkt_num %i from pnum %i for pnum %i\n", Player_num, pkt_num, sender_pnum, dest_pnum);
				UDP_mdata_queue[i].player_ack[sender_pnum] = 1;
				break;
			}
		}
	}
}

/* Init/Free the queue. Call at start and end of a game or level. */
void net_udp_noloss_init_mdata_queue(void)
{
	con_printf(CON_VERBOSE, "P#%i: Clearing MData store/GOT list\n",Player_num);
	memset(&UDP_mdata_queue,0,sizeof(UDP_mdata_store)*UDP_MDATA_STOR_QUEUE_SIZE);
	memset(&UDP_mdata_obs_queue, 0, sizeof(UDP_mdata_obs_store) * UDP_MDATA_STOR_QUEUE_SIZE);
	memset(&UDP_mdata_got,0,sizeof(UDP_mdata_recv)*MAX_PLAYERS);
}

/* Reset the trace list for given player when (dis)connect happens */
void net_udp_noloss_clear_mdata_got(ubyte player_num)
{
	con_printf(CON_VERBOSE, "P#%i: Clearing GOT list for %i\n",Player_num, player_num);
	memset(&UDP_mdata_got[player_num].pkt_num,0,sizeof(uint32_t)*UDP_MDATA_STOR_QUEUE_SIZE);
	UDP_mdata_got[player_num].cur_slot = 0;
}

/*
 * The main queue-process function.
 * Check if we can remove a packet from queue, and check if there are packets in queue which we need to re-send
 */
void net_udp_noloss_process_queue(fix64 time)
{
	int queuec = 0, plc = 0, total_len = 0;

	if (!(Game_mode&GM_NETWORK) || UDP_Socket[0] == -1)
		return;

	if (!Netgame.PacketLossPrevention)
		return;

	for (queuec = 0; queuec < UDP_MDATA_STOR_QUEUE_SIZE; queuec++)
	{
		int needack = 0;
		
		if (!UDP_mdata_queue[queuec].used)
			continue;

		// Check if at least one connected player has not ACK'd the packet
		for (plc = 0; plc < MAX_PLAYERS; plc++)
		{
			// If player is not playing anymore, we can remove him from list. Also remove *me* (even if that should have been done already). Also make sure Clients do not send to anyone else than Host
			if ((Players[plc].connected != CONNECT_PLAYING || plc == Player_num) || (!multi_i_am_master() && plc > 0))
				UDP_mdata_queue[queuec].player_ack[plc] = 1;

			if (!UDP_mdata_queue[queuec].player_ack[plc])
			{
				// Resend if enough time has passed.
				if (UDP_mdata_queue[queuec].pkt_timestamp[plc] + (F1_0/3) <= time)
				{
					ubyte buf[sizeof(UDP_mdata_info)];
					int len = 0;
					
					con_printf(CON_VERBOSE, "P#%i: Resending pkt_num %i from pnum %i to pnum %i\n",Player_num, UDP_mdata_queue[queuec].pkt_num, UDP_mdata_queue[queuec].Player_num, plc);
					
					UDP_mdata_queue[queuec].pkt_timestamp[plc] = time;
					memset(&buf, 0, sizeof(UDP_mdata_info));
					
					// Prepare the packet and send it
					buf[len] = UPID_MDATA_PNEEDACK;													len++;
					PUT_INTEL_INT(buf + len, netgame_token); 	len += 4; 
					buf[len] = UDP_mdata_queue[queuec].Player_num;								len++;
					PUT_INTEL_INT(buf + len, UDP_mdata_queue[queuec].pkt_num);					len += 4;
					memcpy(&buf[len], UDP_mdata_queue[queuec].data, sizeof(char)*UDP_mdata_queue[queuec].data_size);
																								len += UDP_mdata_queue[queuec].data_size;
					dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[plc].protocol.udp.addr, sizeof(struct _sockaddr));
					total_len += len;
				}
				needack++;
			}
		}

		// Check if we can remove that packet due to to it had no resend's or Timeout
		if (needack==0 || (UDP_mdata_queue[queuec].pkt_initial_timestamp + UDP_TIMEOUT <= time))
		{
			if (needack) // packet timed out but still not all have ack'd. SCREW THEM NOW!
			{
				if (multi_i_am_master())
				{
					for ( plc=1; plc<N_players; plc++ )
						if (UDP_mdata_queue[queuec].player_ack[plc] == 0)
							net_udp_dump_player(Netgame.players[plc].protocol.udp.addr, player_tokens[plc], DUMP_PKTTIMEOUT);
				}
				else
				{
					Netgame.PacketLossPrevention = 0; // Disable PLP - otherwise we get stuck in an infinite loop here. NOTE: We could as well clean the whole queue to continue protect our disconnect signal bit it's not that important - we just wanna leave.
					if (Network_status==NETSTAT_PLAYING)
						multi_leave_game();
					if (Game_wind)
						window_set_visible(Game_wind, 0);
					nm_messagebox(NULL, 1, TXT_OK, "You left the game. You failed\nsending important packets (no ack).\nSorry.");
					if (Game_wind)
						window_set_visible(Game_wind, 1);
					multi_quit_game = 1;
					game_leave_menus();
					multi_reset_stuff();
				}
			}
			con_printf(CON_VERBOSE, "P#%i: Removing stored pkt_num %i - missing ACKs: %i\n",Player_num, UDP_mdata_queue[queuec].pkt_num, needack);
			memset(&UDP_mdata_queue[queuec],0,sizeof(UDP_mdata_store));
		}

		// Send up to half our max packet size
		if (total_len >= (UPID_MAX_SIZE/2))
			break;
	}

	for (queuec = 0; queuec < UDP_MDATA_STOR_QUEUE_SIZE; queuec++)
	{
		int needack = 0;

		if (!UDP_mdata_obs_queue[queuec].used)
			continue;

		// Check if at least one connected observer has not ACK'd the packet
		for (plc = 0; plc < Netgame.max_numobservers; plc++)
		{
			// If observer is not connected anymore, we can remove him from list.
			if (Netgame.observers[plc].connected == 0)
				UDP_mdata_obs_queue[queuec].observer_ack[plc] = 1;

			if (!UDP_mdata_obs_queue[queuec].observer_ack[plc])
			{
				// Resend if enough time has passed.
				if (UDP_mdata_obs_queue[queuec].pkt_timestamp[plc] + (F1_0 / 3) <= time)
				{
					ubyte buf[sizeof(UDP_mdata_info)];
					int len = 0;

					con_printf(CON_VERBOSE, "P#%i: Resending pkt_num %i from pnum %i to observer %i\n", Player_num, UDP_mdata_queue[queuec].pkt_num, UDP_mdata_queue[queuec].Player_num, plc);

					UDP_mdata_obs_queue[queuec].pkt_timestamp[plc] = time;
					memset(&buf, 0, sizeof(UDP_mdata_info));

					// Prepare the packet and send it
					buf[len] = UPID_MDATA_PNEEDACK;													len++;
					PUT_INTEL_INT(buf + len, netgame_token); 	len += 4;
					buf[len] = UDP_mdata_obs_queue[queuec].Player_num;								len++;
					PUT_INTEL_INT(buf + len, UDP_mdata_obs_queue[queuec].pkt_num);					len += 4;
					memcpy(&buf[len], UDP_mdata_obs_queue[queuec].data, sizeof(char) * UDP_mdata_obs_queue[queuec].data_size);
					len += UDP_mdata_obs_queue[queuec].data_size;
					dxx_sendto(UDP_Socket[0], buf, len, 0, (struct sockaddr*) & Netgame.observers[plc].protocol.udp.addr, sizeof(struct _sockaddr));
					total_len += len;
				}
				needack++;
			}
		}

		// Check if we can remove that packet due to to it had no resend's or Timeout
		if (needack == 0 || (UDP_mdata_obs_queue[queuec].pkt_initial_timestamp + UDP_TIMEOUT <= time))
		{
			if (needack) // packet timed out but still not all have ack'd. SCREW THEM NOW!
			{
				if (multi_i_am_master())
				{
					for (plc = 0; plc < Netgame.max_numobservers; plc++)
						if (UDP_mdata_obs_queue[queuec].observer_ack[plc] == 0)
							net_udp_dump_player(Netgame.observers[plc].protocol.udp.addr, 0, DUMP_PKTTIMEOUT);
				}
				else
				{
					Netgame.PacketLossPrevention = 0; // Disable PLP - otherwise we get stuck in an infinite loop here. NOTE: We could as well clean the whole queue to continue protect our disconnect signal bit it's not that important - we just wanna leave.
					if (Network_status == NETSTAT_PLAYING)
						multi_leave_game();
					if (Game_wind)
						window_set_visible(Game_wind, 0);
					nm_messagebox(NULL, 1, TXT_OK, "You left the game. You failed\nsending important packets (no ack).\nSorry.");
					if (Game_wind)
						window_set_visible(Game_wind, 1);
					multi_quit_game = 1;
					game_leave_menus();
					multi_reset_stuff();
				}
			}
			con_printf(CON_VERBOSE, "P#%i: Removing stored pkt_num %i - missing ACKs: %i\n", Player_num, UDP_mdata_obs_queue[queuec].pkt_num, needack);
			memset(&UDP_mdata_obs_queue[queuec], 0, sizeof(UDP_mdata_obs_store));
		}

		// Send up to half our max packet size
		if (total_len >= (UPID_MAX_SIZE / 2))
			break;
	}
}
/* CODE FOR PACKET LOSS PREVENTION - END */

void net_udp_send_mdata_direct(ubyte *data, int data_len, int pnum, int needack)
{
	ubyte buf[sizeof(UDP_mdata_info)];
	ubyte pack[MAX_PLAYERS];
	int len = 0;
	
	if (!(Game_mode&GM_NETWORK) || UDP_Socket[0] == -1)
		return;

	if (!(data_len > 0))
		return;

	//if (!multi_i_am_master() && pnum != 0)
	//	Error("Client sent direct data to non-Host in net_udp_send_mdata_direct()!\n");

	if (!Netgame.PacketLossPrevention)
		needack = 0;

	memset(&buf, 0, sizeof(UDP_mdata_info));
	memset(&pack, 1, sizeof(ubyte)*MAX_PLAYERS);

	pack[pnum] = 0;

	if (needack)
		buf[len] = UPID_MDATA_PNEEDACK;
	else if (data[0] == MULTI_OBS_MESSAGE)
		buf[len] = UPID_OBSDATA;
	else
		buf[len] = UPID_MDATA_PNORM;
																				len++;
	PUT_INTEL_INT(buf + len, netgame_token);									len += 4; 
	buf[len] = Player_num;														len++;
	if (needack)
	{
		UDP_MData.pkt_num++;
		Assert(UDP_MDATA_STOR_QUEUE_SIZE*100 < INT_MAX);
		if (UDP_MData.pkt_num > UDP_MDATA_STOR_QUEUE_SIZE*100) // roll over at some point
			UDP_MData.pkt_num = 0;
		PUT_INTEL_INT(buf + len, UDP_MData.pkt_num);							len += 4;
	}
	memcpy(&buf[len], data, sizeof(char)*data_len);								len += data_len;

	if (pnum == Player_num && multi_i_am_master())
		forward_to_observers(buf, len, needack); 
	else
		dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[pnum].protocol.udp.addr, sizeof(struct _sockaddr));

	if (needack)
		net_udp_noloss_add_queue_pkt(UDP_MData.pkt_num, timer_query(), data, data_len, Player_num, pack);
}

void net_udp_send_mdata(int needack, fix64 time)
{
	ubyte buf[sizeof(UDP_mdata_info)];
	ubyte pack[MAX_PLAYERS];
	int len = 0, i = 0;
	
	if (!(Game_mode&GM_NETWORK) || UDP_Socket[0] == -1)
		return;

	if (!(UDP_MData.mbuf_size > 0))
		return;

	if (!Netgame.PacketLossPrevention)
		needack = 0;

	memset(&buf, 0, sizeof(UDP_mdata_info));
	memset(&pack, 1, sizeof(ubyte)*MAX_PLAYERS);

	if (needack)
		buf[len] = UPID_MDATA_PNEEDACK;
	else
		buf[len] = UPID_MDATA_PNORM;
																				len++;
	PUT_INTEL_INT(buf + len, netgame_token);									len += 4; 
	buf[len] = Player_num;														len++;
	if (needack)
	{
		UDP_MData.pkt_num++;
		PUT_INTEL_INT(buf + len, UDP_MData.pkt_num);							len += 4;
	}
	memcpy(buf + len, UDP_MData.mbuf, sizeof(char)*UDP_MData.mbuf_size);		len += UDP_MData.mbuf_size;

	if(Netgame.RetroProtocol && ! needack) {
		for (i = 0; i < MAX_PLAYERS; i++) {
			if (Players[i].connected == CONNECT_PLAYING && i != Player_num)
			{
				net_udp_send_to_player(buf, len, i); 
				//dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));
				pack[i] = 0;
			}
		}

		if(multi_i_am_master()) {
			forward_to_observers(buf, len, needack);
		}
	} else {
		if (multi_i_am_master())
		{
			for (i = 1; i < MAX_PLAYERS; i++)
			{
				if (Players[i].connected == CONNECT_PLAYING)
				{
					dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));
					pack[i] = 0;
				}
			}

			if(Netgame.RetroProtocol) {
				forward_to_observers(buf, len, needack);
			}
		}
		else
		{
			dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[0].protocol.udp.addr, sizeof(struct _sockaddr));
			pack[0] = 0;
		}
	}

	if (needack)
		net_udp_noloss_add_queue_pkt(UDP_MData.pkt_num, time, UDP_MData.mbuf, UDP_MData.mbuf_size, Player_num, pack);

	// Clear UDP_MData except pkt_num. That one must not be deleted so we can clearly keep track of important packets.
	UDP_MData.type = 0;
	UDP_MData.Player_num = 0;
	UDP_MData.mbuf_size = 0;
	memset(&UDP_MData.mbuf, 0, sizeof(ubyte)*UPID_MDATA_BUF_SIZE);
}

void net_udp_process_mdata (ubyte *data, int data_len, struct _sockaddr sender_addr, int needack)
{
	int pnum = data[5], dataoffset = (needack?10:6);

	// Check if packet might be bogus
	if ((pnum >= MAX_PLAYERS) || (data_len < dataoffset) || (data_len > sizeof(UDP_mdata_info)))
		return;

	// Check if it came from valid IP
	if (Netgame.RetroProtocol) {
		// For Retro Protocol, all we care about is that the sender's IP is from any player.
		if (!is_any_player_ip(sender_addr)) {
			if (!multi_i_am_master() || Netgame.max_numobservers == 0 || pnum != OBSERVER_PLAYER_ID || !is_observer_ip(sender_addr)) {
				drop_rx_packet(data, "not received from any player ip");
				return;
			}
		}
	} else {
		if (multi_i_am_master())
		{
			if (! is_player_ip(sender_addr, pnum))
			{
				if (Netgame.max_numobservers == 0 || pnum != OBSERVER_PLAYER_ID || !is_observer_ip(sender_addr))
				{
					drop_rx_packet(data, "not received from player ip");
					return;
				}
			}
		}
		else
		{
			if (!is_master_ip(sender_addr))
			{
				drop_rx_packet(data, "not received from master ip");
				return;
			}
		}
	}

	// Add needack packet and check for possible redundancy
	if (needack)
	{
		if (!net_udp_noloss_validate_mdata(GET_INTEL_SHORT(&data[6]), pnum, sender_addr))
			return;
	}

	if(Netgame.RetroProtocol && ! needack) {
	} else {
		// send this to everyone else (if master)
		if (multi_i_am_master())
		{
			ubyte pack[MAX_PLAYERS];
			int i = 0;

			memset(&pack, 1, sizeof(ubyte)*MAX_PLAYERS);
			
			for (i = 1; i < MAX_PLAYERS; i++)
			{
				if ((i != pnum) && Players[i].connected == CONNECT_PLAYING)
				{
					dxx_sendto (UDP_Socket[0], data, data_len, 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));
					pack[i] = 0;
				}
			}

			if (needack && N_players > 2)
			{
				net_udp_noloss_add_queue_pkt(GET_INTEL_SHORT(&data[6]), timer_query(), data+dataoffset, data_len-dataoffset, pnum, pack);
			}
		}
	}

	// Check if we are in correct state to process the packet
	if (!((Network_status == NETSTAT_PLAYING)||(Network_status == NETSTAT_ENDLEVEL) || Network_status==NETSTAT_WAITING))
		return;

	// Process
	if (Endlevel_sequence || (Network_status == NETSTAT_ENDLEVEL))
	{
		int old_Endlevel_sequence = Endlevel_sequence;
		Endlevel_sequence = 1;
		multi_process_bigdata(data+dataoffset, data_len-dataoffset);
		Endlevel_sequence = old_Endlevel_sequence;
		return;
	}

	multi_process_bigdata(data+dataoffset, data_len-dataoffset );
}

void net_udp_process_obs_data(ubyte* data, int data_len, struct _sockaddr sender_addr)
{
	if (!Netgame.RetroProtocol) {
		return;
	}

	int pnum = data[5], dataoffset = 6;

	// Check if packet might be bogus
	if ((pnum >= MAX_PLAYERS) || (data_len < dataoffset) || (data_len > sizeof(UDP_mdata_info)))
		return;

	// If we are a non-master player, this is a bad packet
	if (!is_observer()) {
		drop_rx_packet(data, "received by non-observer");
		return;
	}

	// Check if it came from valid IP
	if (!is_player_ip(sender_addr, 0) && !is_observer_ip(sender_addr)) {
		drop_rx_packet(data, "not received from master or observer ip");
		return;
	}

	// Check if we are in correct state to process the packet
	if (!((Network_status == NETSTAT_PLAYING) || (Network_status == NETSTAT_ENDLEVEL) || Network_status == NETSTAT_WAITING))
		return;

	// Process
	if (Endlevel_sequence || (Network_status == NETSTAT_ENDLEVEL))
	{
		int old_Endlevel_sequence = Endlevel_sequence;
		Endlevel_sequence = 1;
		multi_process_bigdata(data + dataoffset, data_len - dataoffset);
		Endlevel_sequence = old_Endlevel_sequence;
		return;
	}

	multi_process_bigdata(data + dataoffset, data_len - dataoffset);
}

// Would like observer info packets to avoid delay, but as mdata they're indistinguishable from things
// we really do want to delay.  The options are deep packet inspection (difficult with mdata) and sending these
// things in one packet, or building an mdata_nodelay packet which needs to snuggle in with the needack infrastructure
// For now, I'm accepting the glitch that observer info is outdated for observers by broadcast_delay
// It isn't outdated for players, which is the main thing.
void forward_to_observers(ubyte *data, int data_len, int needack) {
	if(Netgame.max_numobservers == 0) { return; }

	if(Netgame.obs_delay) {
		add_message_to_obs_buffer(data, data_len, needack);
	} else {
		forward_to_observers_nodelay(data, data_len, needack);
	}
}

void add_message_to_obs_buffer(ubyte *data, int data_len, int needack) {
	//con_printf(CON_NORMAL, "Queueing obs message; next: %d, cur: %d, max: %d\n", next_obs_msg_to_send, cur_obs_msg, MAX_OBS_MESSAGES); 
	if(observer_data_buffer == 0) {
		observer_data_buffer = d_malloc(MAX_OBS_MESSAGES*MAX_MESSAGE_SIZE); 
		next_obs_msg_to_send = cur_obs_msg = 0; 
	}

	if( (next_obs_msg_to_send == cur_obs_msg + 1) ||
		((next_obs_msg_to_send == 0) && (cur_obs_msg == MAX_OBS_MESSAGES -1)) )  {
		con_printf(CON_URGENT, "Observer message queue full!  Message dropped.\n"); 
		return;
	}

	// Find a spot for the message.  If it would run past the end of the buffer, go back to the start.
	// Don't do that if the next message to send is still ahead of us near the end: a large message can
	// run past both it and the end of the buffer.  With bufslot back at 0, the check below would miss
	// that, and we'd overwrite the unsent messages at the start.
	int bufslot = observer_message_offsets[cur_obs_msg] + observer_message_lengths[cur_obs_msg];
	if(bufslot + data_len >= MAX_OBS_MESSAGES * MAX_MESSAGE_SIZE &&
		observer_message_offsets[cur_obs_msg] >= observer_message_offsets[next_obs_msg_to_send]) {
		bufslot = 0;
	}

	if( 
		// Come up on it from behind
		((observer_message_offsets[cur_obs_msg] < observer_message_offsets[next_obs_msg_to_send]) ||

		// Hit it during wraparound
		(bufslot == 0 && observer_message_offsets[cur_obs_msg] != 0))

		 &&
		(bufslot + data_len >= observer_message_offsets[next_obs_msg_to_send])
		
	  ) {
		con_printf(CON_URGENT, "Observer message queue out of space!  Message dropped.\n"); 
		return;
	}

	cur_obs_msg++; 
	if(cur_obs_msg >= MAX_OBS_MESSAGES) {
		cur_obs_msg = 0; 
	}
	memcpy(observer_data_buffer + bufslot, data, data_len);
	observer_message_offsets[cur_obs_msg] = bufslot;
	observer_message_lengths[cur_obs_msg] = data_len;
	observer_message_needack[cur_obs_msg] = needack;
	observer_message_timestamps[cur_obs_msg] = timer_query();

	//con_printf(CON_NORMAL, "Put message length %d in slot %d, buffer offset %d\n", data_len, cur_obs_msg, bufslot); 
}

void check_obs_buffer(fix64 now) {
	if (! multi_i_am_master()) { return; }

	//con_printf(CON_NORMAL, "Checking obs buffer; %d != %d && %f < %f\n", next_obs_msg_to_send, cur_obs_msg, (double)(observer_message_timestamps[next_obs_msg_to_send])/(double)(F1_0), (double)(now - OBSERVER_DELAY*F1_0)/(double)(F1_0)) ;

	while( (next_obs_msg_to_send != cur_obs_msg) &&
		   (observer_message_timestamps[next_obs_msg_to_send] < now - OBSERVER_DELAY*F1_0)) {

		forward_to_observers_nodelay(observer_data_buffer + observer_message_offsets[next_obs_msg_to_send], 
			observer_message_lengths[next_obs_msg_to_send], observer_message_needack[next_obs_msg_to_send]);

	    next_obs_msg_to_send++;

	    if(next_obs_msg_to_send >= MAX_OBS_MESSAGES) {
	    	next_obs_msg_to_send = 0; 
	    }

	    //con_printf(CON_NORMAL, "Sent obs message; next: %d, cur: %d, max: %d\n", next_obs_msg_to_send, cur_obs_msg, MAX_OBS_MESSAGES); 
	
	}
}

void forward_to_observers_nodelay(ubyte* data, int data_len, int needack) {
	if (multi_i_am_master()) {
		ubyte pack[MAX_OBSERVERS];
		for (int i = 0; i < Netgame.max_numobservers; i++) {
			if (Netgame.observers[i].connected) {
				dxx_sendto (UDP_Socket[0], data, data_len, 0, (struct sockaddr *)&Netgame.observers[i].protocol.udp.addr, sizeof(struct _sockaddr));
				pack[i] = 1;
			}
		}
	}
}

void net_udp_send_pdata()
{
	if(is_observer()) { return; }

	ubyte buf[UPID_PDATA_U_SIZE];
	int len = 0, i = 0;

	if (!(Game_mode&GM_NETWORK) || UDP_Socket[0] == -1)
		return;
	if (Players[Player_num].connected != CONNECT_PLAYING)
		return;

	current_pdata = (current_pdata + 1) % MAX_LOSS_BUFFER; 

	memset(&buf, 0, sizeof(UDP_frame_info));
	
	buf[len] = UPID_PDATA;										len++;
	PUT_INTEL_INT(buf + len, netgame_token);					len += 4; 
	buf[len] = Player_num;										len++;
	buf[len] = Players[Player_num].connected;							len++;

	if(Netgame.RetroProtocol) 
	{
		object* player = Objects+Players[Player_num].objnum;

		PUT_INTEL_INT(buf + len, player->orient.rvec.x); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.rvec.y); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.rvec.z); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.uvec.x); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.uvec.y); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.uvec.z); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.fvec.x); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.fvec.y); 	len += 4; 
		PUT_INTEL_INT(buf + len, player->orient.fvec.z); 	len += 4; 		
		PUT_INTEL_INT(buf+len, player->pos.x);					len += 4;
		PUT_INTEL_INT(buf+len, player->pos.y);					len += 4;
		PUT_INTEL_INT(buf+len, player->pos.z);					len += 4;
		PUT_INTEL_INT(buf+len, player->mtype.phys_info.velocity.x);					len += 4;
		PUT_INTEL_INT(buf+len, player->mtype.phys_info.velocity.y);					len += 4;
		PUT_INTEL_INT(buf+len, player->mtype.phys_info.velocity.z);					len += 4;
		PUT_INTEL_INT(buf+len, player->mtype.phys_info.rotvel.x);				len += 4;
		PUT_INTEL_INT(buf+len, player->mtype.phys_info.rotvel.y);				len += 4;
		PUT_INTEL_INT(buf+len, player->mtype.phys_info.rotvel.z);				len += 4; 		
		buf[len] = current_pdata; len++;

	} else if (Netgame.ShortPackets)
	{
		shortpos spp;
		memset(&spp, 0, sizeof(shortpos));
		create_shortpos(&spp, Objects+Players[Player_num].objnum, 0);
		memcpy(buf + len, &spp.bytemat, 9);							len += 9;
		PUT_INTEL_SHORT(buf+len, spp.xo);							len += 2;
		PUT_INTEL_SHORT(buf+len, spp.yo);							len += 2;
		PUT_INTEL_SHORT(buf+len, spp.zo);							len += 2;
		PUT_INTEL_SHORT(buf+len, spp.segment);							len += 2;
		PUT_INTEL_SHORT(buf+len, spp.velx);							len += 2;
		PUT_INTEL_SHORT(buf+len, spp.vely);							len += 2;
		PUT_INTEL_SHORT(buf+len, spp.velz);							len += 2; // 23 + 3 = 26
		buf[len] = current_pdata; len++;
	}
	else
	{
		quaternionpos qpp;
		memset(&qpp, 0, sizeof(quaternionpos));
		create_quaternionpos(&qpp, Objects+Players[Player_num].objnum, 0);
		PUT_INTEL_SHORT(buf+len, qpp.orient.w);							len += 2;
		PUT_INTEL_SHORT(buf+len, qpp.orient.x);							len += 2;
		PUT_INTEL_SHORT(buf+len, qpp.orient.y);							len += 2;
		PUT_INTEL_SHORT(buf+len, qpp.orient.z);							len += 2;
		PUT_INTEL_INT(buf+len, qpp.pos.x);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.pos.y);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.pos.z);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.vel.x);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.vel.y);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.vel.z);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.rotvel.x);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.rotvel.y);							len += 4;
		PUT_INTEL_INT(buf+len, qpp.rotvel.z);							len += 4; // 44 + 3 = 47
		buf[len] = current_pdata; len++;
	}

	if(Netgame.RetroProtocol) {
		for (i = 0; i < MAX_PLAYERS; i++) {
			if (Players[i].connected && i != Player_num) {
				net_udp_send_to_player(buf, len, i); 
			}
		}

		if(multi_i_am_master()) {
			forward_to_observers(buf, len, 0); 
		}
	} else {
		if (multi_i_am_master())
		{
			for (i = 1; i < MAX_PLAYERS; i++)
				if (Players[i].connected != CONNECT_DISCONNECTED) {
					dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));
				}
		}
		else
		{
			dxx_sendto (UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[0].protocol.udp.addr, sizeof(struct _sockaddr));
		}
	}

	if (Send_ship_status && GameTime64 >= Next_ship_status_time)
	{
		multi_send_ship_status_for_frame();

		// Send at most 6 ship statuses per second.
		Next_ship_status_time = GameTime64 + F1_0 / 6;
		Send_ship_status = 0;
	}
}

void received_pdata_num(int player, ubyte num) {
	if(count_pdata_received[player] < MAX_LOSS_COUNTED) {
		count_pdata_received[player]++;
	}

	pdata_received[player][num%MAX_LOSS_BUFFER] = 1; 
	last_pdata_received[player] = num;
	last_pdata_received_at[player] = timer_query(); 
	// con_printf(CON_NORMAL, "Received pdata %d from player %d\n", num%MAX_LOSS_BUFFER, player); 
}

void clean_pdata(fix64 now) {
	static fix64 last_cleaned = 0; 
	fix64 clean_interval = F1_0/10; 

	if(now - last_cleaned < clean_interval) {
		return; 
	}

	last_cleaned = now;

	for(int player = 0; player < MAX_PLAYERS; player++) {
		if(player == Player_num) continue; 

		if(! Netgame.players[player].connected) {
			// con_printf(CON_NORMAL, "Player %d is not connnected; wiping pdata.\n", player); 			
			// Wipe everything! 
			memset(pdata_received + player, 0, MAX_LOSS_BUFFER); 
			last_pdata_received[player] = 0;
			count_pdata_received[player] = 0;
			last_pdata_received_at[player] = 0; 
		} else {
			int packets_expected_since_last = f2i( (now - last_pdata_received_at[player]) * Netgame.PacketsPerSec);

			int last_entry = last_pdata_received[player]; 
			int num_cleaned = 0; 
			for(int i = 0; i < packets_expected_since_last + 5 && i < MAX_LOSS_BUFFER; i++) {
				pdata_received[player][(last_entry + i + 1)%MAX_LOSS_BUFFER] = 0; 
				num_cleaned++; 
			}

			int current_expected_entry = last_entry + (packets_expected_since_last > 2 ? packets_expected_since_last : 0);
			int start_counting_at = (current_expected_entry - MAX_LOSS_COUNTED + 1 + MAX_LOSS_BUFFER) % MAX_LOSS_BUFFER; 
			int lost = 0;

			for(int i = 0; i < MAX_LOSS_COUNTED; i++) {
				if(! pdata_received[player][(start_counting_at + i) % MAX_LOSS_BUFFER]) {
					lost++; 
				}
			}

			int total = MAX_LOSS_COUNTED;
			if(count_pdata_received[player] < MAX_LOSS_COUNTED) {
				total = count_pdata_received[player];
				lost -= (MAX_LOSS_COUNTED - total);  
			}
			// con_printf(CON_NORMAL, "From player %d, lost %d/%d, last %d, expected %d\n", player, lost, total, last_entry, current_expected_entry); 
			if(Network_status == NETSTAT_PLAYING) {
				if(total < 10) {
					Netgame.players[player].loss = 0;
				} else {
					Netgame.players[player].loss = lost * 100 / total; 
				}
			}

	
		}
	}

}

void check_observers(fix64 now) {
	if(! multi_i_am_master() ) { return; }

	int changed_something = 0; 
	for (int i = 0; i < Netgame.max_numobservers; i++) {
		if (Netgame.observers[i].connected == 1) {
			if (now - Netgame.observers[i].LastPacketTime > F1_0 * 10) {
				memset(&Netgame.observers[i], 0, sizeof(netplayer_info));
				changed_something = 1;
			}
		}
	}

	if(changed_something) {
		multi_send_obs_update(1, 0);
	}

}

void net_udp_process_pdata ( ubyte *data, int data_len, struct _sockaddr sender_addr )
{
	UDP_frame_info pd;
	int len = 0, i = 0;

	if ( !( Game_mode & GM_NETWORK && ( Network_status == NETSTAT_PLAYING || Network_status == NETSTAT_ENDLEVEL ||  Network_status==NETSTAT_WAITING ) ) )
		return;

	len++;
	len += 4; // token 

	// That would be bad
	if(data[len] >= MAX_PLAYERS) {
		drop_rx_packet(data, "invalid player number");
		return;
	}

	if(! Netgame.RetroProtocol ) {
		if ((Netgame.ShortPackets && data_len != UPID_PDATA_S_SIZE) || (!Netgame.ShortPackets && data_len != UPID_PDATA_Q_SIZE))
			return;

		if (memcmp((struct _sockaddr *)&sender_addr, (struct _sockaddr *)&Netgame.players[((multi_i_am_master())?(data[len]):(0))].protocol.udp.addr, sizeof(struct _sockaddr)))
			return;
	}

	pd.Player_num = data[len];									len++;
	pd.connected = data[len];									len++;


	// No remote control, please
	if(pd.Player_num == Player_num) {
		drop_rx_packet(data, "attempted remote control");
		return;
	}

	// Can't do this check -- proxies
	//if(! is_player_ip(sender_addr, pd.Player_num)) {
	//
	//}

	ubyte packet_num = 0; 
	if(Netgame.RetroProtocol) 
	{
		pd.ptype.upp.orient.rvec.x = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.rvec.y = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.rvec.z = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.uvec.x = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.uvec.y = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.uvec.z = GET_INTEL_INT(&data[len]); len += 4; 	
		pd.ptype.upp.orient.fvec.x = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.fvec.y = GET_INTEL_INT(&data[len]); len += 4; 
		pd.ptype.upp.orient.fvec.z = GET_INTEL_INT(&data[len]); len += 4; 		
		pd.ptype.upp.pos.x = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.upp.pos.y = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.upp.pos.z = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.upp.vel.x = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.upp.vel.y = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.upp.vel.z = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.upp.rotvel.x = GET_INTEL_INT(&data[len]);					len += 4;
		pd.ptype.upp.rotvel.y = GET_INTEL_INT(&data[len]);					len += 4;
		pd.ptype.upp.rotvel.z = GET_INTEL_INT(&data[len]);					len += 4;		
		packet_num = data[len]; len++; 
	}
	else if (Netgame.ShortPackets)
	{
		memcpy(&pd.ptype.spp.bytemat, &(data[len]), 9);						len += 9;
		pd.ptype.spp.xo = GET_INTEL_SHORT(&data[len]);						len += 2;
		pd.ptype.spp.yo = GET_INTEL_SHORT(&data[len]);						len += 2;
		pd.ptype.spp.zo = GET_INTEL_SHORT(&data[len]);						len += 2;
		pd.ptype.spp.segment = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.spp.velx = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.spp.vely = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.spp.velz = GET_INTEL_SHORT(&data[len]);					len += 2;
		packet_num = data[len]; len++; 
	}
	else
	{
		pd.ptype.qpp.orient.w = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.qpp.orient.x = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.qpp.orient.y = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.qpp.orient.z = GET_INTEL_SHORT(&data[len]);					len += 2;
		pd.ptype.qpp.pos.x = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.qpp.pos.y = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.qpp.pos.z = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.qpp.vel.x = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.qpp.vel.y = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.qpp.vel.z = GET_INTEL_INT(&data[len]);						len += 4;
		pd.ptype.qpp.rotvel.x = GET_INTEL_INT(&data[len]);					len += 4;
		pd.ptype.qpp.rotvel.y = GET_INTEL_INT(&data[len]);					len += 4;
		pd.ptype.qpp.rotvel.z = GET_INTEL_INT(&data[len]);					len += 4;
		packet_num = data[len]; len++;  
	}
	

	// Drop out of order packets

	int last_received = last_pdata_received[pd.Player_num];
	int modular_packet_num = packet_num - last_received; 
	if(modular_packet_num < 0) {
		modular_packet_num += MAX_LOSS_BUFFER; 
	}
	if(modular_packet_num > MAX_LOSS_BUFFER - 10) {
		if(last_pdata_received_at != 0 && last_received != 0) {
			received_pdata_num(pd.Player_num, packet_num);
			char err_mess[200]; 
			snprintf(err_mess, 200, "out-of-order packet %d (last received %d).", packet_num, last_received); 
			drop_rx_packet(data, err_mess); 
			return; 
		}
	}
	

	received_pdata_num(pd.Player_num, packet_num); 

	if(! Netgame.RetroProtocol) {
		if (multi_i_am_master()) // I am host - must relay this packet to others!
		{
			if (pd.Player_num > 0 && pd.Player_num <= N_players && Players[pd.Player_num].connected == CONNECT_PLAYING) // some checking wether this packet is legal
			{
				for (i = 1; i < MAX_PLAYERS; i++)
				{
					if (i != pd.Player_num && Players[i].connected != CONNECT_DISCONNECTED) // not to sender or disconnected players - right.
						dxx_sendto (UDP_Socket[0], data, data_len, 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));
				}
			}
		}
	}

	net_udp_read_pdata_packet (&pd);
}

void net_udp_read_pdata_packet(UDP_frame_info *pd)
{
	int TheirPlayernum;
	int TheirObjnum;
	object * TheirObj = NULL;

	TheirPlayernum = pd->Player_num;
	TheirObjnum = Players[pd->Player_num].objnum;

	if (multi_i_am_master())
	{
		// latecoming player seems to successfully have synced
		if ( VerifyPlayerJoined != -1 && TheirPlayernum == VerifyPlayerJoined )
			VerifyPlayerJoined=-1;
		// we say that guy is disconnected so we do not want him/her in game
		if ( Players[TheirPlayernum].connected == CONNECT_DISCONNECTED )
			return;
	}
	else
	{
		// only by reading pdata a client can know if a player reconnected. So do that here.
		// NOTE: we might do this somewhere else - maybe with a sync packet like when adding a fresh player.
		if ( Players[TheirPlayernum].connected == CONNECT_DISCONNECTED && pd->connected == CONNECT_PLAYING )
		{
			Players[TheirPlayernum].connected = CONNECT_PLAYING;

			if (Newdemo_state == ND_STATE_RECORDING)
				newdemo_record_multi_reconnect(TheirPlayernum);

			digi_play_sample( SOUND_HUD_MESSAGE, F1_0);
			ClipRank (&Netgame.players[TheirPlayernum].rank);
			
			if (PlayerCfg.NoRankings)
				HUD_init_message(HM_MULTI,  "'%s' %s", Players[TheirPlayernum].callsign, TXT_REJOIN );
			else
				HUD_init_message(HM_MULTI,  "%s'%s' %s", RankStrings[Netgame.players[TheirPlayernum].rank],Players[TheirPlayernum].callsign, TXT_REJOIN );

			multi_send_score();

			net_udp_noloss_clear_mdata_got(TheirPlayernum);
		}
	}

	if (Players[TheirPlayernum].connected != CONNECT_PLAYING || TheirPlayernum == Player_num)
		return;

	if (!multi_quit_game && (TheirPlayernum >= N_players))
	{
		if (Network_status!=NETSTAT_WAITING)
		{
			//Int3(); // We missed an important packet!
			//multi_consistency_error(0);
			net_log_comment("Join game consistency error"); 
			return;
		}
		else
			return;
	}

	TheirObj = &Objects[TheirObjnum];
	Netgame.players[TheirPlayernum].LastPacketTime = timer_query();

	//------------ Read the player's ship's object info ----------------------

	if(Netgame.RetroProtocol)
		extract_uncompressedpos(TheirObj, &pd->ptype.upp, 0);
	else if (Netgame.ShortPackets)
		extract_shortpos(TheirObj, &pd->ptype.spp, 0);
	else
		extract_quaternionpos(TheirObj, &pd->ptype.qpp, 0);
	if (TheirObj->movement_type == MT_PHYSICS)
		set_thrust_from_velocity(TheirObj);
}

void net_udp_send_smash_lights (int pnum) 
 {
  // send the lights that have been blown out

  int i;

  pnum=pnum;
  
  for (i=0;i<=Highest_segment_index;i++)
   if (Light_subtracted[i])
    multi_send_light_specific(pnum,i,Light_subtracted[i]);
 }

void net_udp_send_fly_thru_triggers (int pnum) 
 {
  // send the fly thru triggers that have been disabled

  int i;

  for (i=0;i<Num_triggers;i++)
   if (Triggers[i].flags & TF_DISABLED)
    multi_send_trigger_specific(pnum,i);
 }

void net_udp_send_player_flags()
 {
  int i;

  for (i=0;i<N_players;i++)
	multi_send_flags(i);
 }

void net_udp_send_p2p_reattempt_direct (int to_player, int connect_to_player) {
	
	ubyte buf[UPID_REATTEMPT_DIRECT_SIZE]; 
	int len = 0;

	buf[len] = UPID_REATTEMPT_DIRECT; len++;
	PUT_INTEL_INT(buf + len, netgame_token); len += 4; 
	buf[len] = connect_to_player; len++;
	memcpy(buf + len, &Netgame.players[connect_to_player].protocol.udp.addr, sizeof(struct _sockaddr)); 

	net_udp_send_to_player_direct(buf, sizeof(buf), to_player); 
}

void net_udp_process_p2p_reattempt_direct (ubyte *data, struct _sockaddr sender_addr, int data_len) {
	int len = 0;  len++; // header
	len += 4; // token 

	int pnum = data[len]; len++;

	if(pnum == multi_who_is_master()) {
		net_log_comment("Attempting reconnect to master, illegal."); 
		return;
	}

	if(pnum == Player_num) {
		net_log_comment("Attempting reconnect to self, illegal."); 
		return;
	}  

	if(pnum >= MAX_PLAYERS) {
		net_log_comment("Attempting connection to illegal player num.");
		return;
	}

	struct _sockaddr new_address;	
	memcpy(&new_address, data + len, sizeof(struct _sockaddr)); 

	update_address_for_player(pnum, new_address); 
	reattemptDirect(pnum); 
}

// Time in milliseconds, starts over after a minute
static int net_udp_ping_clock(void) {
	return (timer_query() * 1000 / F1_0) & 0xffff;
}

void net_udp_send_p2p_ping (int to_player, int force_direct) {
	ubyte buf[UPID_P2P_PING_SIZE]; 
	int len = 0;

	if((! multi_i_am_master()) &&
		(! to_player == multi_who_is_master()) && 
		(connection_statuses[to_player].type == CONNT_DIRECT) &&
	   (timer_query() - connection_statuses[to_player].last_direct_pong < F1_0 * 20) && 
	   (timer_query() - connection_statuses[to_player].last_direct_pong > F1_0 * 5)
	  ) {
	  	net_log_comment("Reverting connection to proxy (pong timeout).");
		resetProxy(to_player); 
	}

	if(connection_statuses[to_player].type == CONNT_DIRECT) {
		force_direct = 1; 
	}

	while (!ping_secret[to_player]) {
		ping_secret[to_player] = ((uint64_t)(uint)generate_token() << 32) | ((uint)generate_token() & 0xffff0000);
	}
	uint64_t ping_data = ping_secret[to_player] | net_udp_ping_clock();

	memset(&buf, 0, UPID_P2P_PING_SIZE);

	buf[len] = UPID_P2P_PING; len++; 
	PUT_INTEL_INT(buf + len, netgame_token); len += 4; 
	buf[len] = Player_num; len++;
	memcpy(buf + len, &ping_data, 8); len += 8;
	buf[len] = force_direct; len++; 
	buf[len] = Netgame.players[to_player].loss; len++; 

	if(force_direct) {
		net_udp_send_to_player_direct(buf, sizeof(buf), to_player); 
	} else {
		net_udp_send_to_player_proxy(buf, sizeof(buf), to_player, connection_statuses[to_player].proxy_through); 
	}

}

char* ip_from_sockaddr(struct _sockaddr addr) {
	struct sockaddr_in *addrin = (struct sockaddr_in*) &addr;
	return inet_ntoa(addrin->sin_addr); 
}

ushort port_from_sockaddr(struct _sockaddr addr) {
	struct sockaddr_in *addrin = (struct sockaddr_in*) &addr;
	return SWAPSHORT(addrin->sin_port);
}


// The last byte of a pong
#define P2P_PONG_PROXY		0 // Answer to a ping that came through another player
#define P2P_PONG_DIRECT		1 // Answer to a direct ping, so this connection works both ways
#define P2P_PONG_ADDRESS	2 // Sent directly to show our address, says nothing about the time

// Send back the data from their ping, to addr or else to the address we have for them
static void net_udp_send_p2p_pong (int to_player, fix64 ping_data, int kind, struct _sockaddr *addr) {
	ubyte buf[UPID_P2P_PONG_SIZE];
	int len = 0;

	memset(&buf, 0, UPID_P2P_PONG_SIZE);

	buf[len] = UPID_P2P_PONG; len++;
	PUT_INTEL_INT(buf + len, netgame_token); len += 4;
	buf[len] = Player_num; len++;
	memcpy(buf + len, &ping_data, 8); len += 8;
	buf[len] = kind; len++;

	if(kind == P2P_PONG_PROXY) {
		net_udp_send_to_player(buf, sizeof(buf), to_player);
	} else if(addr) {
		dxx_sendto(UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)addr, sizeof(struct _sockaddr));
	} else {
		net_udp_send_to_player_direct(buf, sizeof(buf), to_player);
	}
}

void net_udp_process_p2p_ping(ubyte *data, struct _sockaddr sender_addr, int data_len, int is_proxy) {
	int len = 0;
	len++; // Skip packet id
	len += 4; // token
	int from_player = data[len]; len++; 
	if (from_player >= MAX_PLAYERS) {
		drop_rx_packet(data, "invalid player number");
		return;
	}
	fix64 time;
	memcpy(&time, data + len, 8); len += 8; 
	int direct_ping = data[len]; len++;
	Netgame.players[from_player].rx_loss = data[len]; len++; 

	// This is an observer heartbeat

	if(Netgame.max_numobservers > 0 && from_player == OBSERVER_PLAYER_ID && multi_i_am_master()) {
		for (int i = 0; i < Netgame.max_numobservers; i++) {
			if (Netgame.observers[i].connected == 1) {
				if (!memcmp(&Netgame.observers[i].protocol.udp.addr, &sender_addr, sizeof(struct _sockaddr))) {
					Netgame.observers[i].LastPacketTime = timer_query();
					if (i == 0 && multi_i_am_master()) {
						multi_send_obs_update(1, 0);
					}
					return;
				}
			}
		}
		return;
	}

	// Since the host doesn't send packets as an observer, ensure that clients don't disconnect thinking the host is dead.
	if (from_player == 0 && Netgame.host_is_obs) {
		Netgame.players[0].LastPacketTime = timer_query();
	}

	// Another player can have the host pass on a ping that says it's the host's
	if (!is_proxy && from_player == multi_who_is_master() && is_master_ip(sender_addr)) {
		host_ping_data = time;
		host_ping_time = timer_query();
	}

	// If I can hear a direct ping, I can probably reply. But anyone can send one, so don't take their address from it.
	if(direct_ping) {
		// Restablish direct attempt, if we aren't already doing that
		if(connection_statuses[from_player].type == CONNT_PROXY) {
			char comment[100];
			sprintf(comment, "Received direct ping from proxy player %d connection status %d", from_player, Netgame.players[from_player].connected); 
			net_log_comment(comment); 

			net_log_comment("Received direct ping on proxy connection, reattempting direct.");
			reattemptDirect(from_player); 
		}
		
	}	


	if (is_proxy) {
		net_udp_send_p2p_pong(from_player, time, P2P_PONG_PROXY, NULL);
		// They may not have the right address for us
		net_udp_send_p2p_pong(from_player, time, P2P_PONG_ADDRESS, NULL);
	} else if (direct_ping) {
		net_udp_send_p2p_pong(from_player, time, P2P_PONG_DIRECT, &sender_addr);
	}
}


void net_udp_process_p2p_pong(ubyte *data, struct _sockaddr sender_addr, int data_len, int is_proxy) {
	int len = 1; // Skip pid
	len += 4; // token 
	int from_player = data[len]; len++;
	if (from_player >= MAX_PLAYERS) {
		drop_rx_packet(data, "invalid player number");
		return;
	}
	uint64_t ping_data;
	memcpy(&ping_data, data + len, 8); len += 8;
	int kind = data[len]; len++;

	if (!ping_secret[from_player] || (ping_data & ~(uint64_t)0xffff) != ping_secret[from_player]) {
		drop_rx_packet(data, "not an answer to our ping");
		return;
	}

	// Get the ping time
	if (kind != P2P_PONG_ADDRESS) {
		Netgame.players[from_player].ping = (net_udp_ping_clock() - (int)(ping_data & 0xffff)) & 0xffff;

		if (Netgame.players[from_player].ping > 9999)
			Netgame.players[from_player].ping = 9999;
	}

	// Don't update master, non-existent player, or me
	if(from_player < 1 || from_player == Player_num) {
		return;
	}

	// If this was direct, update the address!
	if(kind != P2P_PONG_PROXY && ! is_proxy) {
		int new_address = !is_player_ip(sender_addr, from_player);

		if(new_address) {
			update_address_for_player(from_player, sender_addr);
		}

		if(kind == P2P_PONG_DIRECT) {
			if(connection_statuses[from_player].type != CONNT_DIRECT) {
				net_log_comment("Received direct pong, connection upgraded to direct.");
			}

			connection_statuses[from_player].last_direct_pong = timer_query();
			connection_statuses[from_player].type = CONNT_DIRECT;
		} else if(new_address && connection_statuses[from_player].type == CONNT_PROXY) {
			reattemptDirect(from_player); // See if we can reach them there
		}
	}
}


void update_address_for_player(int pnum, struct _sockaddr new_addr) {
	if(!multi_i_am_master() && is_observer()) { return; }

	char logcomment[200]; 
	snprintf(logcomment, 200, "Requested update to address for player %d to %s:%u\n", pnum, 
		ip_from_sockaddr(new_addr), port_from_sockaddr(new_addr)); 
	net_log_comment(logcomment); 

	if( (port_from_sockaddr(new_addr) != 0) && // Not null
	   memcmp(&new_addr,  &Netgame.players[pnum].protocol.udp.addr, sizeof(struct _sockaddr))    // New address

	) {	
		char logentry[200];
		snprintf(logentry, 200, "   Updating IP address for player %d from %s:%u", 
			pnum, ip_from_sockaddr(Netgame.players[pnum].protocol.udp.addr), port_from_sockaddr(Netgame.players[pnum].protocol.udp.addr)); 
		snprintf(logentry, 200, "   to %s:%u", 
			ip_from_sockaddr(new_addr), port_from_sockaddr(new_addr)); 		
		
		net_log_comment(logentry); 

		memcpy(&Netgame.players[pnum].protocol.udp.addr, &new_addr, sizeof(struct _sockaddr)); 
	} else {
		net_log_comment("   IP address not updated (old or null)."); 
	}
}

void resetProxy(int pnum) {
	if(pnum == multi_who_is_master()) return;
	if(multi_i_am_master()) return;

	connection_statuses[pnum].type = CONNT_PROXY;
	connection_statuses[pnum].proxy_through = 0;

}

void reattemptDirect(int pnum) {
	char comment_string[100];
	sprintf(comment_string, "reattemptDirect: %d", pnum); 
	net_log_comment(comment_string); 

	if(pnum == multi_who_is_master()) return;
	if(multi_i_am_master()) return;

	net_log_comment("   (reset)"); 

	connection_statuses[pnum].holepunch_attempts = 0;
	connection_statuses[pnum].last_direct_pong = timer_query(); 
	
}

void net_udp_send_to_player(ubyte* data, int len, int to_player) {
	if(connection_statuses[to_player].type == CONNT_DIRECT) {
		net_udp_send_to_player_direct(data, len, to_player); 
	} else if (connection_statuses[to_player].type == CONNT_PROXY) {
		net_udp_send_to_player_proxy(data, len, to_player, connection_statuses[to_player].proxy_through); 
	} else {
		// Shouldn't happen, default to host
		net_udp_send_to_player_proxy(data, len, to_player, 0); 
	}
}

void net_udp_send_to_player_direct(ubyte* data, int len, int to_player) {
	dxx_sendto(UDP_Socket[0], data, len, 0, (struct sockaddr *)&Netgame.players[to_player].protocol.udp.addr, sizeof(struct _sockaddr));
}

void net_udp_send_to_player_proxy(ubyte* data, int data_len, int to_player, int through_player) {
	// Only proxy through direct connections; drop the packet if we try something else
	if(connection_statuses[through_player].type != CONNT_DIRECT) { return; }

	ubyte *buf;
	int len = 0;
	buf = malloc(data_len + UPID_PROXY_HEADER_SIZE);

	buf[len] = UPID_PROXY; len++; 
	PUT_INTEL_INT(buf + len, netgame_token); len += 4; 
	buf[len] = to_player; len++;
	buf[len] = Player_num; len++; 
	memcpy(buf + len, data, data_len); len += data_len; 

	dxx_sendto(UDP_Socket[0], buf, len, 0, (struct sockaddr *)&Netgame.players[through_player].protocol.udp.addr, sizeof(struct _sockaddr));
	free(buf);
}

void net_udp_process_proxy(ubyte* data, struct _sockaddr sender_addr, int data_len) {
	int from_player = data[6];
	if (from_player < 0 || from_player > MAX_PLAYERS - 1) {
		drop_rx_packet(data, "from invalid player");
		return;
	}

	if (!is_any_player_ip(sender_addr)) {
		drop_rx_packet(data, "from non-player ip");
		return;
	}

	int to_player = data[5];
	//int from_player = data[2];
	if (to_player >= MAX_PLAYERS) {
		drop_rx_packet(data, "to invalid player");
		return;
	}

	if(to_player == Player_num) {
		// For me?? :)
		ubyte* contents = data + UPID_PROXY_HEADER_SIZE; 

		net_udp_process_packet(contents, sender_addr, data_len - UPID_PROXY_HEADER_SIZE, 1);

	} else {
		// Oh, we're forwarding.  
		// Ok, but it must be to a player I have a direct connection to
		if(connection_statuses[to_player].type != CONNT_DIRECT) {
			drop_rx_packet(data, "proxy to non-direct player"); 
			return; // just drop the packet.  He'll figure it out.
		}

		// Off you go, little packet		
		net_udp_send_to_player_direct(data, data_len, to_player); 


		// How long has it been since you two spoke?
		fix64 last_attempt = last_direct_attempt[from_player][to_player];
		if(timer_query() - last_attempt > F1_0 * 15) {
			net_udp_send_p2p_reattempt_direct(from_player, to_player);
			net_udp_send_p2p_reattempt_direct(to_player, from_player);

			last_direct_attempt[from_player][to_player] = timer_query();
			last_direct_attempt[to_player][from_player] = timer_query();
		}
	}
}


void net_udp_p2p_ping_frame(fix64 time)
{
	static fix64 lastPing[8] = {0,0,0,0,0,0,0,0};
	fix64 pingTimeSetup = F1_0/10;
	fix64 pingTimeHeartbeat = F1_0;

	for(int i = 0; i < MAX_PLAYERS; i++) {
		if(i == Player_num) continue; 
		if(! Players[i].connected) continue; 

		if(is_observer() && !multi_i_am_master() && i > 0) { return; }

		int sentping = 0; 

		// Initiate punchthrough if that's what we're trying to do
		if( connection_statuses[i].holepunch_attempts < MAX_HOLEPUNCH_ATTEMPTS) {

			if(time > lastPing[i] + pingTimeSetup) {	
				net_udp_send_p2p_ping(i, 1);
				sentping = 1; 
				connection_statuses[i].holepunch_attempts++; 
			}
		}

		// Connection measurement / heartbeat ping
		if(time > lastPing[i] + pingTimeHeartbeat) {	
			net_udp_send_p2p_ping(i, 0);

			// If our address changed, the host still sends to the old one
			if(i == multi_who_is_master() && host_ping_time && time > host_ping_time + F1_0*2) {
				net_udp_send_p2p_pong(i, host_ping_data, P2P_PONG_ADDRESS, NULL);
			}
			sentping = 1; 
		}

		if(sentping) {			
			lastPing[i] = time;
		}

	}

}

// Send the ping list in regular intervals
void net_udp_ping_frame(fix64 time)
{
	static fix64 PingTime = 0;
	
	if ((PingTime + F1_0) < time)
	{
		ubyte buf[UPID_PING_SIZE];
		int len = 0, i = 0;
		
		memset(&buf, 0, sizeof(ubyte)*UPID_PING_SIZE);
		buf[len] = UPID_PING;							len++;
		memcpy(&buf[len], &time, 8);						len += 8;
		for (i = 1; i < MAX_PLAYERS; i++)
		{
			PUT_INTEL_INT(buf + len, Netgame.players[i].ping);		len += 4;
		}
		
		for (i = 1; i < MAX_PLAYERS; i++)
		{
			if (Players[i].connected == CONNECT_DISCONNECTED)
				continue;
			dxx_sendto (UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr));
		}
		PingTime = time;
	}
}

// Got a PING from host. Apply the pings to our players and respond to host.
void net_udp_process_ping(ubyte *data, int data_len, struct _sockaddr sender_addr)
{
	fix64 host_ping_time = 0;
	ubyte buf[UPID_PONG_SIZE];
	int i, len = 0;

	if (memcmp((struct _sockaddr *)&Netgame.players[0].protocol.udp.addr, (struct _sockaddr *)&sender_addr, sizeof(struct _sockaddr)))
		return;

										len++; // Skip UPID byte;
	memcpy(&host_ping_time, &data[len], 8);					len += 8;
	for (i = 1; i < MAX_PLAYERS; i++)
	{
		Netgame.players[i].ping = GET_INTEL_INT(&(data[len]));		len += 4;
	}

	// Since the host doesn't send packets as an observer, ensure that clients don't disconnect thinking the host is dead.
	if (Netgame.host_is_obs) {
		Netgame.players[0].LastPacketTime = timer_query();
	}

	buf[0] = UPID_PONG;
	buf[1] = Player_num;
	memcpy(&buf[2], &host_ping_time, 8);
	
	dxx_sendto (UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&sender_addr, sizeof(struct _sockaddr));
}

// Got a PONG from a client. Check the time and add it to our players.
void net_udp_process_pong(ubyte *data, int data_len, struct _sockaddr sender_addr)
{
	fix64 client_pong_time = 0;
	int i = 0;
	
	if (data[1] >= MAX_PLAYERS || data[1] < 1)
		return;

	if (memcmp((struct _sockaddr *)&sender_addr, (struct _sockaddr *)&Netgame.players[data[1]].protocol.udp.addr, sizeof(struct _sockaddr)))
		return;

	if (i == MAX_PLAYERS)
		return;
	
	memcpy(&client_pong_time, &data[2], 8);
	Netgame.players[data[1]].ping = f2i(fixmul(timer_query() - client_pong_time,i2f(1000)));
	
	if (Netgame.players[data[1]].ping < 0)
		Netgame.players[data[1]].ping = 0;
		
	if (Netgame.players[data[1]].ping > 9999)
		Netgame.players[data[1]].ping = 9999;
}

void net_udp_do_refuse_stuff (UDP_sequence_packet *their)
{
	int i,new_player_num;
	
	ClipRank (&their->player.rank);

	if(their->player.observer) {
		net_udp_welcome_player(their);
		return;
	}

	for (i=0;i<MAX_PLAYERS;i++)
	{
		if ((!d_stricmp(Players[i].callsign, their->player.callsign )) && !memcmp((struct _sockaddr *)&their->player.protocol.udp.addr, (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr)))
		{
			net_udp_welcome_player(their);
			return;
		}
	}

	if (!WaitForRefuseAnswer)
	{
		int activeplayers = 0; 
		for (i = 0; i < Netgame.numplayers; i++)
			if (Netgame.players[i].connected)
				activeplayers++;

		if(activeplayers < Netgame.max_numplayers) {

			for (i=0;i<MAX_PLAYERS;i++)
			{
				if ((!d_stricmp(Players[i].callsign, their->player.callsign )) && !memcmp((struct _sockaddr *)&their->player.protocol.udp.addr, (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr)))
				{
					net_udp_welcome_player(their);
					return;
				}
			}
		
			digi_play_sample (SOUND_HUD_JOIN_REQUEST,F1_0*2);
		
			if (Game_mode & GM_TEAM)
			{
				if (!PlayerCfg.NoRankings)
				{
					HUD_init_message(HM_MULTI, "%s %s wants to join",RankStrings[their->player.rank],their->player.callsign);
				}
				else
				{
					HUD_init_message(HM_MULTI, "%s wants to join",their->player.callsign);
				}
				HUD_init_message(HM_MULTI, "Alt-1 assigns to team %s. Alt-2 to team %s",Netgame.team_name[0],Netgame.team_name[1]);
			}
			else
			{
				HUD_init_message(HM_MULTI, "%s wants to join (accept: F6)",their->player.callsign);
			}
		
			strcpy (RefusePlayerName,their->player.callsign);
			RefuseTimeLimit=timer_query();
			RefuseThisPlayer=0;
			WaitForRefuseAnswer=1;
		} else {
			net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_FULL);
		}
	}
	else
	{
		for (i=0;i<MAX_PLAYERS;i++)
		{
			if ((!d_stricmp(Players[i].callsign, their->player.callsign )) && !memcmp((struct _sockaddr *)&their->player.protocol.udp.addr, (struct _sockaddr *)&Netgame.players[i].protocol.udp.addr, sizeof(struct _sockaddr)))
			{
				net_udp_welcome_player(their);
				return;
			}
		}
	
		if (strcmp(their->player.callsign,RefusePlayerName))
			return;
	
		if (RefuseThisPlayer)
		{
			RefuseTimeLimit=0;
			RefuseThisPlayer=0;
			WaitForRefuseAnswer=0;
			if (Game_mode & GM_TEAM)
			{
				new_player_num=net_udp_get_new_player_num (their);
	
				Assert (RefuseTeam==1 || RefuseTeam==2);        
			
				if (RefuseTeam==1)      
					Netgame.team_vector &=(~(1<<new_player_num));
				else
					Netgame.team_vector |=(1<<new_player_num);
				net_udp_welcome_player(their);
				net_udp_send_netgame_update();
			}
			else
			{
				net_udp_welcome_player(their);
			}
			return;
		}

		if ((timer_query()) > RefuseTimeLimit+REFUSE_INTERVAL)
		{
			RefuseTimeLimit=0;
			RefuseThisPlayer=0;
			WaitForRefuseAnswer=0;
			if (!strcmp (their->player.callsign,RefusePlayerName))
			{
				net_udp_dump_player(their->player.protocol.udp.addr, their->token, DUMP_DORK);
			}
			return;
		}
	}
}

int net_udp_get_new_player_num (UDP_sequence_packet *their)
  {
	 int i;
	
	 their=their;
	
		if ( N_players < Netgame.max_numplayers)
			return (N_players);
		
		else
		{
			// Slots are full but game is open, see if anyone is
			// disconnected and replace the oldest player with this new one
		
			int oldest_player = -1;
			fix64 oldest_time = timer_query();

			Assert(N_players == Netgame.max_numplayers);

			for (i = 0; i < N_players; i++)
			{
				if ( (!Players[i].connected) && (Netgame.players[i].LastPacketTime < oldest_time))
				{
					oldest_time = Netgame.players[i].LastPacketTime;
					oldest_player = i;
				}
			}
	    return (oldest_player);
	  }
  }

void net_udp_send_extras ()
{
	static fix64 last_send_time = 0;
	
	if (last_send_time + (F1_0/50) > timer_query())
		return;
	last_send_time = timer_query();

	Assert (Player_joining_extras>-1);

	if (Network_sending_extras==9)
		net_udp_send_fly_thru_triggers(Player_joining_extras);
	if (Network_sending_extras==8)
		net_udp_send_door_updates(Player_joining_extras);
	if (Network_sending_extras==7)
		multi_send_markers();
	if (Network_sending_extras==6 && (Game_mode & GM_MULTI_ROBOTS))
		multi_send_stolen_items();
	if (Network_sending_extras==5 && (Netgame.PlayTimeAllowed || Netgame.KillGoal))
		multi_send_kill_goal_counts();
	if (Network_sending_extras==4)
		net_udp_send_smash_lights(Player_joining_extras);
	if (Network_sending_extras==3)
		net_udp_send_player_flags();    
	if (Network_sending_extras==2)
		multi_send_powcap_update();
	if (Network_sending_extras==1 && Game_mode & GM_BOUNTY)
		multi_send_bounty();

	Network_sending_extras--;
	if (!Network_sending_extras)
		Player_joining_extras=-1;
}

static int show_game_rules_handler(window *wind, d_event *event, netgame_info *netgame)
{
	int k;
	int w = FSPACX(280), h = FSPACY(182);
	int y;
	int label_color, value_color;
	const char *ammo_style[] = {"Dupl", "Depl", "Drop", "Respawn"};
	
	switch (event->type)
	{
		case EVENT_WINDOW_ACTIVATED:
			game_flush_inputs();
			break;
			
		case EVENT_KEY_COMMAND:
			k = event_key_get(event);
			switch (k)
			{
				case KEY_ENTER:
				case KEY_SPACEBAR:
				case KEY_ESC:
					window_close(wind);
					return 1;
			}
			break;
			
		case EVENT_WINDOW_DRAW:
			timer_delay2(50);

			gr_set_current_canvas(NULL);
			nm_draw_background(((SWIDTH-w)/2)-BORDERX,((SHEIGHT-h)/2)-BORDERY,((SWIDTH-w)/2)+w+BORDERX,((SHEIGHT-h)/2)+h+BORDERY);
			
			gr_set_current_canvas(window_get_canvas(wind));
			
			grd_curcanv->cv_font = MEDIUM3_FONT;
			
			label_color = gr_find_closest_color_current(29,29,47);
			value_color = gr_find_closest_color_current(255,255,255);

			gr_set_fontcolor(label_color,-1);
			gr_string( 0x8000, FSPACY(15), "NETGAME INFO");
			
			grd_curcanv->cv_font = GAME_FONT;
			gr_printf( FSPACX( 25),FSPACY( 35), "Reactor Life:");
			gr_printf( FSPACX( 25),FSPACY( 41), "Max Time:");
			gr_printf( FSPACX( 25),FSPACY( 47), "Kill Goal:");
			gr_printf( FSPACX( 25),FSPACY( 53), "Packets per sec.:");
			gr_printf( FSPACX( 25),FSPACY( 59), "Homing Rate:");
			gr_printf( FSPACX(155),FSPACY( 35), "Spawn Style:");
			gr_printf( FSPACX(155),FSPACY( 41), "Marker camera views:");
			gr_printf( FSPACX(155),FSPACY( 47), "Indestructible lights:");
			gr_printf( FSPACX(155),FSPACY( 53), "Bright player ships:");
			gr_printf( FSPACX(155),FSPACY( 59), "Show enemy names on hud:");
			gr_printf( FSPACX(155),FSPACY( 65), "Show players on automap:");
			gr_printf( FSPACX(155),FSPACY( 71), "No friendly Fire:");
			
			gr_set_fontcolor(value_color,-1);
			gr_printf( FSPACX(115),FSPACY( 35), "%i Min", netgame->control_invul_time/F1_0/60);
			gr_printf( FSPACX(115),FSPACY( 41), "%i Min", netgame->PlayTimeAllowed*5);
			gr_printf( FSPACX(115),FSPACY( 47), "%i", netgame->KillGoal*10);
			gr_printf( FSPACX(115),FSPACY( 53), "%i", netgame->PacketsPerSec);
			gr_printf( FSPACX(115),FSPACY( 59), "%i", netgame->HomingUpdateRate);
			gr_printf( FSPACX(275),FSPACY( 35), netgame->SpawnStyle == SPAWN_STYLE_NO_INVUL ? "NoInv" : (
												netgame->SpawnStyle == SPAWN_STYLE_SHORT_INVUL ? "Short" : (
												netgame->SpawnStyle == SPAWN_STYLE_LONG_INVUL ? "Long" : "Preview")));
			gr_printf( FSPACX(275),FSPACY( 41), netgame->Allow_marker_view?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY( 47), netgame->AlwaysLighting?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY( 53), netgame->BrightPlayers?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY( 59), netgame->ShowEnemyNames?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY( 65), netgame->game_flags & NETGAME_FLAG_SHOW_MAP?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY( 71), netgame->NoFriendlyFire?"ON":"OFF");

			y = 77;

			gr_set_fontcolor(label_color,-1);
			gr_printf( FSPACX( 25),FSPACY(y+ 0), "New Spawns:");
			gr_printf( FSPACX( 25),FSPACY(y+ 6), "Custom Mods:");
			gr_printf( FSPACX( 25),FSPACY(y+12), "No Gauss Splash:");
			gr_printf( FSPACX(155),FSPACY(y+ 0), "Reduced Flash:");
			gr_printf( FSPACX(155),FSPACY(y+ 6), "Gauss Ammo Style:");

			gr_set_fontcolor(value_color,-1);
			gr_printf( FSPACX(115),FSPACY(y+ 0), netgame->NewSpawnAlgorithm?"ON":"OFF");
			gr_printf( FSPACX(115),FSPACY(y+ 6), netgame->AllowCustomModelsTextures?"ON":"OFF");
			gr_printf( FSPACX(115),FSPACY(y+12), netgame->DisableGaussSplash?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY(y+ 0), netgame->ReducedFlash?"ON":"OFF");
			gr_printf( FSPACX(275),FSPACY(y+ 6), ammo_style[netgame->GaussAmmoStyle]);

			y += 18 + 3;

			gr_set_fontcolor(label_color,-1);
			gr_printf( FSPACX( 25),FSPACY(y+ 0), "Allowed Objects");
			gr_printf( FSPACX( 25),FSPACY(y+10), "Laser Upgrade:");
			gr_printf( FSPACX( 25),FSPACY(y+16), "Super Laser:");
			gr_printf( FSPACX( 25),FSPACY(y+22), "Quad Laser:");
			gr_printf( FSPACX( 25),FSPACY(y+28), "Vulcan Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+34), "Gauss Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+40), "Spreadfire Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+46), "Helix Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+52), "Plasma Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+58), "Phoenix Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+64), "Fusion Cannon:");
			gr_printf( FSPACX( 25),FSPACY(y+70), "Omega Cannon:");
			gr_printf( FSPACX(170),FSPACY(y+10), "Flash Missile:");
			gr_printf( FSPACX(170),FSPACY(y+16), "Homing Missile:");
			gr_printf( FSPACX(170),FSPACY(y+22), "Guided Missile:");
			gr_printf( FSPACX(170),FSPACY(y+28), "Proximity Bomb:");
			gr_printf( FSPACX(170),FSPACY(y+34), "Smart Mine:");
			gr_printf( FSPACX(170),FSPACY(y+40), "Smart Missile:");
			gr_printf( FSPACX(170),FSPACY(y+46), "Mercury Missile:");
			gr_printf( FSPACX(170),FSPACY(y+52), "Mega Missile:");
			gr_printf( FSPACX(170),FSPACY(y+58), "Earthshaker Missile:");
			gr_printf( FSPACX( 25),FSPACY(y+80), "Afterburner:");
			gr_printf( FSPACX( 25),FSPACY(y+86), "Headlight:");
			gr_printf( FSPACX( 25),FSPACY(y+92), "Energy->Shield Conv:");
			gr_printf( FSPACX(170),FSPACY(y+80), "Invulnerability:");
			gr_printf( FSPACX(170),FSPACY(y+86), "Cloaking Device:");
			gr_printf( FSPACX(170),FSPACY(y+92), "Ammo Rack:");

			gr_set_fontcolor(value_color,-1);
			gr_printf( FSPACX(130),FSPACY(y+10), netgame->AllowedItems & NETFLAG_DOLASER?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+16), netgame->AllowedItems & NETFLAG_DOSUPERLASER?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+22), netgame->AllowedItems & NETFLAG_DOQUAD?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+28), netgame->AllowedItems & NETFLAG_DOVULCAN?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+34), netgame->AllowedItems & NETFLAG_DOGAUSS?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+40), netgame->AllowedItems & NETFLAG_DOSPREAD?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+46), netgame->AllowedItems & NETFLAG_DOHELIX?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+52), netgame->AllowedItems & NETFLAG_DOPLASMA?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+58), netgame->AllowedItems & NETFLAG_DOPHOENIX?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+64), netgame->AllowedItems & NETFLAG_DOFUSION?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+70), netgame->AllowedItems & NETFLAG_DOOMEGA?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+10), netgame->AllowedItems & NETFLAG_DOFLASH?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+16), netgame->AllowedItems & NETFLAG_DOHOMING?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+22), netgame->AllowedItems & NETFLAG_DOGUIDED?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+28), netgame->AllowedItems & NETFLAG_DOPROXIM?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+34), netgame->AllowedItems & NETFLAG_DOSMARTMINE?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+40), netgame->AllowedItems & NETFLAG_DOSMART?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+46), netgame->AllowedItems & NETFLAG_DOMERCURY?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+52), netgame->AllowedItems & NETFLAG_DOMEGA?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+58), netgame->AllowedItems & NETFLAG_DOSHAKER?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+80), netgame->AllowedItems & NETFLAG_DOAFTERBURNER?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+86), netgame->AllowedItems & NETFLAG_DOHEADLIGHT?"YES":"NO");
			gr_printf( FSPACX(130),FSPACY(y+92), netgame->AllowedItems & NETFLAG_DOCONVERTER?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+80), netgame->AllowedItems & NETFLAG_DOINVUL?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+86), netgame->AllowedItems & NETFLAG_DOCLOAK?"YES":"NO");
			gr_printf( FSPACX(275),FSPACY(y+92), netgame->AllowedItems & NETFLAG_DOAMMORACK?"YES":"NO");

			gr_set_current_canvas(NULL);
			break;

		default:
			break;
	}
	
	return 0;
}

void net_udp_show_game_rules(netgame_info *netgame)
{
	gr_set_current_canvas(NULL);

	window_create(&grd_curscreen->sc_canvas, (SWIDTH - FSPACX(320))/2, (SHEIGHT - FSPACY(200))/2, FSPACX(320), FSPACY(200), 
				  (int (*)(window *, d_event *, void *))show_game_rules_handler, netgame);
}

static int show_game_info_handler(newmenu *menu, d_event *event, netgame_info *netgame)
{
	if (event->type != EVENT_NEWMENU_SELECTED)
		return 0;
	
	if (newmenu_get_citem(menu) != 2)
		return 0;

	net_udp_show_game_rules(netgame);
	
	return 1;
}

int net_udp_show_game_info()
{
	char rinfo[512],*info=rinfo;
	int c;
	netgame_info *netgame = &Netgame;

	memset(info,0,sizeof(char)*256);

	info+=sprintf(info,"\nConnected to\n\"%s\"\n",netgame->game_name);

	if(!netgame->mission_title)
		info+=sprintf(info,"Descent2: CounterStrike");
	else
		info+=sprintf(info,"%s",netgame->mission_title);

	info+=sprintf (info," - Lvl %i",netgame->levelnum);
	info+=sprintf (info,"\n\nDifficulty: %s",MENU_DIFFICULTY_TEXT(netgame->difficulty));
	unsigned gamemode = netgame->gamemode;
	info+=sprintf (info,"\nGame Mode: %s",gamemode < (sizeof(GMNames) / sizeof(GMNames[0])) ? GMNames[gamemode] : "INVALID");
	info+=sprintf (info,"\nPlayers: %i/%i",netgame->numconnected,netgame->max_numplayers);

	c=nm_messagebox1("WELCOME", (int (*)(newmenu *, d_event *, void *))show_game_info_handler, netgame, 3, "JOIN GAME", "OBSERVE", "GAME INFO", "%s", rinfo);
	if (c==0)
		return 1;
	if (c == 1)
		return 2;
	//else if (c==1)
	// handled in above callback
	else
		return 0;
}

void net_udp_send_obs_quit()
{
	ubyte buf[UPID_OBSQUIT_SIZE];
	int len = 0;

	memset(&buf, 0, UPID_OBSQUIT_SIZE);

	buf[len] = UPID_OBSQUIT; len++;
	PUT_INTEL_INT(buf + len, netgame_token); len += 4;
	PUT_INTEL_INT(buf + len, my_player_token); len += 4;

	Assert(len == sizeof(buf));

	net_udp_send_to_player_direct(buf, sizeof(buf), 0);
}

void net_udp_process_obs_quit(ubyte *data, int data_len, struct _sockaddr sender_addr)
{
	int obsnum = -1;
	for(int i = 0; i < Netgame.max_numobservers; i++) {
		if (is_same_addr(&Netgame.observers[i].protocol.udp.addr, &sender_addr)) {
			obsnum = i;
		}
	}
	if (obsnum == -1) {
		drop_rx_packet(data, "not received from any observer ip");
		return;
	}
	memset(&Netgame.observers[obsnum], 0, sizeof(netplayer_info));
	multi_send_obs_update(1, 0);
}

/* ---------- mission switch (see mswitch.c) ---------- */

// Host: asks player pnum, or else observer obsnum, about switching to mission.
void net_udp_mswitch_send_query(int pnum, int obsnum, const char *mission, const ubyte *sha256)
{
	ubyte buf[UPID_MSWITCH_QUERY_SIZE];

	memset(buf, 0, sizeof(buf));
	buf[0] = UPID_MSWITCH_QUERY;
	PUT_INTEL_INT(buf + 1, netgame_token);
	strncpy((char *)buf + 5, mission, 8);
	memcpy(buf + 14, sha256, 32);
	if (pnum >= 0)
		net_udp_send_to_player(buf, sizeof(buf), pnum);
	else
		dxx_sendto(UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&Netgame.observers[obsnum].protocol.udp.addr, sizeof(struct _sockaddr));
}

// A player or observer tells the host how it stands (MSWITCH_*).
void net_udp_mswitch_send_status(int status)
{
	ubyte buf[UPID_MSWITCH_STATUS_SIZE];

	buf[0] = UPID_MSWITCH_STATUS;
	PUT_INTEL_INT(buf + 1, netgame_token);
	buf[5] = (ubyte)status;
	dxx_sendto(UDP_Socket[0], buf, sizeof(buf), 0, (struct sockaddr *)&Netgame.players[0].protocol.udp.addr, sizeof(struct _sockaddr));
}

static void net_udp_mswitch_process_status(ubyte *data, struct _sockaddr sender_addr)
{
	int i;

	for (i = 1; i < N_players; i++)
		if (Players[i].connected != CONNECT_DISCONNECTED && is_same_addr(&Netgame.players[i].protocol.udp.addr, &sender_addr))
		{
			mswitch_got_status(i, -1, data[5]);
			return;
		}
	for (i = 0; i < Netgame.max_numobservers; i++)
		if (Netgame.observers[i].connected && is_same_addr(&Netgame.observers[i].protocol.udp.addr, &sender_addr))
		{
			mswitch_got_status(-1, i, data[5]);
			return;
		}
	drop_rx_packet(data, "not received from any player or observer ip");
}

// Host: drops player pnum, or else observer obsnum, who can't follow the switch.
void net_udp_mswitch_drop(int pnum, int obsnum)
{
	if (pnum >= 0)
	{
		net_udp_dump_player(Netgame.players[pnum].protocol.udp.addr, player_tokens[pnum], DUMP_KICKED);
		return;
	}
	net_udp_dump_player(Netgame.observers[obsnum].protocol.udp.addr, 0, DUMP_KICKED);
	memset(&Netgame.observers[obsnum], 0, sizeof(netplayer_info));
	if (Netgame.numobservers)
		Netgame.numobservers--;
	multi_send_obs_update(1, 0);
}

// Host: the new mission is under way; tell whoever lists games.
void net_udp_mswitch_switched(void)
{
	net_udp_broadcast_game_info(UPID_GAME_INFO_LITE);
}

/* ---------- mission switch: the game's settings ---------- */

// The settings for the switch the host is setting up: a copy of the game's, put in place at the switch
// (net_udp_mswitch_apply), so nothing changes in the level being played meanwhile.
static netgame_info mswitch_ng;

typedef struct mswitch_opts
{
	int anarchy, team_anarchy, robot_anarchy, coop, capture, hoard, team_hoard, bounty, closed, refuse, maxnet, more, go;
	int was_coop;
	char maxtext[40];
} mswitch_opts;

// The game types played in teams, which are picked for them
static int mswitch_is_team(int gamemode)
{
	return gamemode == NETGAME_TEAM_ANARCHY || gamemode == NETGAME_CAPTURE_FLAG || gamemode == NETGAME_TEAM_HOARD;
}

static int mswitch_players_in(void)
{
	int i, n = 0;

	for (i = 0; i < N_players; i++)
		if (Players[i].connected != CONNECT_DISCONNECTED)
			n++;
	return n;
}

// The player limit, as when setting up a game: 4 in coop, else 7 if observers are allowed (they take the 8th place), else 8
static int mswitch_players_limit(void)
{
	return mswitch_ng.gamemode == NETGAME_COOPERATIVE ? 4 : Netgame.max_numobservers ? 7 : 8;
}

static int mswitch_options_handler(newmenu *menu, d_event *event, mswitch_opts *o)
{
	newmenu_item *m = newmenu_get_items(menu);
	int citem = newmenu_get_citem(menu), in;

	switch (event->type)
	{
		case EVENT_NEWMENU_CHANGED:
			if (m[o->anarchy].value)
				mswitch_ng.gamemode = NETGAME_ANARCHY;
			else if (m[o->team_anarchy].value)
				mswitch_ng.gamemode = NETGAME_TEAM_ANARCHY;
			else if (m[o->robot_anarchy].value)
				mswitch_ng.gamemode = NETGAME_ROBOT_ANARCHY;
			else if (m[o->coop].value)
				mswitch_ng.gamemode = NETGAME_COOPERATIVE;
			else if (m[o->capture].value)
				mswitch_ng.gamemode = NETGAME_CAPTURE_FLAG;
			else if (o->hoard && m[o->hoard].value)
				mswitch_ng.gamemode = NETGAME_HOARD;
			else if (o->team_hoard && m[o->team_hoard].value)
				mswitch_ng.gamemode = NETGAME_TEAM_HOARD;
			else if (m[o->bounty].value)
				mswitch_ng.gamemode = NETGAME_BOUNTY;
			if (mswitch_is_team(mswitch_ng.gamemode) && (citem == o->team_anarchy || citem == o->capture || (o->team_hoard && citem == o->team_hoard))
			    && !m[o->closed].value && !m[o->refuse].value)
			{
				m[o->refuse].value = 1;
				m[o->refuse - 1].value = 0;
				m[o->refuse - 2].value = 0;
			}
			if (m[o->closed].value)
				mswitch_ng.game_flags |= NETGAME_FLAG_CLOSED;
			else
				mswitch_ng.game_flags &= ~NETGAME_FLAG_CLOSED;
			mswitch_ng.RefusePlayers = m[o->refuse].value;
			// The player limit follows the game type: 4 at most in coop, and back to the full limit when leaving coop
			m[o->maxnet].max_value = mswitch_players_limit() - 2;
			if (o->was_coop && mswitch_ng.gamemode != NETGAME_COOPERATIVE && m[o->maxnet].value == 2)
				m[o->maxnet].value = m[o->maxnet].max_value;
			o->was_coop = mswitch_ng.gamemode == NETGAME_COOPERATIVE;
			if (m[o->maxnet].value > m[o->maxnet].max_value)
				m[o->maxnet].value = m[o->maxnet].max_value;
			mswitch_ng.max_numplayers = m[o->maxnet].value + 2;
			snprintf(o->maxtext, sizeof(o->maxtext), "Maximum players: %d", mswitch_ng.max_numplayers);
			break;

		case EVENT_NEWMENU_SELECTED:
			if (citem == o->more)
			{
				opts_ng = &mswitch_ng;
				opts_midgame = 1;
				net_udp_more_game_options();
				opts_ng = &Netgame;
				opts_midgame = 0;
				return 1;
			}
			if (citem != o->go)
				return 1;
			in = mswitch_players_in();
			if (mswitch_ng.gamemode == NETGAME_COOPERATIVE && in > 4)
			{
				nm_messagebox(TXT_SORRY, 1, TXT_OK, "Coop takes 4 players at most,\nand there are %d in the game.", in);
				return 1;
			}
			if (mswitch_ng.max_numplayers < in)
			{
				nm_messagebox(TXT_SORRY, 1, TXT_OK, "There are %d players in the game,\nso the most can't be fewer.", in);
				return 1;
			}
			if (mswitch_ng.gamemode == NETGAME_COOPERATIVE)
				mswitch_ng.KillGoal = mswitch_ng.PlayTimeAllowed = 0; // none in coop, as when setting it up
			if (mswitch_is_team(mswitch_ng.gamemode))
			{
				int picked;

				opts_ng = &mswitch_ng;
				opts_midgame = 1;
				picked = net_udp_select_teams();
				opts_ng = &Netgame;
				opts_midgame = 0;
				if (!picked)
					return 1;
			}
			return 0;

		default:
			break;
	}
	return 0;
}

// Host: the game's settings for a mission switch, before the mission is picked (its type decides which missions
// can be). 1 to go on.
int net_udp_mswitch_options(void)
{
	newmenu_item m[21];
	mswitch_opts o;
	int n = 0, gm, choice;

	mswitch_ng = Netgame;
	gm = mswitch_ng.gamemode;
	o.was_coop = gm == NETGAME_COOPERATIVE;

	m[n].type = NM_TYPE_TEXT; m[n].text = "Game type"; n++;
	o.anarchy = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = TXT_ANARCHY; m[n].value = gm == NETGAME_ANARCHY; m[n].group = 0; n++;
	o.team_anarchy = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = TXT_TEAM_ANARCHY; m[n].value = gm == NETGAME_TEAM_ANARCHY; m[n].group = 0; n++;
	o.robot_anarchy = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = TXT_ANARCHY_W_ROBOTS; m[n].value = gm == NETGAME_ROBOT_ANARCHY; m[n].group = 0; n++;
	o.coop = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = TXT_COOPERATIVE; m[n].value = gm == NETGAME_COOPERATIVE; m[n].group = 0; n++;
	o.capture = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = "Capture the flag"; m[n].value = gm == NETGAME_CAPTURE_FLAG; m[n].group = 0; n++;
	o.hoard = o.team_hoard = 0; // only with Hoard installed (0, the title, is never a radio)
	if (HoardEquipped())
	{
		o.hoard = n;
		m[n].type = NM_TYPE_RADIO; m[n].text = "Hoard"; m[n].value = gm == NETGAME_HOARD; m[n].group = 0; n++;
		o.team_hoard = n;
		m[n].type = NM_TYPE_RADIO; m[n].text = "Team Hoard"; m[n].value = gm == NETGAME_TEAM_HOARD; m[n].group = 0; n++;
	}
	o.bounty = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = "Bounty"; m[n].value = gm == NETGAME_BOUNTY; m[n].group = 0; n++;

	m[n].type = NM_TYPE_TEXT; m[n].text = ""; n++;
	m[n].type = NM_TYPE_RADIO; m[n].text = "Open game"; m[n].group = 1;
	m[n].value = !mswitch_ng.RefusePlayers && !(mswitch_ng.game_flags & NETGAME_FLAG_CLOSED); n++;
	o.closed = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = TXT_CLOSED_GAME; m[n].group = 1;
	m[n].value = !mswitch_ng.RefusePlayers && (mswitch_ng.game_flags & NETGAME_FLAG_CLOSED); n++;
	o.refuse = n;
	m[n].type = NM_TYPE_RADIO; m[n].text = "Restricted Game"; m[n].group = 1; m[n].value = mswitch_ng.RefusePlayers != 0; n++;

	m[n].type = NM_TYPE_TEXT; m[n].text = ""; n++;
	if (mswitch_ng.max_numplayers > mswitch_players_limit())
		mswitch_ng.max_numplayers = mswitch_players_limit();
	o.maxnet = n;
	snprintf(o.maxtext, sizeof(o.maxtext), "Maximum players: %d", mswitch_ng.max_numplayers);
	m[n].type = NM_TYPE_SLIDER; m[n].text = o.maxtext; m[n].value = mswitch_ng.max_numplayers - 2;
	m[n].min_value = 0; m[n].max_value = mswitch_players_limit() - 2; n++;

	m[n].type = NM_TYPE_TEXT; m[n].text = ""; n++;
	o.more = n;
	m[n].type = NM_TYPE_MENU; m[n].text = "Advanced options..."; n++;
	o.go = n;
	m[n].type = NM_TYPE_MENU; m[n].text = "Pick the mission..."; n++;

	Assert(n <= SDL_arraysize(m));
	choice = newmenu_do1(NULL, "Change Mission: game settings", n, m, (int (*)(newmenu *, d_event *, void *))mswitch_options_handler, &o, o.go);
	return choice == o.go;
}

// The game type and difficulty of the switch being set up (what everyone loads the new level with).
int net_udp_mswitch_gamemode(void)
{
	return mswitch_ng.gamemode;
}

int net_udp_mswitch_difficulty(void)
{
	return mswitch_ng.difficulty;
}

// Host, at the switch: the settings go into the game, and reach everyone with the sync for the new level.
// Only settings: not who's playing, nor the network (port, protocol, tracker), nor the scores.
void net_udp_mswitch_apply(void)
{
	netgame_info *n = &mswitch_ng;

	Netgame.gamemode = n->gamemode;
	Netgame.RefusePlayers = n->RefusePlayers;
	Netgame.difficulty = n->difficulty;
	Netgame.max_numplayers = n->max_numplayers;
	Netgame.game_flags = (Netgame.game_flags & ~(NETGAME_FLAG_CLOSED | NETGAME_FLAG_SHOW_MAP))
	                   | (n->game_flags & (NETGAME_FLAG_CLOSED | NETGAME_FLAG_SHOW_MAP));
	Netgame.team_vector = n->team_vector;
	memcpy(Netgame.team_name, n->team_name, sizeof(Netgame.team_name));
	memcpy(Netgame.team_color, n->team_color, sizeof(Netgame.team_color));
	Netgame.AllowedItems = n->AllowedItems;
	Netgame.ShowEnemyNames = n->ShowEnemyNames;
	Netgame.BrightPlayers = n->BrightPlayers;
	Netgame.KillGoal = n->KillGoal;
	Netgame.PlayTimeAllowed = n->PlayTimeAllowed;
	Netgame.control_invul_time = n->control_invul_time;
	Netgame.PacketsPerSec = n->PacketsPerSec;
	Netgame.NoFriendlyFire = n->NoFriendlyFire;
	Netgame.RespawnConcs = n->RespawnConcs;
	Netgame.AllowColoredLighting = n->AllowColoredLighting;
	Netgame.FairColors = n->FairColors;
	Netgame.BlackAndWhitePyros = n->BlackAndWhitePyros;
	Netgame.PrimaryDupFactor = n->PrimaryDupFactor;
	Netgame.SecondaryDupFactor = n->SecondaryDupFactor;
	Netgame.SecondaryCapFactor = n->SecondaryCapFactor;
	Netgame.SpawnStyle = n->SpawnStyle;
	Netgame.LowVulcan = n->LowVulcan;
	Netgame.AllowPreferredColors = n->AllowPreferredColors;
	Netgame.HomingUpdateRate = n->HomingUpdateRate;
	Netgame.AllowCustomModelsTextures = n->AllowCustomModelsTextures;
	Netgame.ReducedFlash = n->ReducedFlash;
	Netgame.GaussAmmoStyle = n->GaussAmmoStyle;
	Netgame.NewSpawnAlgorithm = n->NewSpawnAlgorithm;
	Netgame.Allow_marker_view = n->Allow_marker_view;
	Netgame.AlwaysLighting = n->AlwaysLighting;
	Netgame.BornWithBurner = n->BornWithBurner;
	Netgame.DarkSmartBlobs = n->DarkSmartBlobs;
	Netgame.DisableGaussSplash = n->DisableGaussSplash;
	Netgame.OriginalD1Weapons = n->OriginalD1Weapons;
	Netgame.RebalancedWeapons = n->RebalancedWeapons;
}

const char *net_udp_gamemode_name(int gamemode)
{
	switch (gamemode)
	{
		case NETGAME_ANARCHY: return TXT_ANARCHY;
		case NETGAME_TEAM_ANARCHY: return TXT_TEAM_ANARCHY;
		case NETGAME_ROBOT_ANARCHY: return TXT_ANARCHY_W_ROBOTS;
		case NETGAME_COOPERATIVE: return TXT_COOPERATIVE;
		case NETGAME_BOUNTY: return "Bounty";
		case NETGAME_CAPTURE_FLAG: return "Capture the flag";
		case NETGAME_HOARD: return "Hoard";
		case NETGAME_TEAM_HOARD: return "Team Hoard";
	}
	return "?";
}
