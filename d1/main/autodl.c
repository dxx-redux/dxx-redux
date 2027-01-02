/*
 * Auto-download: fetches a netgame's mission when the joining player doesn't have it. See autodl.h.
 *
 * It asks a mission API: DMDB's (https://descentmissiondb.com/api) unless -autodownload_api names
 * another site with the same API. Files are found by name or SHA-256. A host sends the SHA-256 of
 * its mission's HOG with the game info, so the joining player gets that exact mission; from an older
 * host only the name is known, and the player picks among the missions with that name.
 *
 * The download is the mission's file as its author uploaded it, usually a zip. It is mounted with
 * PhysFS (zip and 7z), and only mission files (by extension) are copied out, by their base name,
 * into missions/dmdb/<id>/ in the write directory. Nothing else in the archive is written, and no
 * path from the archive is used.
 */

#ifdef USE_AUTODL

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <SDL.h>
#include <SDL_thread.h>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#endif

#include "autodl.h"
#include "sha256.h"
#include "physfsx.h"
#include "newmenu.h"
#include "game.h"
#include "timer.h"
#include "console.h"
#include "text.h"
#include "strutil.h"
#include "vers_id.h"
#include "args.h"

#define AUTODL_GAME        "d1"
#define AUTODL_DIR         "missions/dmdb"
#define AUTODL_UNPACK      "autodl_unpack"
#define AUTODL_USER_AGENT  DESCENT_VERSION " (mission auto-download)"

#define MAX_API_BYTES       (1024 * 1024)         // an API answer
#define MAX_DOWNLOAD_BYTES  (256 * 1024 * 1024)   // a mission's download
#define MAX_FILE_BYTES      (64 * 1024 * 1024)    // one file unpacked from it
#define MAX_UNPACK_BYTES    (256 * 1024 * 1024)   // everything unpacked from it
#define MAX_CANDIDATES      8

/* ---------- which site ---------- */

// The API to ask (no trailing slash), and what to call its site.
static char api_base[256], site_name[64];

// Reads -autodownload_api. 0 if it isn't an http(s) address (the player has been told).
static int pick_site(void)
{
	const char *api = GameArg.MplAutoDownloadApi && GameArg.MplAutoDownloadApi[0] ? GameArg.MplAutoDownloadApi : AUTODL_API_DEFAULT;
	const char *host;
	size_t n;

	snprintf(api_base, sizeof(api_base), "%s", api);
	n = strlen(api_base);
	while (n && api_base[n - 1] == '/')
		api_base[--n] = 0;
	if (!strcmp(api_base, AUTODL_API_DEFAULT))
	{
		snprintf(site_name, sizeof(site_name), "DMDB");
		return 1;
	}
	if (d_strnicmp(api_base, "https://", 8) && d_strnicmp(api_base, "http://", 7))
	{
		nm_messagebox(NULL, 1, TXT_OK, "-autodownload_api needs an address\nthat starts with https:// or http://.");
		return 0;
	}
	// Another site: called by its host, so the player knows where a download comes from.
	host = strstr(api_base, "://") + 3;
	n = strcspn(host, "/:?#");
	if (!n)
	{
		nm_messagebox(NULL, 1, TXT_OK, "-autodownload_api has no host name.");
		return 0;
	}
	snprintf(site_name, sizeof(site_name), "%.*s", (int)(n < 60 ? n : 60), host);
	return 1;
}

/* ---------- HTTP ---------- */

// Receives the body as it arrives; returns 0 to stop the transfer.
typedef int (*http_sink)(void *ud, const void *data, size_t len, long long total);

#ifdef _WIN32

static wchar_t *widen(const char *s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = n > 0 ? malloc(n * sizeof(wchar_t)) : NULL;
	if (w)
		MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
	return w;
}

// GET url; returns the HTTP status, or 0 if there was no answer.
static int http_get(const char *url, http_sink sink, void *ud, int timeout_s)
{
	HINTERNET session = NULL, connect = NULL, request = NULL;
	URL_COMPONENTS uc;
	wchar_t host[256], path[2048];
	wchar_t *wurl = widen(url), *wagent = widen(AUTODL_USER_AGENT);
	DWORD status = 0, size = sizeof(status), len_total = 0, lsize = sizeof(len_total), avail, got;
	long long total = -1;
	char buf[16384];
	int ok = 1;

	if (!wurl || !wagent)
		goto done;
	memset(&uc, 0, sizeof(uc));
	uc.dwStructSize = sizeof(uc);
	uc.lpszHostName = host;
	uc.dwHostNameLength = sizeof(host) / sizeof(host[0]);
	uc.lpszUrlPath = path;
	uc.dwUrlPathLength = sizeof(path) / sizeof(path[0]);
	if (!WinHttpCrackUrl(wurl, 0, 0, &uc))
		goto done;

	session = WinHttpOpen(wagent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session)
		goto done;
	WinHttpSetTimeouts(session, 10000, 10000, timeout_s * 1000, timeout_s * 1000);
	connect = WinHttpConnect(session, host, uc.nPort, 0);
	if (!connect)
		goto done;
	request = WinHttpOpenRequest(connect, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
		uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
	if (!request)
		goto done;
	if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
		!WinHttpReceiveResponse(request, NULL))
		goto done;
	if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
		goto done;
	if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &len_total, &lsize, WINHTTP_NO_HEADER_INDEX))
		total = len_total;

	while (ok)
	{
		avail = 0;
		if (!WinHttpQueryDataAvailable(request, &avail))
		{
			status = 0;
			break;
		}
		if (!avail)
			break;
		if (avail > sizeof(buf))
			avail = sizeof(buf);
		got = 0;
		if (!WinHttpReadData(request, buf, avail, &got))
		{
			status = 0;
			break;
		}
		if (!got)
			break;
		ok = sink(ud, buf, got, total);
	}
	if (!ok)
		status = 0;

