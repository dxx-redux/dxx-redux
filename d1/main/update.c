/*
 *
 * Finds out if there's a newer release, says so on the main menu, and gets it when the player wants it.
 * GitHub sends releases/latest on to releases/tag/v<newest>, so where it points is all there is to read.
 *
 * On Windows the game downloads the release's zip into a folder of its own next to the program, unpacks it there, swaps
 * the files and starts again. Windows doesn't let a running program be overwritten, but it can be moved out of the way.
 * The old files stay until the new game runs. If the swap is stopped halfway, the next start puts them back.
 * If the game's folder can't be written to, and anywhere else than on Windows, it's the download page in the browser.
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x800
#endif
#else
#include <unistd.h>
#endif

#include <SDL.h>
#include <SDL_thread.h>

#include "physfsx.h"
#include "pstypes.h"
#include "console.h"
#include "gr.h"
#include "gamefont.h"
#include "key.h"
#include "mouse.h"
#include "newmenu.h"
#include "update.h"
#include "vers_id.h"

#define GAME "d1x-redux" // the program's name, and how the names of its downloads start
#define SITE "github.com"
#define RELEASES "/dxx-redux/dxx-redux/releases"
#define LATEST RELEASES "/latest"
#define TAG "/releases/tag/v"

static char newest_name[20]; // what's after the v in its tag. The download needs it as it is: 1.3.0 isn't 1.3 there
static volatile int newest; // its number(), written last, so the menu can read both while the other thread writes them

// 1.1 is 1001000 and 1.1.2 is 1001002. 0 if it isn't a version
static int number(const char *version)
{
	int major = 0, minor = 0, micro = 0;

	if (sscanf(version, "%3d.%3d.%3d", &major, &minor, &micro) < 2 || major < 0 || minor < 0 || micro < 0)
		return 0;
	return major * 1000000 + minor * 1000 + micro;
}

// The newer version's name, or NULL: there's none, no answer yet, or no internet
static const char *newer(void)
{
	return newest > number(VERSION) ? newest_name : NULL;
}

#ifdef _WIN32

typedef struct web
{
	HINTERNET web, site, page;
} web;

static void web_close(web *w)
{
	if (w->page)
		WinHttpCloseHandle(w->page);
	if (w->site)
		WinHttpCloseHandle(w->site);
	if (w->web)
		WinHttpCloseHandle(w->web);
}

// Asks the site for a page. 0 if it doesn't answer; web_close() it either way
static int web_open(web *w, const WCHAR *how, const WCHAR *path, DWORD without)
{
	memset(w, 0, sizeof(*w));
	w->web = WinHttpOpen(L"DXX-Redux", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
	if (!w->web) // before Windows 8.1, which don't use what GitHub needs unless they're told to either
	{
		DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;

		w->web = WinHttpOpen(L"DXX-Redux", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
		if (!w->web)
			return 0;
		WinHttpSetOption(w->web, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof(tls));
	}
	WinHttpSetTimeouts(w->web, 10000, 10000, 10000, 10000);
	w->site = WinHttpConnect(w->web, L"" SITE, INTERNET_DEFAULT_HTTPS_PORT, 0);
	if (w->site)
		w->page = WinHttpOpenRequest(w->site, how, path, NULL, NULL, NULL, WINHTTP_FLAG_SECURE);
	return w->page && (!without || WinHttpSetOption(w->page, WINHTTP_OPTION_DISABLE_FEATURE, &without, sizeof(without))) &&
		WinHttpSendRequest(w->page, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(w->page, NULL);
}

// Where the page points, or "" if it can't be read
static void ask(char *answer, int size)
{
	WCHAR to[1000];
	DWORD bytes = sizeof(to);
	web w;

	if (web_open(&w, L"HEAD", L"" LATEST, WINHTTP_DISABLE_REDIRECTS) &&
		WinHttpQueryHeaders(w.page, WINHTTP_QUERY_LOCATION, NULL, to, &bytes, NULL))
		WideCharToMultiByte(CP_UTF8, 0, to, -1, answer, size, NULL, NULL);
	web_close(&w);
}

static void open_page(void)
{
	ShellExecuteW(NULL, L"open", L"https://" SITE LATEST, NULL, NULL, SW_SHOWNORMAL);
}

static WCHAR here[MAX_PATH]; // the game's folder, or "" if it can't be told
static WCHAR me[MAX_PATH]; // the program in it. Players can rename it, and it keeps that name

// Folders, from the game's own
#define GAMES L""
#define UPDATE L"\\" L"" GAME L"-update"
#define NEW UPDATE L"\\new" // what was in the zip
#define OLD UPDATE L"\\old" // the files those replace
#define TRASH UPDATE L"\\trash" // what's no use any more, but this game may be running from
// Files in UPDATE
#define ZIP L"download.zip"
#define WAS L"was" // which program is updated, and what it was like before
#define DONE L"done" // it's there when all files are replaced. The new version looks for it, so it can't get another name
#define BUSY L"busy.exe" // see claim()

// 0 if it's too long
static int join(WCHAR *path, const WCHAR *base, const WCHAR *folder, const WCHAR *name)
{
	int n = _snwprintf(path, MAX_PATH, L"%ls%ls%ls%ls", base, folder, *name ? L"\\" : L"", name);

	return n > 0 && n < MAX_PATH;
}

// The name of something in a folder, L"" being the one all names start from
static int inside(WCHAR *name, const WCHAR *folder, const WCHAR *file)
{
	if (*folder)
		return join(name, folder, L"", file);
	wcscpy(name, file);
	return 1;
}

static int exists(const WCHAR *folder, const WCHAR *name)
{
	WCHAR path[MAX_PATH];

	return join(path, here, folder, name) && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static void remove_file(const WCHAR *path)
{
	SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL); // or it stays if it's read-only
	DeleteFileW(path);
}

static void remove_folder(const WCHAR *folder)
{
	WCHAR path[MAX_PATH];
	WIN32_FIND_DATAW f;
	HANDLE h;

	if (join(path, folder, L"", L"*") && (h = FindFirstFileW(path, &f)) != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..") || !join(path, folder, L"", f.cFileName))
				continue;
			if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				remove_file(path);
			else if (!(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
				remove_folder(path);
		} while (FindNextFileW(h, &f));
		FindClose(h);
	}
	RemoveDirectoryW(folder);
}

static void make_folders_for(WCHAR *path)
{
	WCHAR *p;

	for (p = path + wcslen(here) + 1; (p = wcschr(p, L'\\')); p++)
	{
		*p = 0;
		CreateDirectoryW(path, NULL);
		*p = L'\\';
	}
}

// Virus scanners keep new files open for a moment, or are about to remove them. 0 if this isn't that, or it takes too long
static int wait_for_scanner(int tries)
{
	DWORD error = GetLastError();

	if (tries >= 40 || (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED && error != ERROR_VIRUS_INFECTED))
		return 0;
	Sleep(50); // not SDL_Delay(), restart() comes here after SDL_Quit()
	return 1;
}

static int can_move(const WCHAR *from, const WCHAR *name)
{
	WCHAR path[MAX_PATH];
	HANDLE h;
	int tries = 0;

	if (!join(path, here, from, name))
		return 0;
	while ((h = CreateFileW(path, DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0,
		NULL)) == INVALID_HANDLE_VALUE)
		if (!wait_for_scanner(tries++))
			return 0;
	CloseHandle(h);
	return 1;
}

static int move(const WCHAR *from, const WCHAR *to, const WCHAR *name)
{
	WCHAR a[MAX_PATH], b[MAX_PATH];
	int tries = 0;

	if (!join(a, here, from, name) || !join(b, here, to, name))
		return 0;
	make_folders_for(b);
	while (!MoveFileW(a, b))
		if (!wait_for_scanner(tries++))
			return 0;
	return 1;
}

static HANDLE busy = INVALID_HANDLE_VALUE;

// Makes UPDATE this copy's until release(), or until it's gone. 0 if it can't be written to, or if another copy has it:
// then GetLastError() is ERROR_SHARING_VIOLATION.
// The file is an .exe because Windows lets old programs think they can write to Program Files, but not for those
static int claim(void)
{
	WCHAR folder[MAX_PATH], path[MAX_PATH];
	DWORD error;

	if (busy != INVALID_HANDLE_VALUE)
		return 1;
	SetLastError(0);
	if (!*here || !join(folder, here, UPDATE, L"") || !join(path, here, UPDATE, BUSY))
		return 0;
	CreateDirectoryW(folder, NULL);
	busy = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, NULL);
	if (busy != INVALID_HANDLE_VALUE)
		return 1;
	error = GetLastError();
	RemoveDirectoryW(folder); // it stays if there's something in it
	SetLastError(error);
	return 0;
}

static void release(void)
{
	WCHAR folder[MAX_PATH];

	if (busy == INVALID_HANDLE_VALUE)
		return;
	CloseHandle(busy);
	busy = INVALID_HANDLE_VALUE;
	if (join(folder, here, UPDATE, L""))
		RemoveDirectoryW(folder);
}

typedef struct program
{
	WCHAR name[MAX_PATH];
	DWORD size_high, size_low;
	FILETIME time;
} program;

// What a program in the game's folder looks like. 0 if it isn't there
static int look_at(program *p, const WCHAR *name)
{
	WCHAR path[MAX_PATH];
	WIN32_FILE_ATTRIBUTE_DATA d;

	memset(p, 0, sizeof(*p));
	wcscpy(p->name, name);
	if (!join(path, here, GAMES, name) || !GetFileAttributesExW(path, GetFileExInfoStandard, &d))
		return 0;
	p->size_high = d.nFileSizeHigh;
	p->size_low = d.nFileSizeLow;
	p->time = d.ftLastWriteTime;
	return 1;
}

static int same(const program *a, const program *b)
{
	return a->size_high == b->size_high && a->size_low == b->size_low && !memcmp(&a->time, &b->time, sizeof(a->time));
}

static int write_was(void)
{
	WCHAR path[MAX_PATH];
	HANDLE f;
	DWORD n = 0;
	program p;
	int ok;

	if (!look_at(&p, me) || !join(path, here, UPDATE, WAS))
		return 0;
	f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (f == INVALID_HANDLE_VALUE)
		return 0;
	ok = WriteFile(f, &p, sizeof(p), &n, NULL) && n == sizeof(p) && FlushFileBuffers(f);
	return CloseHandle(f) && ok;
}

static int write_done(void)
{
	WCHAR path[MAX_PATH];
	HANDLE f;

	if (!join(path, here, UPDATE, DONE))
		return 0;
	f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	return f != INVALID_HANDLE_VALUE && CloseHandle(f);
}

enum { NO, YES, CANT_TELL };

// Do the files in OLD belong in the game's folder? Not if all of them were replaced. If the swap was stopped they do,
// unless the player has put another version there since: then the program, which is replaced last, is there but isn't the
// one from before. The running program may be another one in the same folder
static int old_belong(void)
{
	WCHAR path[MAX_PATH];
	HANDLE f;
	DWORD n = 0;
	program was, is;

	if (exists(UPDATE, DONE))
		return NO;
	if (!exists(UPDATE, WAS) || !join(path, here, UPDATE, WAS))
		return YES;
	f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE)
		return CANT_TELL;
	if (!ReadFile(f, &was, sizeof(was), &n, NULL))
	{
		CloseHandle(f);
		return CANT_TELL;
	}
	CloseHandle(f);
	if (n != sizeof(was) || !*was.name || was.name[MAX_PATH - 1])
		return YES;
	return !look_at(&is, was.name) || same(&was, &is) ? YES : NO;
}

// Moves the files in a folder of OLD, L"" being OLD itself, back into the game's, and removes it. What's there goes to trash
static int put_back(const WCHAR *folder, const WCHAR *trash)
{
	WCHAR path[MAX_PATH], name[MAX_PATH];
	WIN32_FIND_DATAW f;
	HANDLE h;
	int ok = 1;

	if (!inside(name, folder, L"*") || !join(path, here, OLD, name))
		return 0;
	h = FindFirstFileW(path, &f);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L".."))
				continue;
			if (!inside(name, folder, f.cFileName))
				ok = 0;
			else if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				ok = put_back(name, trash) && ok;
			else
				ok = (!exists(GAMES, name) || move(GAMES, trash, name)) && move(OLD, GAMES, name) && ok;
		} while (FindNextFileW(h, &f));
		FindClose(h);
	}
	return join(path, here, OLD, folder) && RemoveDirectoryW(path) && ok; // it's only removed if it's empty
}

// Leaves UPDATE ready for an update, after one or after one that went wrong. belong is old_belong(), or YES for who knows.
// 0 if it can't, yet. Trash may stay: files in use can be moved but not removed. Only for who has claim()ed it
static int tidy(int belong)
{
	WCHAR path[MAX_PATH], trash[60];

	if (join(path, here, UPDATE, ZIP))
		remove_file(path);
	if (exists(OLD, L""))
	{
		if (belong == YES)
		{
			_snwprintf(trash, sizeof(trash) / sizeof(*trash), TRASH L"\\%lu", GetTickCount()); // its own, or names clash
			put_back(L"", trash);
		}
		else if (belong == NO && join(path, here, OLD, L""))
			remove_folder(path);
	}
	if (join(path, here, TRASH, L""))
		remove_folder(path);
	if (exists(OLD, L""))
		return 0; // and WAS and DONE stay, old_belong() needs them
	if (join(path, here, NEW, L""))
		remove_folder(path);
	if (join(path, here, UPDATE, WAS))
		remove_file(path);
	if (join(path, here, UPDATE, DONE))
		remove_file(path);
	return !exists(NEW, L"") && !exists(UPDATE, DONE);
}

// The game that was updated closes 3 seconds after this one starts, or later if this one shows a message box: see start().
// Its files can't go before that
static void tidy_at_start(void)
{
	int tries;

	for (tries = 0; tries < 20 && *here && exists(UPDATE, L""); tries++)
	{
		if (tries)
			Sleep(250);
		if (claim())
		{
			tidy(old_belong());
			release();
		}
	}
	if (tries)
		SetErrorMode(0); // start() changed it for this game too
}

static void find_myself(void)
{
	DWORD n = GetModuleFileNameW(NULL, here, MAX_PATH);
	WCHAR *slash;

	if (!n || n >= MAX_PATH || !(slash = wcsrchr(here, L'\\')))
	{
		*here = 0;
		return;
	}
	wcscpy(me, slash + 1);
	*slash = 0;
}

enum { GETTING, GOT_IT, NO_FOLDER, OTHER_COPY, FAILED };

typedef struct job
{
	char version[20], text[40];
	volatile int state, percent, stop;
	SDL_Thread *thread;
	struct job *before; // the last one. If that was cancelled, it may not have noticed yet
} job;

static const char *volatile problem; // for the log

// Downloads the zip for this kind of program, see "Making a release" in README.md
static int download(job *j, const WCHAR *file)
{
	static BYTE part[65536];
	WCHAR page[200];
	HANDLE f;
	DWORD status = 0, total = 0, size = sizeof(DWORD), have = 0, n, written;
	int ok, length = _snwprintf(page, sizeof(page) / sizeof(*page), L"" RELEASES "/download/v%hs/" GAME "-%hs%ls.zip",
		j->version, j->version, sizeof(void *) == 4 ? L"-x86" : L"");
	web w;

	if (length <= 0 || length >= (int)(sizeof(page) / sizeof(*page)))
		return 0;
	f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (f == INVALID_HANDLE_VALUE)
		return 0;
	ok = web_open(&w, L"GET", page, 0) &&
		WinHttpQueryHeaders(w.page, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size, NULL) &&
		status == 200 && (size = sizeof(DWORD)) &&
		WinHttpQueryHeaders(w.page, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, NULL, &total, &size, NULL) && total;
	while (ok && have < total)
	{
		ok = !j->stop && WinHttpReadData(w.page, part, sizeof(part), &n) && n &&
			WriteFile(f, part, n, &written, NULL) && written == n;
		if (ok)
			have += n;
		j->percent = (int)(have * 100.0 / total);
	}
	web_close(&w);
	return CloseHandle(f) && ok && have == total;
}

static int get_zip(void *data)
{
	job *j = data;
	WCHAR file[MAX_PATH];

	if (j->before)
	{
		SDL_WaitThread(j->before->thread, NULL);
		free(j->before);
	}
	problem = "the folder " GAME "-update next to the game can't be used";
	if (!claim())
	{
		j->state = GetLastError() == ERROR_SHARING_VIOLATION ? OTHER_COPY : NO_FOLDER;
		return 0;
	}
	if (tidy(old_belong()))
	{
		problem = "the download failed";
		if (!j->stop && join(file, here, UPDATE, ZIP) && download(j, file))
		{
			j->state = GOT_IT; // the folder stays claimed
			return 0;
		}
		tidy(old_belong());
	}
	release();
	j->state = FAILED;
	return 0;
}

static WCHAR (*files)[MAX_PATH]; // what was in the zip, from the game's folder. The program is last
static int num_files;

static int unpack_file(const char *from, const WCHAR *name)
{
	static BYTE part[65536];
	WCHAR path[MAX_PATH];
	PHYSFS_file *in;
	PHYSFS_sint64 left;
	HANDLE out;
	DWORD n, written;
	void *more = realloc(files, (num_files + 1) * sizeof(*files));
	int ok;

	if (!more)
		return 0;
	files = more;
	wcscpy(files[num_files], name);
	// put_back() may have to move it to a longer path than NEW. Windows doesn't make folders with more than 247 characters
	if (!join(path, here, TRASH L"\\4294967295", name) || wcslen(path) > 247)
		return 0;
	if (!join(path, here, NEW, name) || !(in = PHYSFS_openRead(from)))
		return 0;
	make_folders_for(path);
	out = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (out == INVALID_HANDLE_VALUE)
	{
		PHYSFS_close(in);
		return 0;
	}
	for (left = PHYSFS_fileLength(in); left > 0; left -= n)
	{
		n = left < (PHYSFS_sint64)sizeof(part) ? (DWORD)left : sizeof(part);
		if (PHYSFS_read(in, part, 1, n) != n || !WriteFile(out, part, n, &written, NULL) || written != n)
			break;
	}
	PHYSFS_close(in);
	num_files++;
	ok = !left && FlushFileBuffers(out); // or a power cut could still take it when the old one is gone
	return CloseHandle(out) && ok;
}

// Unpacks a folder of the zip into one in NEW, L"" being NEW itself
static int unpack(const char *from, const WCHAR *to)
{
	char **list = PHYSFS_enumerateFiles(from), **i;
	int ok = list != NULL;

	for (i = list; ok && *i; i++)
	{
		char in[MAX_PATH * 3];
		WCHAR name[MAX_PATH], out[MAX_PATH];

		ok = snprintf(in, sizeof(in), "%s/%s", from, *i) < (int)sizeof(in) &&
			MultiByteToWideChar(CP_UTF8, 0, *i, -1, name, MAX_PATH);
		if (ok && !*to && !_wcsicmp(name, L"" GAME ".exe"))
			wcscpy(name, me);
		ok = ok && inside(out, to, name) && (PHYSFS_isDirectory(in) ? unpack(in, out) : unpack_file(in, out));
	}
	if (list)
		PHYSFS_freeList(list);
	return ok;
}

// Unpacks the zip into NEW. Its files are either in one folder or in none
static int unpack_zip(void)
{
	// The game's folder is in PhysFS too, so this can't be a name that's in there
	static const char *mount = GAME "-update/zip";
	WCHAR path[MAX_PATH];
	char zip[MAX_PATH * 3], from[MAX_PATH * 3], program[MAX_PATH * 3];
	char **list, **i;
	int n, ok = 0;

	num_files = 0;
	if (!join(path, here, UPDATE, ZIP) || !WideCharToMultiByte(CP_UTF8, 0, path, -1, zip, sizeof(zip), NULL, NULL) ||
		!PHYSFS_mount(zip, mount, 1))
		return 0;
	snprintf(from, sizeof(from), "%s", mount);
	snprintf(program, sizeof(program), "%s/" GAME ".exe", mount);
	list = PHYSFS_enumerateFiles(mount);
	for (i = list; i && *i && !PHYSFS_exists(program); i++)
	{
		snprintf(from, sizeof(from), "%s/%s", mount, *i);
		snprintf(program, sizeof(program), "%s/%s/" GAME ".exe", mount, *i);
	}
	if (list)
		PHYSFS_freeList(list);
	if (PHYSFS_exists(program))
		ok = unpack(from, L"");
	PHYSFS_removeFromSearchPath(zip);
	for (n = 0; ok && n < num_files; n++)
		if (!_wcsicmp(files[n], me))
		{
			wcscpy(files[n], files[num_files - 1]);
			wcscpy(files[num_files - 1], me);
			return 1;
		}
	return 0;
}

// Is the new program for the same kind of Windows as this one, 32 or 64 bits?
static int same_kind(void)
{
	WCHAR path[MAX_PATH];
	DWORD mine, its;

	return join(path, here, GAMES, me) && GetBinaryTypeW(path, &mine) &&
		join(path, here, NEW, me) && GetBinaryTypeW(path, &its) && mine == its;
}

// Puts the files in NEW in the game's folder, and what was there in OLD. If it returns 0, tidy() puts those back
static int swap_files(void)
{
	int i;

	for (i = 0; i < num_files; i++)
		if (!can_move(NEW, files[i]) || (exists(GAMES, files[i]) && !can_move(GAMES, files[i])))
			return 0;
	if (!write_was())
		return 0;
	for (i = 0; i < num_files; i++)
		if ((exists(GAMES, files[i]) && !move(GAMES, OLD, files[i])) || !move(NEW, GAMES, files[i]))
			break;
	if (i == num_files)
	{
		write_done(); // if it can't, the new program tells as much
		return 1;
	}
	while (i-- > 0)
		if (!exists(OLD, files[i])) // it's only in the new version
			move(GAMES, NEW, files[i]);
	return 0;
}

static int install(void)
{
	if (!unpack_zip())
		problem = "the zip can't be unpacked";
	else if (!same_kind())
		problem = "the zip isn't for this kind of Windows";
	else if (!swap_files())
		problem = "the files can't be replaced";
	else
		return 1;
	return 0;
}

static int has_message_box(DWORD program)
{
	HWND w = NULL;
	DWORD its;

	while ((w = FindWindowExW(NULL, w, L"#32770", NULL)))
		if (GetWindowThreadProcessId(w, &its) && its == program && IsWindowVisible(w))
			return 1;
	return 0;
}

// Starts the new version. 0 if it can't, or if that stops with an error right away
static int start(void)
{
	WCHAR path[MAX_PATH], *command;
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	DWORD state = WAIT_TIMEOUT, code;
	int tries = 0, calm, ok;

	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	if (!join(path, here, GAMES, me) || !(command = _wcsdup(GetCommandLineW())))
		return 0;
	// The new game inherits this. Without it, Windows can show a box when a DLL is missing or the game crashes, and the game
	// isn't gone until the player closes that
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	while (!CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
		if (!wait_for_scanner(tries++))
			return 0;
	AllowSetForegroundWindow(pi.dwProcessId);
	// It works if it's there for 3 seconds without a message box, which may be an error. tidy_at_start() has to try for longer
	for (calm = 0; calm < 12 && (state = WaitForSingleObject(pi.hProcess, 250)) == WAIT_TIMEOUT; calm++)
		if (has_message_box(pi.dwProcessId))
			calm = -1;
	ok = state != WAIT_OBJECT_0 || !GetExitCodeProcess(pi.hProcess, &code) || !code;
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return ok;
}

// Goes back to the old version after a finished swap. 0 if it can't
static int undo(void)
{
	WCHAR path[MAX_PATH];
	int i, ok = 0;

	if (!claim())
		return 0;
	// If this is stopped halfway, WAS tells the next start to go on, unless the player has put another version there. The
	// scanner may remove the program while move() waits for it
	if (join(path, here, UPDATE, DONE))
		remove_file(path);
	if (!exists(UPDATE, DONE) && (move(GAMES, TRASH, me) || !exists(GAMES, me)))
	{
		for (i = 0; i < num_files; i++)
			if (!exists(OLD, files[i])) // it's only in the new version
				move(GAMES, TRASH, files[i]);
		tidy(YES);
		ok = !exists(OLD, L"") && exists(GAMES, me);
	}
	release();
	return ok;
}

static int updated;

// The very last thing the game does, so the new one finds the settings saved and the screen as it was
static void restart(void)
{
	if (!updated)
		return;
	con_close(); // or both games write to gamelog.txt
	// The folder stays claimed, or another copy could remove the old files that undo() needs
	if (!start()) // a virus scanner may have taken it, or it doesn't work on this PC
		MessageBoxW(NULL, undo() ? L"The new version can't be started, so the old one is back." :
			L"The new version can't be started.\nFiles of the old one are in " L"" GAME L"-update\\old", L"" GAME, MB_OK | MB_ICONWARNING | MB_TOPMOST);
}

static int getting_handler(newmenu *menu, d_event *event, void *data)
{
	job *j = data;

	(void)menu;
	switch (event->type)
	{
		case EVENT_IDLE:
			if (j->state != GETTING)
				return -2;
			snprintf(j->text, sizeof(j->text), "Getting %s: %d%%", j->version, j->percent);
			break;

		case EVENT_KEY_COMMAND:
			return event_key_get(event) != KEY_ESC;

		case EVENT_MOUSE_BUTTON_DOWN:
		case EVENT_MOUSE_BUTTON_UP:
			return event_mouse_get_button(event) != MBTN_RIGHT; // that's the same as Esc

		default:
			break;
	}
	return 0;
}

// 1 if the game has to start again
static int update(void)
{
	static job *last;
	job *j = calloc(1, sizeof(*j));
	newmenu_item items[2];

	problem = "out of memory";
	if (j)
	{
		snprintf(j->version, sizeof(j->version), "%s", newer());
		j->before = last;
		if (!(j->thread = SDL_CreateThread(get_zip, j)))
		{
			free(j);
			j = NULL;
		}
	}
	if (j)
	{
		last = j;
		memset(items, 0, sizeof(items));
		items[0].type = items[1].type = NM_TYPE_TEXT;
		snprintf(j->text, sizeof(j->text), "Getting %s: 100%%", j->version); // as wide as it gets
		items[0].text = j->text;
		items[1].text = "Esc to cancel";
		if (newmenu_do(NULL, "Update", 2, items, getting_handler, j) != -2)
		{
			j->stop = 1;
			return 0;
		}
		if (j->state == GOT_IT)
		{
			if (install())
				return updated = 1;
			tidy(YES);
			release();
		}
	}
	if (j && j->state == OTHER_COPY)
	{
		nm_messagebox(NULL, 1, "OK", "Another copy of the game\nis updating.");
		return 0;
	}
	con_printf(CON_NORMAL, "Update: %s\n", problem);
	if ((j && j->state == NO_FOLDER) || nm_messagebox(NULL, 2, "Open the download page", "Not now", exists(OLD, L"") ?
		"The update didn't work.\nSome of the game's files are\nstill in " GAME "-update" : "The update didn't work.") == 0)
		open_page();
	return 0;
}

#else

// The same with curl, which every Mac has, or wget. An AppImage's own libraries aren't for them
static void ask(char *answer, int size)
{
	FILE *p = popen("unset LD_LIBRARY_PATH; if command -v curl >/dev/null; "
		"then curl -sI -m 10 -o /dev/null -w '%{redirect_url}' https://" SITE LATEST "; "
		"else wget -S --spider --max-redirect=0 -T 10 -t 1 https://" SITE LATEST "; fi 2>&1", "r");
	int have = 0, n;

	if (!p)
		return;
	// Not fgets: quitting the game would wait for it
	while (have < size - 1 && (n = (int)read(fileno(p), answer + have, size - 1 - have)) > 0)
		have += n;
	answer[have] = 0;
	pclose(p);
}

static void find_myself(void)
{
}

static void tidy_at_start(void)
{
}

static void restart(void)
{
}

static int update(void)
{
#ifdef __APPLE__
	if (system("open https://" SITE LATEST))
#else
	if (system("unset LD_LIBRARY_PATH; command -v xdg-open >/dev/null && (xdg-open https://" SITE LATEST " >/dev/null 2>&1 &)"))
#endif
		nm_messagebox(NULL, 1, "OK", "It's at " SITE "\n" LATEST);
	return 0;
}

#endif

static int look(void *unused)
{
	char answer[8000] = "";
	const char *tag;

	(void)unused;
	ask(answer, sizeof(answer));
	tidy_at_start(); // before newest is known, so the player can't have asked for another update
	if ((tag = strstr(answer, TAG)) && sscanf(tag + strlen(TAG), "%19[0-9A-Za-z._-]", newest_name) == 1)
		newest = number(newest_name);
	return 0;
}

void update_look(void)
{
	find_myself();
	atexit(restart); // what's registered first runs last, so this is after arch_init()'s
	SDL_CreateThread(look, NULL);
}

// The line's text, if there is one, and how far down it is. Leaves its font set
static int line(char *text, int size)
{
	const char *version = newer();

	gr_set_current_canvas(NULL);
	gr_set_curfont(GAME_FONT);
	if (!version)
		return -1;
	snprintf(text, size, "Update Available: %s - Press U", version);
	return (int)(SHEIGHT - LINE_SPACING * 3);
}

void update_draw(void)
{
	char text[60];
	int y = line(text, sizeof(text));

	if (y < 0)
		return;
	gr_set_fontcolor(BM_XRGB(31, 31, 0), -1);
	gr_string(0x8000, y, text);
}

static int mouse_on_line(void)
{
	grs_canvas *canvas = grd_curcanv;
	char text[60] = "";
	int x, y, z, w, h, aw, top = line(text, sizeof(text));

	mouse_get_pos(&x, &y, &z);
	gr_get_string_size(text, &w, &h, &aw);
	gr_set_current_canvas(canvas);
	return top >= 0 && y >= top && y < top + h && abs(x - SWIDTH / 2) <= w / 2;
}

int update_event(d_event *event)
{
	if (!newer())
		return 0;
	if (!(event->type == EVENT_KEY_COMMAND && event_key_get(event) == KEY_U) &&
		!(event->type == EVENT_MOUSE_BUTTON_UP && event_mouse_get_button(event) == MBTN_LEFT && mouse_on_line()))
		return 0;
	return update() ? -2 : 1;
}
