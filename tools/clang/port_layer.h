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

/* ---- xd3d ---- */
#ifndef D3DFASTCALL
#define D3DFASTCALL __fastcall
#endif
typedef struct port_layer_rect { LONG left, top, right, bottom; } RECT;
struct D3DVertexBuffer : public D3DResource { };
/* the port headers declare these two by name only (the game passes pointers); the layer reads them: the XDK's layout */
struct port_d3dstream_input { D3DVertexBuffer *VertexBuffer; UINT Stride; UINT Offset; };
struct port_d3dvertexattributeformat { D3DVERTEXSHADERINPUT Input[16]; };

/* two records the game fills or reads and the layer reads or fills: the XDK's names over the port's places (the port
   names only the words the game touches, the rest by their offsets; the same size) */
typedef struct port_layer_present_parameters
{
	UINT BackBufferWidth;                 /* +0x00 */
	UINT BackBufferHeight;                /* +0x04 */
	D3DFORMAT BackBufferFormat;           /* +0x08 */
	UINT BackBufferCount;                 /* +0x0c (the game leaves it 0) */
	DWORD MultiSampleType;                /* +0x10 */
	DWORD SwapEffect;                     /* +0x14 */
	void *hDeviceWindow;                  /* +0x18 */
	BOOL Windowed;                        /* +0x1c */
	BOOL EnableAutoDepthStencil;          /* +0x20 */
	D3DFORMAT AutoDepthStencilFormat;     /* +0x24 */
	DWORD Flags;                          /* +0x28 */
	UINT FullScreen_RefreshRateInHz;      /* +0x2c */
	UINT FullScreen_PresentationInterval; /* +0x30 */
	struct D3DSurface *BufferSurfaces[3]; /* +0x34 */
	struct D3DSurface *DepthStencilSurface; /* +0x40 */
} PORT_LAYER_PRESENT_PARAMETERS;
static_assert(sizeof(PORT_LAYER_PRESENT_PARAMETERS) == sizeof(struct port_d3dpresent_parameters), "present parameters size");
#define PORT_LAYER_SAME_PLACE(a, b, f) static_assert(offsetof(a, f) == offsetof(b, f), #f)
PORT_LAYER_SAME_PLACE(PORT_LAYER_PRESENT_PARAMETERS, struct port_d3dpresent_parameters, BackBufferFormat);
PORT_LAYER_SAME_PLACE(PORT_LAYER_PRESENT_PARAMETERS, struct port_d3dpresent_parameters, SwapEffect);
PORT_LAYER_SAME_PLACE(PORT_LAYER_PRESENT_PARAMETERS, struct port_d3dpresent_parameters, Windowed);
PORT_LAYER_SAME_PLACE(PORT_LAYER_PRESENT_PARAMETERS, struct port_d3dpresent_parameters, AutoDepthStencilFormat);
PORT_LAYER_SAME_PLACE(PORT_LAYER_PRESENT_PARAMETERS, struct port_d3dpresent_parameters, FullScreen_PresentationInterval);
#define D3DPRESENT_PARAMETERS PORT_LAYER_PRESENT_PARAMETERS

typedef struct port_layer_surface_desc
{
	D3DFORMAT Format;      /* +0x00 */
	DWORD Type;            /* +0x04 */
	DWORD Usage;           /* +0x08 */
	UINT Size;             /* +0x0c */
	DWORD MultiSampleType; /* +0x10 */
	UINT Width;            /* +0x14 */
	UINT Height;           /* +0x18 */
} PORT_LAYER_SURFACE_DESC;
static_assert(sizeof(PORT_LAYER_SURFACE_DESC) == sizeof(struct port_d3dsurface_desc), "surface description size");
PORT_LAYER_SAME_PLACE(PORT_LAYER_SURFACE_DESC, struct port_d3dsurface_desc, Size);
PORT_LAYER_SAME_PLACE(PORT_LAYER_SURFACE_DESC, struct port_d3dsurface_desc, Width);
PORT_LAYER_SAME_PLACE(PORT_LAYER_SURFACE_DESC, struct port_d3dsurface_desc, Height);
#define D3DSURFACE_DESC PORT_LAYER_SURFACE_DESC

/* what the game's code reads and writes directly: the layer's own types under the names it links by */
extern "C" {
extern DWORD port_layer_D3D__RenderState[D3DRS_MAX] __asm__("_D3D__RenderState");
extern IDirect3DDevice8 *port_layer_D3D__pDevice __asm__("_D3D__pDevice");
}
#define D3D__RenderState port_layer_D3D__RenderState
#define D3D__pDevice port_layer_D3D__pDevice