done:
	if (request) WinHttpCloseHandle(request);
	if (connect) WinHttpCloseHandle(connect);
	if (session) WinHttpCloseHandle(session);
	free(wurl);
	free(wagent);
	return (int)status;
}

#else

typedef struct curl_sink
{
	http_sink sink;
	void *ud;
	CURL *curl;
} curl_sink;

static size_t curl_write(char *data, size_t size, size_t nmemb, void *p)
{
	curl_sink *cs = p;
	curl_off_t total = -1;

	curl_easy_getinfo(cs->curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &total);
	return cs->sink(cs->ud, data, size * nmemb, total) ? size * nmemb : 0;
}

// GET url; returns the HTTP status, or 0 if there was no answer.
static int http_get(const char *url, http_sink sink, void *ud, int timeout_s)
{
	static int initialized = 0;
	CURL *curl;
	curl_sink cs;
	long status = 0;

	if (!initialized)
	{
		if (curl_global_init(CURL_GLOBAL_DEFAULT))
			return 0;
		initialized = 1;
	}
	curl = curl_easy_init();
	if (!curl)
		return 0;
	cs.sink = sink;
	cs.ud = ud;
	cs.curl = curl;
	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, AUTODL_USER_AGENT);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
	curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, (long)CURLPROTO_HTTPS);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, (long)timeout_s);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &cs);
	if (curl_easy_perform(curl) == CURLE_OK)
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(curl);
	return (int)status;
}

#endif

/* ---------- a small JSON reader, for the API's answers ---------- */

enum { J_NULL, J_FALSE, J_TRUE, J_NUM, J_STR, J_ARR, J_OBJ };

typedef struct jval
{
	int type;
	double num;
	char *str;          // J_STR
	int n;              // J_ARR, J_OBJ: number of children
	char **keys;        // J_OBJ
	struct jval *kids;  // J_ARR, J_OBJ
} jval;

typedef struct jparser
{
	const char *p, *end;
	int depth;
} jparser;

static void jfree(jval *v)
{
	int i;

	if (v->type == J_STR)
		free(v->str);
	if (v->type == J_ARR || v->type == J_OBJ)
	{
		for (i = 0; i < v->n; i++)
		{
			jfree(&v->kids[i]);
			if (v->keys)
				free(v->keys[i]);
		}
		free(v->kids);
		free(v->keys);
	}
	memset(v, 0, sizeof(*v));
}

static void jskip(jparser *jp)
{
	while (jp->p < jp->end && (*jp->p == ' ' || *jp->p == '\t' || *jp->p == '\n' || *jp->p == '\r'))
		jp->p++;
}

static int jhex(const char *p, unsigned *out)
{
	int i;

	*out = 0;
	for (i = 0; i < 4; i++)
	{
		char c = p[i];
		*out <<= 4;
		if (c >= '0' && c <= '9') *out |= c - '0';
		else if (c >= 'a' && c <= 'f') *out |= c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') *out |= c - 'A' + 10;
		else return 0;
	}
	return 1;
}

// A string, from just after its opening quote; NULL if malformed. \u escapes become UTF-8.
static char *jstring(jparser *jp)
{
	size_t cap = 32, len = 0;
	char *s = malloc(cap);

	if (!s)
		return NULL;
	while (jp->p < jp->end && *jp->p != '"')
	{
		unsigned c = (unsigned char)*jp->p++;
		if (c < 0x20)
			goto bad;
		if (c == '\\')
		{
			if (jp->p >= jp->end)
				goto bad;
			c = (unsigned char)*jp->p++;
			switch (c)
			{
				case 'b': c = '\b'; break;
				case 'f': c = '\f'; break;
				case 'n': c = '\n'; break;
				case 'r': c = '\r'; break;
				case 't': c = '\t'; break;
				case '"': case '\\': case '/': break;
				case 'u':
					if (jp->end - jp->p < 4 || !jhex(jp->p, &c))
						goto bad;
					jp->p += 4;
					if (c >= 0xd800 && c < 0xdc00 && jp->end - jp->p >= 6 && jp->p[0] == '\\' && jp->p[1] == 'u')
					{
						unsigned lo;
						if (jhex(jp->p + 2, &lo) && lo >= 0xdc00 && lo < 0xe000)
						{
							c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
							jp->p += 6;
						}
					}
					break;
				default:
					goto bad;
			}
		}
		if (len + 5 > cap)
		{
			char *t = realloc(s, cap *= 2);
			if (!t)
				goto bad;
			s = t;
		}
		if (c < 0x80)
			s[len++] = (char)c;
		else if (c < 0x800)
		{
			s[len++] = (char)(0xc0 | (c >> 6));
			s[len++] = (char)(0x80 | (c & 0x3f));
		}
		else if (c < 0x10000)
		{
			s[len++] = (char)(0xe0 | (c >> 12));
			s[len++] = (char)(0x80 | ((c >> 6) & 0x3f));
			s[len++] = (char)(0x80 | (c & 0x3f));
		}
		else
		{
			s[len++] = (char)(0xf0 | (c >> 18));
			s[len++] = (char)(0x80 | ((c >> 12) & 0x3f));
			s[len++] = (char)(0x80 | ((c >> 6) & 0x3f));
			s[len++] = (char)(0x80 | (c & 0x3f));
		}
	}
	if (jp->p >= jp->end)
		goto bad;
	jp->p++; // closing quote
	s[len] = 0;
	return s;
bad:
	free(s);
	return NULL;
}

