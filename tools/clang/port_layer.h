/* port_layer.h: what the layer's C++ files (xd3d xdsound xsave selftest xpad) need from the console's API that
   upstream's port headers do not declare - those declare only what the game itself uses, the layer implements the
   API. Included (after port_overrides.h) only when the layer is built on the port headers. The types are written to
   the XDK's layout where the port headers have no type of that name; where they have one (some reshaped to what the
   game reads: XINPUT_CAPABILITIES, D3DLOCKED_BOX ...) theirs is used, so the game and the layer agree. The plain
   constants are in port_layer_consts.h, written by port_layer_gen.py. */
#ifndef PORT_LAYER_H
#define PORT_LAYER_H 1
#define H2C_PORT_HEADERS 1   /* (the layer's files test this where they must differ: the records the port headers reshape) */

/* (force-included ahead of the layer file's own includes: the port headers the layer files include, first) */
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include <stdio.h>
#include "port_layer_consts.h"

#ifndef CONST
#define CONST const
#endif
typedef float FLOAT;
typedef int INT;
typedef short SHORT;
typedef unsigned long ULONG;
typedef unsigned long ULONG_PTR;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef const WCHAR *LPCWSTR;
typedef const void *LPCVOID;
typedef DWORD *LPDWORD, *PDWORD;

#ifndef STDAPI
#define STDAPI extern "C" HRESULT __stdcall
#define STDAPI_(type) extern "C" type __stdcall
#endif