/* functions the port headers declare with another type (void results, untyped pointers), under the layer's own */
extern "C" {
D3DSurface *WINAPI D3DDevice_GetDepthStencilSurface2(void);
/* the XDK's is fastcall, the port's stdcall: the layer's own keeps its fastcall name (xd3d gives the game a stdcall one) */
void __fastcall port_layer_D3DDevice_SetRenderState_Simple(DWORD Method, DWORD Value) __asm__("@D3DDevice_SetRenderState_Simple@8");
HRESULT WINAPI port_layer_Direct3D_CreateDevice(UINT Adapter, D3DDEVTYPE DeviceType, void *pUnused, DWORD BehaviorFlags,
	D3DPRESENT_PARAMETERS *pPresentationParameters, D3DDevice **ppReturnedDeviceInterface) __asm__("_Direct3D_CreateDevice@24");
HRESULT WINAPI port_layer_D3DDevice_Reset(D3DPRESENT_PARAMETERS *pp) __asm__("_D3DDevice_Reset@4");
ULONG WINAPI port_layer_D3DDevice_Release(void) __asm__("_D3DDevice_Release@0");
HRESULT WINAPI port_layer_D3DDevice_PersistDisplay(void) __asm__("_D3DDevice_PersistDisplay@0");
BOOL WINAPI port_layer_D3DDevice_IsBusy(void) __asm__("_D3DDevice_IsBusy@0");
void WINAPI port_layer_D3DDevice_SetStipple(CONST DWORD *pPattern) __asm__("_D3DDevice_SetStipple@4");
void WINAPI port_layer_D3DDevice_SetScissors(DWORD Count, BOOL Exclusive, CONST D3DRECT *pRects) __asm__("_D3DDevice_SetScissors@12");
DWORD WINAPI port_layer_D3DDevice_Swap(DWORD Flags) __asm__("_D3DDevice_Swap@4");
void WINAPI port_layer_D3DDevice_Clear(DWORD Count, CONST D3DRECT *pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil) __asm__("_D3DDevice_Clear@24");
void WINAPI port_layer_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE PrimitiveType, UINT VertexCount, CONST WORD *pIndexData) __asm__("_D3DDevice_DrawIndexedVertices@12");
void WINAPI port_layer_D3DDevice_SetIndices(D3DIndexBuffer *pIndexData, UINT BaseVertexIndex) __asm__("_D3DDevice_SetIndices@8");
void WINAPI port_layer_D3DDevice_SetVertexShaderInputDirect(D3DVERTEXATTRIBUTEFORMAT *pVAF, UINT StreamCount, CONST D3DSTREAM_INPUT *pStreamInputs) __asm__("_D3DDevice_SetVertexShaderInputDirect@12");
D3DTexture *WINAPI port_layer_D3DDevice_CreateTexture2(DWORD Width, DWORD Height, DWORD Depth, DWORD Levels, DWORD Usage, D3DFORMAT Format, D3DRESOURCETYPE D3DType) __asm__("_D3DDevice_CreateTexture2@28");
void WINAPI port_layer_D3DVolumeTexture_LockBox(D3DVolumeTexture *pThis, UINT Level, D3DLOCKED_BOX *pLockedVolume, CONST D3DBOX *pBox, DWORD Flags) __asm__("_D3DVolumeTexture_LockBox@20");
ULONG WINAPI port_layer_D3DResource_Release(D3DResource *pThis) __asm__("_D3DResource_Release@4");
void WINAPI port_layer_D3DSurface_GetDesc(D3DSurface *pThis, D3DSURFACE_DESC *pDesc) __asm__("_D3DSurface_GetDesc@8");
void WINAPI port_layer_D3DSurface_LockRect(D3DSurface *pThis, D3DLOCKED_RECT *pLockedRect, CONST RECT *pRect, DWORD Flags) __asm__("_D3DSurface_LockRect@16");
void WINAPI port_layer_D3DTexture_LockRect(D3DTexture *pThis, UINT Level, D3DLOCKED_RECT *pLockedRect, CONST RECT *pRect, DWORD Flags) __asm__("_D3DTexture_LockRect@20");
void WINAPI port_layer_D3DCubeTexture_LockRect(D3DCubeTexture *pThis, D3DCUBEMAP_FACES FaceType, UINT Level, D3DLOCKED_RECT *pLockedRect, CONST RECT *pRect, DWORD Flags) __asm__("_D3DCubeTexture_LockRect@24");
}
#define D3DDevice_SetRenderState_Simple port_layer_D3DDevice_SetRenderState_Simple
#define Direct3D_CreateDevice port_layer_Direct3D_CreateDevice
#define D3DDevice_Reset port_layer_D3DDevice_Reset
#define D3DDevice_Release port_layer_D3DDevice_Release
#define D3DDevice_PersistDisplay port_layer_D3DDevice_PersistDisplay
#define D3DDevice_IsBusy port_layer_D3DDevice_IsBusy
#define D3DDevice_SetStipple port_layer_D3DDevice_SetStipple
#define D3DDevice_SetScissors port_layer_D3DDevice_SetScissors
#define D3DDevice_Swap port_layer_D3DDevice_Swap
#define D3DDevice_Clear port_layer_D3DDevice_Clear
#define D3DDevice_DrawIndexedVertices port_layer_D3DDevice_DrawIndexedVertices
#define D3DDevice_SetIndices port_layer_D3DDevice_SetIndices
#define D3DDevice_SetVertexShaderInputDirect port_layer_D3DDevice_SetVertexShaderInputDirect
#define D3DDevice_CreateTexture2 port_layer_D3DDevice_CreateTexture2
#define D3DVolumeTexture_LockBox port_layer_D3DVolumeTexture_LockBox
#define D3DResource_Release port_layer_D3DResource_Release
#define D3DSurface_GetDesc port_layer_D3DSurface_GetDesc
#define D3DSurface_LockRect port_layer_D3DSurface_LockRect
#define D3DTexture_LockRect port_layer_D3DTexture_LockRect
#define D3DCubeTexture_LockRect port_layer_D3DCubeTexture_LockRect

#endif /* PORT_LAYER_H */