static int jvalue(jparser *jp, jval *v);

// Appends a child to an array or object; returns it, or NULL when out of memory.
static jval *jpush(jval *v, char *key)
{
	jval *kids = realloc(v->kids, (v->n + 1) * sizeof(jval));
	if (!kids)
		return NULL;
	v->kids = kids;
	if (v->type == J_OBJ)
	{
		char **keys = realloc(v->keys, (v->n + 1) * sizeof(char *));
		if (!keys)
			return NULL;
		v->keys = keys;
		v->keys[v->n] = key;
	}
	memset(&v->kids[v->n], 0, sizeof(jval));
	return &v->kids[v->n++];
}

static int jvalue(jparser *jp, jval *v)
{
	memset(v, 0, sizeof(*v));
	jskip(jp);
	if (jp->p >= jp->end || jp->depth > 32)
		return 0;
	switch (*jp->p)
	{
		case '"':
			jp->p++;
			v->type = J_STR;
			return (v->str = jstring(jp)) != NULL;
		case '[':
		case '{':
		{
			int obj = *jp->p == '{';
			v->type = obj ? J_OBJ : J_ARR;
			jp->p++;
			jp->depth++;
			jskip(jp);
			if (jp->p < jp->end && *jp->p == (obj ? '}' : ']'))
			{
				jp->p++;
				jp->depth--;
				return 1;
			}
			for (;;)
			{
				char *key = NULL;
				jval *kid;
				if (obj)
				{
					jskip(jp);
					if (jp->p >= jp->end || *jp->p != '"')
						return 0;
					jp->p++;
					if (!(key = jstring(jp)))
						return 0;
					jskip(jp);
					if (jp->p >= jp->end || *jp->p != ':')
					{
						free(key);
						return 0;
					}
					jp->p++;
				}
				if (!(kid = jpush(v, key)))
				{
					free(key);
					return 0;
				}
				if (!jvalue(jp, kid))
					return 0;
				jskip(jp);
				if (jp->p < jp->end && *jp->p == ',')
				{
					jp->p++;
					continue;
				}
				if (jp->p < jp->end && *jp->p == (obj ? '}' : ']'))
				{
					jp->p++;
					jp->depth--;
					return 1;
				}
				return 0;
			}
		}
		case 't':
			if (jp->end - jp->p >= 4 && !strncmp(jp->p, "true", 4)) { jp->p += 4; v->type = J_TRUE; return 1; }
			return 0;
		case 'f':
			if (jp->end - jp->p >= 5 && !strncmp(jp->p, "false", 5)) { jp->p += 5; v->type = J_FALSE; return 1; }
			return 0;
		case 'n':
			if (jp->end - jp->p >= 4 && !strncmp(jp->p, "null", 4)) { jp->p += 4; v->type = J_NULL; return 1; }
			return 0;
		default:
		{
			char num[64];
			size_t n = 0;
			while (jp->p < jp->end && n < sizeof(num) - 1 && strchr("+-0123456789.eE", *jp->p))
				num[n++] = *jp->p++;
			num[n] = 0;
			if (!n)
				return 0;
			v->type = J_NUM;
			v->num = strtod(num, NULL);
			return 1;
		}
	}
}

static int jparse(const char *text, size_t len, jval *v)
{
	jparser jp;

	jp.p = text;
	jp.end = text + len;
	jp.depth = 0;
	if (!jvalue(&jp, v))
	{
		jfree(v);
		return 0;
	}
	return 1;
}

static const jval *jget(const jval *v, const char *key)
{
	int i;

	if (!v || v->type != J_OBJ)
		return NULL;
	for (i = 0; i < v->n; i++)
		if (!strcmp(v->keys[i], key))
			return &v->kids[i];
	return NULL;
}

static const char *jstr(const jval *v)
{
	return v && v->type == J_STR ? v->str : NULL;
}