/* COM's identity and base interface, as far as the layer names them */
typedef struct port_layer_guid { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID, *LPGUID;
struct IUnknown;
typedef struct IUnknown *LPUNKNOWN;

/* the port headers' types under the XDK's names (each the XDK's size: port_layout.py) */
typedef struct port_input_gamepad XINPUT_GAMEPAD;
typedef port_dseffectmap DSEFFECTMAP;
typedef port_dsi3dl2reverb DSI3DL2LISTENER;
typedef WIN32_FIND_DATA WIN32_FIND_DATAA;
typedef port_d3dcallbacktype D3DCALLBACKTYPE;
typedef port_d3ddevtype D3DDEVTYPE;
typedef port_d3dresourcetype D3DRESOURCETYPE;
typedef struct port_xdevice_type XPP_DEVICE_TYPE, *PXPP_DEVICE_TYPE;
typedef struct D3DDevice IDirect3DDevice8;

/* pointers to types the port headers have */
typedef XINPUT_CAPABILITIES *PXINPUT_CAPABILITIES;
typedef XINPUT_STATE *PXINPUT_STATE;
typedef XINPUT_FEEDBACK *PXINPUT_FEEDBACK;
typedef XDEVICE_PREALLOC_TYPE *PXDEVICE_PREALLOC_TYPE;
typedef XGAME_FIND_DATA *PXGAME_FIND_DATA;
typedef XCALCSIG_SIGNATURE *PXCALCSIG_SIGNATURE;
typedef XONLINE_USER *PXONLINE_USER;
typedef DSCAPS *LPDSCAPS;
typedef const DSMIXBINS *LPCDSMIXBINS;
typedef const DSEFFECTIMAGELOC *LPCDSEFFECTIMAGELOC;
typedef const XMEDIAPACKET *LPCXMEDIAPACKET;
typedef const WAVEFORMATEX *LPCWAVEFORMATEX;

/* the XDK's enum types the port headers lack: plain words */
typedef DWORD D3DFILLMODE;
typedef DWORD D3DBLEND;
typedef DWORD D3DFRONT;
typedef DWORD D3DSHADEMODE;
typedef DWORD D3DSHADERCONSTANTMODE;
typedef DWORD DSFX_EFFECT_TYPE;

/* records the layer fills or reads, to the XDK's layout */
typedef struct port_layer_d3drect { LONG x1, y1, x2, y2; } D3DRECT;
typedef struct port_layer_d3dvector { float x, y, z; } D3DVECTOR;
typedef struct port_layer_d3dbox { UINT Left, Top, Right, Bottom, Front, Back; } D3DBOX;
typedef struct port_layer_vertexshaderinput
{
	DWORD StreamIndex;   /* +0x0 */
	DWORD Offset;        /* +0x4 */
	DWORD Format;        /* +0x8: D3DVSDT_ */
	BYTE TessType;       /* +0xc */
	BYTE TessSource;     /* +0xd */
} D3DVERTEXSHADERINPUT;
struct D3DIndexBuffer : public D3DResource { };
typedef void (__cdecl *D3DVBLANKCALLBACK)(D3DVBLANKDATA *data);
typedef void *PXINPUT_POLLING_PARAMETERS;   /* (XInputOpen's last: the port headers give void *; the layer never reads it) */
typedef struct port_layer_xmediainfo { DWORD dwFlags, dwInputSize, dwOutputSize, dwMaxLookahead; } XMEDIAINFO, *PXMEDIAINFO, *LPXMEDIAINFO;

/* the CRT and system calls the layer makes */
extern "C" {
char *__cdecl getenv(const char *name);
int __cdecl fputs(const char *text, FILE *file);
wchar_t *__cdecl wcscpy(wchar_t *to, const wchar_t *from);
BOOL WINAPI SetEvent(HANDLE event);
void WINAPI XPhysicalFree(void *address);
long __cdecl _InterlockedIncrement(long volatile *value);
}
#ifndef InterlockedIncrement
#define InterlockedIncrement(p) _InterlockedIncrement((long volatile *)(p))
#endif

/* ---- layer functions the port headers declare with another type: a void result where the game ignores it, a record
   reshaped to what the game reads. The layer's definitions and its own calls take the name port_layer_<name>, declared
   here with the link name the game calls (as physmem.c does): a stdcall link name gives only the arguments' bytes, so the
   game's calls reach the layer's functions unchanged and ignore what they return. ---- */

/* downloaded content found: the XDK's layout, which the layer fills; the port's record (0x350 bytes too) names only the
   two fields the game reads, at the same places */
typedef struct port_layer_content_find_data
{
	WIN32_FIND_DATA wfd;                           /* +0x000 */
	ULONGLONG qwOfferingId;                        /* +0x140 */
	DWORD dwFlags;                                 /* +0x148 */
	char szContentDirectory[MAX_PATH];             /* +0x14c */
	WCHAR szDisplayName[MAX_CONTENT_DISPLAY_NAME]; /* +0x250 */
} PORT_LAYER_CONTENT_FIND_DATA;
static_assert(sizeof(PORT_LAYER_CONTENT_FIND_DATA) == sizeof(struct port_content_find_data), "content find data size");
static_assert(offsetof(PORT_LAYER_CONTENT_FIND_DATA, szContentDirectory) == offsetof(struct port_content_find_data, szContentDirectory), "content directory");
static_assert(offsetof(PORT_LAYER_CONTENT_FIND_DATA, szDisplayName) == offsetof(struct port_content_find_data, szDisplayName), "content name");
#define XCONTENT_FIND_DATA PORT_LAYER_CONTENT_FIND_DATA
typedef PORT_LAYER_CONTENT_FIND_DATA *PXCONTENT_FIND_DATA;

#define FindClose(find) CloseHandle(find)   /* (as the XDK: a search handle is closed as any other) */
extern "C" {
void *WINAPI port_layer_XPhysicalAlloc(SIZE_T size, ULONG_PTR address, ULONG_PTR alignment, DWORD protect) __asm__("_XPhysicalAlloc@16");
DWORD WINAPI port_layer_XDeleteSaveGame(LPCSTR root, LPCWSTR name) __asm__("_XDeleteSaveGame@8");
BOOL WINAPI port_layer_XFindClose(HANDLE find) __asm__("_XFindClose@4");
HANDLE WINAPI port_layer_XFindFirstContent(LPCSTR root, DWORD flags, PXCONTENT_FIND_DATA data) __asm__("_XFindFirstContent@12");
BOOL WINAPI port_layer_XFindNextContent(HANDLE find, PXCONTENT_FIND_DATA data) __asm__("_XFindNextContent@8");
}
#define XPhysicalAlloc port_layer_XPhysicalAlloc
#define XDeleteSaveGame port_layer_XDeleteSaveGame
#define XFindClose port_layer_XFindClose
#define XFindFirstContent port_layer_XFindFirstContent
#define XFindNextContent port_layer_XFindNextContent

#endif /* PORT_LAYER_H */