static double jnum(const jval *v, double fallback)
{
	return v && v->type == J_NUM ? v->num : fallback;
}

/* ---------- the API ---------- */

typedef struct membuf
{
	char *data;
	size_t len, cap;
} membuf;

static int membuf_sink(void *ud, const void *data, size_t len, long long total)
{
	membuf *mb = ud;

	(void)total;
	if (mb->len + len + 1 > MAX_API_BYTES)
		return 0;
	if (mb->len + len + 1 > mb->cap)
	{
		size_t cap = mb->cap ? mb->cap : 4096;
		char *t;
		while (cap < mb->len + len + 1)
			cap *= 2;
		if (!(t = realloc(mb->data, cap)))
			return 0;
		mb->data = t;
		mb->cap = cap;
	}
	memcpy(mb->data + mb->len, data, len);
	mb->len += len;
	mb->data[mb->len] = 0;
	return 1;
}

typedef struct autodl_mission
{
	int id;
	char name[48];
	char authors[64];
	char year[8];
	char url[256];
	char download_url[256];
	char download_name[64];
	double download_size;
} autodl_mission;

// Text from the API, as the game's fonts can show it: printable ASCII only (anything else becomes '?'),
// cut to fit.
static void plain_text(char *out, size_t outlen, const char *in)
{
	size_t n = 0;

	if (!in)
		in = "";
	while (*in && n + 1 < outlen)
	{
		unsigned char c = (unsigned char)*in;
		if (c >= 0x80)
		{
			// one '?' for a whole UTF-8 sequence
			in++;
			while ((unsigned char)*in >= 0x80 && ((unsigned char)*in & 0xc0) == 0x80)
				in++;
			out[n++] = '?';
			continue;
		}
		out[n++] = (c >= 32 && c < 127) ? (char)c : ' ';
		in++;
	}
	out[n] = 0;
}

// The extension of a file name, lower case, without the dot ("" if none).
static void lower_ext(const char *name, char *out, size_t outlen)
{
	const char *dot = strrchr(name, '.');
	size_t i;

	out[0] = 0;
	if (!dot)
		return;
	for (i = 0; dot[1 + i] && i + 1 < outlen; i++)
		out[i] = (char)tolower((unsigned char)dot[1 + i]);
	out[i] = 0;
}

static int read_mission(const jval *m, autodl_mission *out)
{
	const jval *authors = jget(m, "authors"), *download = jget(m, "download");
	const char *released = jstr(jget(m, "released"));
	char list[256] = "";
	int i;

	memset(out, 0, sizeof(*out));
	out->id = (int)jnum(jget(m, "id"), 0);
	if (out->id <= 0 || !jstr(jget(download, "url")))
		return 0;
	plain_text(out->name, sizeof(out->name), jstr(jget(m, "name")));
	if (authors && authors->type == J_ARR)
		for (i = 0; i < authors->n && strlen(list) < sizeof(list) - 64; i++)
		{
			if (i)
				strcat(list, ", ");
			strncat(list, jstr(&authors->kids[i]) ? jstr(&authors->kids[i]) : "", 60);
		}
	plain_text(out->authors, sizeof(out->authors), list[0] ? list : "unknown");
	if (released && strlen(released) >= 4)
		snprintf(out->year, sizeof(out->year), "%.4s", released);
	plain_text(out->url, sizeof(out->url), jstr(jget(m, "url")));
	plain_text(out->download_url, sizeof(out->download_url), jstr(jget(download, "url")));
	plain_text(out->download_name, sizeof(out->download_name), jstr(jget(download, "name")));
	out->download_size = jnum(jget(download, "size"), -1);
	return 1;
}

// Percent-encodes s into out (everything but letters, digits and -._~).
static void url_encode(const char *s, char *out, size_t outlen)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t n = 0;

	for (; *s && n + 4 < outlen; s++)
	{
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~')
			out[n++] = (char)c;
		else
		{
			out[n++] = '%';
			out[n++] = hex[c >> 4];
			out[n++] = hex[c & 15];
		}
	}
	out[n] = 0;
}

// The missions the site has for this netgame, most downloaded first. Returns how many (up to max), or -1
// after telling the player what went wrong. With err, nothing is shown (so it can run on another thread)
// and what went wrong is written there instead.
static int find_missions(const char *mission_name, const ubyte *sha256, autodl_mission *found, int max, char *err, size_t errlen)
{
	char url[512], name[64], hex[SHA256_DIGEST_LEN * 2 + 1], msg[160];
	membuf mb = { NULL, 0, 0 };
	jval root;
	const jval *files;
	int status, by_hash = sha256 && !sha256_is_zero(sha256), count = 0, i, j;

	url_encode(mission_name, name, sizeof(name));
	if (by_hash)
	{
		sha256_hex(sha256, hex);
		snprintf(url, sizeof(url), "%s/files?sha256=%s&game=%s", api_base, hex, AUTODL_GAME);
	}
	else
		snprintf(url, sizeof(url), "%s/files?name=%s&game=%s", api_base, name, AUTODL_GAME);

	if (!err)
	{
		snprintf(msg, sizeof(msg), "Looking for the mission on %s...", site_name);
		show_boxed_message(msg, 0);
	}
	status = http_get(url, membuf_sink, &mb, 20);
	if (!err)
		con_printf(CON_DEBUG, "Auto-download: GET %s: %d\n", url, status);
	if (status == 429)
	{
		free(mb.data);
		if (err)
			snprintf(err, errlen, "%s is getting too many requests from your address", site_name);
		else
			nm_messagebox(NULL, 1, TXT_OK, "%s is getting too many requests\nfrom your address. Try again\nin a minute.", site_name);
		return -1;
	}
	if (status != 200 || !mb.data || !jparse(mb.data, mb.len, &root))
	{
		free(mb.data);
		if (err)
			snprintf(err, errlen, "couldn't reach %s (%s)", site_name, status ? "error" : "no answer");
		else
			nm_messagebox(NULL, 1, TXT_OK, "Couldn't reach %s to look for\nthe mission (%s).\nCheck your connection.", site_name, status ? "error" : "no answer");
		return -1;
	}
	free(mb.data);

	files = jget(&root, "files");
	for (i = 0; files && files->type == J_ARR && i < files->n && count < max; i++)
	{
		const jval *f = &files->kids[i];
		const char *fname = jstr(jget(f, "name"));
		char ext[8];
		autodl_mission m;

		if (!fname)
			continue;
		if (!by_hash)
		{
			// By name: the mission file or the HOG itself, not a file inside some other HOG.
			size_t stem = strlen(mission_name);
			lower_ext(fname, ext, sizeof(ext));
			if (jstr(jget(f, "inside")) || d_strnicmp(fname, mission_name, stem) || fname[stem] != '.' ||
				(strcmp(ext, "msn") && strcmp(ext, "mn2") && strcmp(ext, "hog")))
				continue;
		}
		if (!read_mission(jget(f, "mission"), &m))
			continue;
		for (j = 0; j < count; j++)
			if (found[j].id == m.id)
				break;
		if (j == count)
			found[count++] = m;
	}
	jfree(&root);
	return count;
}

/* ---------- downloading and unpacking ---------- */

typedef struct download
{
	PHYSFS_file *f;
	long long got;
	fix64 shown;
	const char *name;
} download;

static int download_sink(void *ud, const void *data, size_t len, long long total)
{
	download *d = ud;
	fix64 now = timer_query();

	if (d->got + (long long)len > MAX_DOWNLOAD_BYTES)
		return 0;
	if (PHYSFS_write(d->f, data, 1, (PHYSFS_uint32)len) != (PHYSFS_sint64)len)
		return 0;
	d->got += len;
	if (now - d->shown > F1_0 / 4)
	{
		char msg[256];
		if (total > 0)
			snprintf(msg, sizeof(msg), "Downloading %s from %s...\n%lld of %lld KB", d->name, site_name, d->got / 1024, total / 1024);
		else
			snprintf(msg, sizeof(msg), "Downloading %s from %s...\n%lld KB", d->name, site_name, d->got / 1024);
		show_boxed_message(msg, 0);
		d->shown = now;
	}
	return 1;
}

// The files a mission is made of, and the only ones unpacked.
static int is_mission_file(const char *ext)
{
	static const char *const exts[] = {
		"msn", "mn2", "hog", "rdl", "rl2", "sdl", "ham", "hxm", "hx1", "pog", "s11", "s22", "mvl",
		"txb", "tex", "dtx", "hmp", "ogg", "mp3", "wav", "png", NULL
	};
	int i;

	for (i = 0; exts[i]; i++)
		if (!strcmp(ext, exts[i]))
			return 1;
	return 0;
}

// A base name safe to write anywhere: letters, digits and . _ - only, not starting with a dot.
static int safe_name(const char *name)
{
	size_t n = strlen(name), i;

	if (!n || n > 64 || name[0] == '.')
		return 0;
	for (i = 0; i < n; i++)
		if (!isalnum((unsigned char)name[i]) && name[i] != '.' && name[i] != '_' && name[i] != '-')
			return 0;
	return 1;
}

typedef struct unpack
{
	char dest[PATH_MAX];
	long long total;
	int files, missions;
} unpack;

static int copy_file(const char *from, const char *to, unpack *u)
{
	PHYSFS_file *in, *out;
	char buf[16384];
	PHYSFS_sint64 n, size;
	int ok = 1;

	if (!(in = PHYSFS_openRead(from)))
		return 0;
	size = PHYSFS_fileLength(in);
	if (size < 0 || size > MAX_FILE_BYTES || u->total + size > MAX_UNPACK_BYTES)
	{
		PHYSFS_close(in);
		return 0;
	}
	if (!(out = PHYSFS_openWrite(to)))
	{
		PHYSFS_close(in);
		return 0;
	}
	while ((n = PHYSFS_read(in, buf, 1, sizeof(buf))) > 0)
		if (PHYSFS_write(out, buf, 1, (PHYSFS_uint32)n) != n)
		{
			ok = 0;
			break;
		}
	PHYSFS_close(in);
	PHYSFS_close(out);
	if (!ok)
		PHYSFS_delete(to);
	else
		u->total += size;
	return ok;
}

// Copies the mission files under dir (in the mounted download) into u->dest, flattened.
static void unpack_dir(const char *dir, unpack *u, int depth)
{
	char **list = PHYSFS_enumerateFiles(dir), **i;

	if (!list)
		return;
	for (i = list; *i; i++)
	{
		char from[PATH_MAX], to[PATH_MAX], ext[8];

		if (snprintf(from, sizeof(from), "%s/%s", dir, *i) >= (int)sizeof(from))
			continue;
		if (PHYSFS_isDirectory(from))
		{
			if (depth < 4)
				unpack_dir(from, u, depth + 1);
			continue;
		}
		lower_ext(*i, ext, sizeof(ext));
		if (!is_mission_file(ext) || !safe_name(*i))
			continue;
		if (snprintf(to, sizeof(to), "%s/%s", u->dest, *i) >= (int)sizeof(to) || PHYSFS_exists(to))
			continue; // the first file by that name wins
		if (copy_file(from, to, u))
		{
			u->files++;
			if (!strcmp(ext, "msn") || !strcmp(ext, "mn2"))
				u->missions++;
		}
	}
	PHYSFS_freeList(list);
}

// Whether the game can download and unpack m: 0 if not, with the reason in why (a line of text ending
// in a newline, then "Get it from <url>").
static int can_install(const autodl_mission *m, char *why, size_t whylen)
{
	char ext[8];

	lower_ext(m->download_name, ext, sizeof(ext));
	if (strcmp(ext, "zip") && strcmp(ext, "7z"))
	{
		snprintf(why, whylen, "%s is a .%s file, which the\ngame can't unpack. Get it from\n%s", m->name, ext[0] ? ext : "?", m->url);
		return 0;
	}
	if (m->download_size > MAX_DOWNLOAD_BYTES)
	{
		snprintf(why, whylen, "%s is too big to download\nin the game. Get it from\n%s", m->name, m->url);
		return 0;
	}
	return 1;
}

// Where m's download is kept until it's unpacked (dir: where it's unpacked to). 0 if the folder can't be made.
static int prepare_install(const autodl_mission *m, char *archive, size_t archivelen, char *dir, size_t dirlen)
{
	char ext[8];

	lower_ext(m->download_name, ext, sizeof(ext));
	snprintf(dir, dirlen, "%s/%d", AUTODL_DIR, m->id);
	snprintf(archive, archivelen, "%s/%d-download.%s", AUTODL_DIR, m->id, ext);
	return PHYSFS_mkdir(dir) != 0;
}

static int unpack_mission(const autodl_mission *m, const char *archive, const char *dir);

// Downloads the mission and unpacks it into missions/dmdb/<id>/. 1 on success; otherwise 0, and
// the player has been told why.
static int install_mission(const autodl_mission *m)
{
	char archive[PATH_MAX], dir[64], why[512];
	download d;
	int status;

	if (!can_install(m, why, sizeof(why)))
	{
		nm_messagebox(NULL, 1, TXT_OK, "%s", why);
		return 0;
	}
	if (!prepare_install(m, archive, sizeof(archive), dir, sizeof(dir)) || !(d.f = PHYSFS_openWrite(archive)))
	{
		nm_messagebox(NULL, 1, TXT_OK, "Couldn't save the mission in\n%s.", AUTODL_DIR);
		return 0;
	}
	d.got = 0;
	d.shown = 0;
	d.name = m->name;
	status = http_get(m->download_url, download_sink, &d, 300);
	PHYSFS_close(d.f);
	if (status != 200)
	{
		PHYSFS_delete(archive);
		nm_messagebox(NULL, 1, TXT_OK, "The download of %s failed.\nGet it from\n%s", m->name, m->url);
		return 0;
	}

	show_boxed_message("Unpacking the mission...", 0);
	if (!unpack_mission(m, archive, dir))
	{
		nm_messagebox(NULL, 1, TXT_OK, "The download of %s has no\nmission file the game can use.\nGet it from\n%s", m->name, m->url);
		return 0;
	}
	return 1;
}

// Unpacks the downloaded archive (in the write directory) into dir, deletes it, and notes where the
// mission came from. 1 if it held a mission file the game can use.
static int unpack_mission(const autodl_mission *m, const char *archive, const char *dir)
{
	char real[PATH_MAX], note[PATH_MAX];
	unpack u;
	PHYSFS_file *f;

	memset(&u, 0, sizeof(u));
	snprintf(u.dest, sizeof(u.dest), "%s", dir);
	PHYSFSX_getRealPath(archive, real);
	if (PHYSFS_mount(real, AUTODL_UNPACK, 0))
	{
		unpack_dir(AUTODL_UNPACK, &u, 0);
		PHYSFS_removeFromSearchPath(real);
	}
	PHYSFS_delete(archive);
	con_printf(CON_NORMAL, "Auto-download: unpacked %d files of %s (%s) into %s\n", u.files, m->name, m->url, dir);

	if (!u.missions)
		return 0;

	// Where it came from, for the player and for its authors' credit.
	snprintf(note, sizeof(note), "%s/dmdb.txt", dir);
	if ((f = PHYSFS_openWrite(note)))
	{
		char text[512];
		int n = snprintf(text, sizeof(text), "%s\nby %s\n\nDownloaded from %s:\n%s\n", m->name, m->authors,
			strcmp(site_name, "DMDB") ? site_name : "DMDB, the Descent Mission Database", m->url);
		if (n > 0)
			PHYSFS_write(f, text, 1, n < (int)sizeof(text) ? n : (int)sizeof(text) - 1);
		PHYSFS_close(f);
	}
	return 1;
}

/* ---------- asking the player ---------- */

static void size_text(double bytes, char *out, size_t outlen)
{
	if (bytes < 0)
		snprintf(out, outlen, "size unknown");
	else if (bytes < 1024 * 1024)
		snprintf(out, outlen, "%d KB", (int)((bytes + 1023) / 1024));
	else
		snprintf(out, outlen, "%.1f MB", bytes / (1024 * 1024));
}

int autodl_fetch_mission(const char *mission_name, const ubyte *sha256)
{
	autodl_mission found[MAX_CANDIDATES];
	int count, pick = 0;
	char size[32];

	if (!mission_name || !mission_name[0] || !PHYSFS_getWriteDir() || !pick_site())
		return 0;

	count = find_missions(mission_name, sha256, found, MAX_CANDIDATES, NULL, 0);
	if (count == 0 && sha256 && !sha256_is_zero(sha256))
	{
		// The site doesn't have the host's exact HOG (it may have been repacked or edited): the missions
		// with that name may still be it, and the level checksum check says if it isn't.
		sha256 = NULL;
		count = find_missions(mission_name, NULL, found, MAX_CANDIDATES, NULL, 0);
	}
	if (count < 0)
		return 0;
	if (count == 0)
	{
		nm_messagebox(NULL, 1, TXT_OK, "The mission for that netgame\n(%s) is not installed, and\n%s doesn't have it either.", mission_name, site_name);
		return 0;
	}

	if (count == 1 || (sha256 && !sha256_is_zero(sha256)))
	{
		// One mission, or the host's exact HOG (the most downloaded mission that has it).
		size_text(found[0].download_size, size, sizeof(size));
		if (nm_messagebox(site_name, 2, "Download", "Cancel",
			"The mission for that netgame\nis not installed.\n\n%s has %s\nby %s%s%s (%s).\n\nDownload it?",
			site_name, found[0].name, found[0].authors, found[0].year[0] ? ", " : "", found[0].year, size) != 0)
			return 0;
	}
	else
	{
		// Only the name is known, and several missions have it: the player picks.
		newmenu_item items[MAX_CANDIDATES];
		char labels[MAX_CANDIDATES][128];
		char subtitle[192];
		int i;

		for (i = 0; i < count; i++)
		{
			snprintf(labels[i], sizeof(labels[i]), "%s by %.30s%s%s%s", found[i].name, found[i].authors,
				found[i].year[0] ? " (" : "", found[i].year, found[i].year[0] ? ")" : "");
			memset(&items[i], 0, sizeof(items[i]));
			items[i].type = NM_TYPE_MENU;
			items[i].text = labels[i];
		}
		snprintf(subtitle, sizeof(subtitle), "The mission for that netgame (%s)\nis not installed. %s has these:", mission_name, site_name);
		pick = newmenu_do("Download a mission", subtitle, count, items, NULL, NULL);
		if (pick < 0 || pick >= count)
			return 0;
	}

	return install_mission(&found[pick]);
}

/* ---------- in the background ---------- */

// For a host's mission switch, the player keeps playing while the mission is found and downloaded: that
// HTTP runs on a thread of its own, which writes the download with stdio (not PhysFS) and shows nothing.
// Asking the player, and unpacking, are the main thread's (autodl_bg_*).

static struct
{
	SDL_Thread *thread;
	volatile int state;        // AUTODL_BG_*
	volatile int cancel;
	char mission_name[16];
	ubyte sha256[SHA256_DIGEST_LEN];
	autodl_mission m;
	char archive[PATH_MAX], dir[64], real[PATH_MAX];
	volatile long long got, total;
	char error[512];
} bg;

static int bg_lookup_thread(void *unused)
{
	autodl_mission found[MAX_CANDIDATES];
	int count;

	(void)unused;
	count = find_missions(bg.mission_name, bg.sha256, found, MAX_CANDIDATES, bg.error, sizeof(bg.error));
	if (count == 0 && !sha256_is_zero(bg.sha256))
		// Not the host's exact HOG: the most downloaded mission with that name (as autodl_fetch_mission).
		count = find_missions(bg.mission_name, NULL, found, MAX_CANDIDATES, bg.error, sizeof(bg.error));
	if (count < 0)
		bg.state = AUTODL_BG_FAILED;
	else if (count == 0)
	{
		snprintf(bg.error, sizeof(bg.error), "%s doesn't have it", site_name);
		bg.state = AUTODL_BG_FAILED;
	}
	else if (!can_install(&found[0], bg.error, sizeof(bg.error)))
		bg.state = AUTODL_BG_FAILED;
	else
	{
		bg.m = found[0];
		bg.state = AUTODL_BG_FOUND;
	}
	return 0;
}

typedef struct bg_file
{
	FILE *f;
} bg_file;

static int bg_file_sink(void *ud, const void *data, size_t len, long long total)
{
	bg_file *bf = ud;

	if (bg.cancel || bg.got + (long long)len > MAX_DOWNLOAD_BYTES)
		return 0;
	if (fwrite(data, 1, len, bf->f) != len)
		return 0;
	bg.total = total;
	bg.got += len;
	return 1;
}

static int bg_download_thread(void *unused)
{
	bg_file bf;
	int status = 0;

	(void)unused;
	if ((bf.f = fopen(bg.real, "wb")))
	{
		status = http_get(bg.m.download_url, bg_file_sink, &bf, 300);
		if (fclose(bf.f))
			status = 0;
	}
	if (status == 200 && !bg.cancel)
		bg.state = AUTODL_BG_DOWNLOADED;
	else
	{
		snprintf(bg.error, sizeof(bg.error), "the download of %s failed", bg.m.name);
		bg.state = AUTODL_BG_FAILED;
	}
	return 0;
}

// Joins a thread that has finished its part.
static void bg_reap(void)
{
	if (bg.thread && bg.state != AUTODL_BG_LOOKING && bg.state != AUTODL_BG_DOWNLOADING)
	{
		SDL_WaitThread(bg.thread, NULL);
		bg.thread = NULL;
	}
}

int autodl_bg_start(const char *mission_name, const ubyte *sha256)
{
	autodl_bg_cancel();
	memset(&bg, 0, sizeof(bg));
	if (!mission_name || !mission_name[0] || !PHYSFS_getWriteDir() || !pick_site())
		return 0;
	snprintf(bg.mission_name, sizeof(bg.mission_name), "%s", mission_name);
	if (sha256)
		memcpy(bg.sha256, sha256, SHA256_DIGEST_LEN);
	bg.state = AUTODL_BG_LOOKING;
	if (!(bg.thread = SDL_CreateThread(bg_lookup_thread, NULL)))
	{
		bg.state = AUTODL_BG_IDLE;
		return 0;
	}
	return 1;
}

int autodl_bg_state(void)
{
	bg_reap();
	return bg.state;
}

void autodl_bg_describe(char *out, size_t outlen)
{
	char size[32];

	size_text(bg.m.download_size, size, sizeof(size));
	snprintf(out, outlen, "%s has %s\nby %s%s%s (%s).", site_name, bg.m.name, bg.m.authors, bg.m.year[0] ? ", " : "", bg.m.year, size);
}

int autodl_bg_download(void)
{
	PHYSFS_file *f;

	bg_reap();
	if (bg.state != AUTODL_BG_FOUND)
		return 0;
	// The empty file is made with PhysFS so its real path is known; the thread writes it with stdio.
	if (!prepare_install(&bg.m, bg.archive, sizeof(bg.archive), bg.dir, sizeof(bg.dir)) || !(f = PHYSFS_openWrite(bg.archive)))
	{
		snprintf(bg.error, sizeof(bg.error), "couldn't save the mission in %s", AUTODL_DIR);
		bg.state = AUTODL_BG_FAILED;
		return 0;
	}
	PHYSFS_close(f);
	PHYSFSX_getRealPath(bg.archive, bg.real);
	bg.got = 0;
	bg.total = -1;
	bg.state = AUTODL_BG_DOWNLOADING;
	if (!(bg.thread = SDL_CreateThread(bg_download_thread, NULL)))
	{
		PHYSFS_delete(bg.archive);
		snprintf(bg.error, sizeof(bg.error), "couldn't start the download");
		bg.state = AUTODL_BG_FAILED;
		return 0;
	}
	return 1;
}

void autodl_bg_progress(long long *got, long long *total)
{
	*got = bg.got;
	*total = bg.total;
}

int autodl_bg_finish(void)
{
	bg_reap();
	if (bg.state != AUTODL_BG_DOWNLOADED)
		return 0;
	if (!unpack_mission(&bg.m, bg.archive, bg.dir))
	{
		snprintf(bg.error, sizeof(bg.error), "the download of %s has no mission file the game can use", bg.m.name);
		bg.state = AUTODL_BG_FAILED;
		return 0;
	}
	bg.state = AUTODL_BG_DONE;
	return 1;
}

const char *autodl_bg_error(void)
{
	return bg.error;
}

void autodl_bg_cancel(void)
{
	if (bg.thread)
	{
		// The lookup can't be stopped, but takes 20 seconds at most; a download stops at its next piece.
		bg.cancel = 1;
		SDL_WaitThread(bg.thread, NULL);
		bg.thread = NULL;
	}
	if (bg.archive[0] && bg.state != AUTODL_BG_DONE)
		PHYSFS_delete(bg.archive);
	bg.archive[0] = 0;
	bg.state = AUTODL_BG_IDLE;
}

#endif
