// Smart Viewer - shared declarations
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commdlg.h>
#include <commctrl.h>
#include <wincodec.h>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#define APP_NAME     L"Smart Viewer"
#define APP_VERSION  L"2.1.1"

// ---------------- lang.cpp ----------------
extern int g_lang;                     // 0 = Korean, 1 = English
void InitLang();
const wchar_t* T(const wchar_t* ko);   // UI text in the current language

// Premultiplied BGRA, top-down, 32-bit per pixel.
struct Pixels {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    bool empty() const { return w <= 0 || h <= 0; }
};

// ---------------- image.cpp ----------------
enum class Fmt { PNG, JPG, BMP, TIFF, GIF, ICO };

bool         WicInit();
void         WicShutdown();
IWICImagingFactory* Wic();
bool         LoadImageFile(const std::wstring& path, Pixels& out, std::wstring& fmtName, std::wstring& err);
void         TransformPixels(const Pixels& in, Pixels& out, int rot, bool flipH, bool flipV);
// mode: WICBitmapInterpolationMode value (0 nearest, 3 fant, 4 HQ cubic)
bool         ScalePixels(const Pixels& in, int dw, int dh, Pixels& out, int mode);
bool         SaveImage(const Pixels& img, const std::wstring& path, Fmt f, int jpegQuality, std::wstring& err);
bool         EncodePng(const Pixels& img, std::vector<BYTE>& out);
// colors > 0 with Fmt::PNG -> 8-bit palette PNG with that many colors
bool         EncodeBytes(const Pixels& img, Fmt f, int quality, int colors, std::vector<BYTE>& out);
bool         DecodeBytes(const std::vector<BYTE>& bytes, Pixels& out);
bool         ScaleRegion(const Pixels& in, int fw, int fh, int ox, int oy, int w, int h, Pixels& out, int mode);
bool         IsImageExt(const std::wstring& path);
bool         HasExt(const std::wstring& path, const wchar_t* ext);
const wchar_t* FmtExt(Fmt f);
const wchar_t* FmtName(Fmt f);

// ---------------- json.cpp ----------------
struct JVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } t = Null;
    bool b = false;
    double n = 0;
    std::wstring s;
    std::vector<JVal> a;
    std::vector<std::pair<std::wstring, JVal>> o;
    const JVal* get(const wchar_t* key) const;
    double num(const wchar_t* key, double def) const;
    bool   boolean(const wchar_t* key, bool def) const;
    std::wstring str(const wchar_t* key, const std::wstring& def = L"") const;
};
bool         JParse(const std::wstring& text, JVal& out);
std::wstring JEsc(const std::wstring& s);
bool         ReadTextFileUtf8(const std::wstring& path, std::wstring& out);
bool         WriteTextFileUtf8(const std::wstring& path, const std::wstring& text);

// ---------------- dialog.cpp ----------------
struct ExportOptions {
    Fmt fmt = Fmt::PNG;
    int width = 0, height = 0;
    int quality = 92;
};
bool ShowExportDialog(HWND owner, int srcW, int srcH, ExportOptions& opt);

// ---------------------------------------------------------------- compress.cpp
#include <functional>
struct CompressRequest {
    HWND owner = nullptr;
    const Pixels* pixels = nullptr;   // current view (rotation applied), same size is kept
    std::wstring srcPath, srcFmt;
    ULONGLONG srcBytes = 0;
    int jpegQuality = 80;
    // called with decoded preview (nullptr = restore original) and a short label
    std::function<void(const Pixels*, const std::wstring&)> setPreview;
    // results
    std::wstring savedPath;
    ULONGLONG savedBytes = 0;
};
bool ShowCompressDialog(CompressRequest& req);
std::wstring FormatBytes(ULONGLONG b);

// ---------------------------------------------------------------- thumb3d.cpp (.max / .blend / .skp previews)
bool Is3DThumbExt(const std::wstring& path);
bool IsMaxFile(const std::wstring& path);
bool Load3DThumb(const std::wstring& path, Pixels& out, std::wstring& label, std::wstring& err);
int  MaxFileVersion(const std::wstring& path, int* created);
std::wstring MaxVersionText(int savedAs, int version);
bool OpenIn3dsMax(HWND owner, const std::wstring& path, std::wstring& status);

// ---------------------------------------------------------------- subtitle.cpp
struct SubTrack;
bool         IsSubtitleExt(const std::wstring& path);
SubTrack*    SubLoad(const std::wstring& path, std::wstring& err);
void         SubFree(SubTrack* t);
std::wstring SubTextAt(const SubTrack* t, double sec);
std::wstring SubPath(const SubTrack* t);
double       SubOffset(const SubTrack* t);
void         SubShift(SubTrack* t, double deltaSec);  // 0 = back to the original timing
std::wstring SubFindFor(const std::wstring& videoPath);

// ---------------------------------------------------------------- print.cpp
struct PrintPiece {
    double x = 0, y = 0, w = 1, h = 1;  // where it sits on the board (screen pixels); only proportions matter
    // oriented pixels (premultiplied BGRA) close to maxW x maxH, never larger
    std::function<bool(int maxW, int maxH, Pixels& out)> get;
};
struct PrintRequest {
    HWND owner = nullptr;
    std::wstring docName;
    std::vector<PrintPiece> pieces;  // bottom-most first
};
bool ShowPrintDialog(PrintRequest& rq);

// ---------------------------------------------------------------- vector.cpp (AI / PDF via PDFium)
struct VecDoc;
bool    IsVectorExt(const std::wstring& path);
VecDoc* VecOpen(const std::wstring& path, std::wstring& err);
void    VecClose(VecDoc* v);
bool    VecSetPage(VecDoc* v, int idx);
int     VecW(const VecDoc* v);
int     VecH(const VecDoc* v);
int     VecPage(const VecDoc* v);
int     VecPageCount(const VecDoc* v);
bool    VecRender(VecDoc* v, double u0, double v0, double u1, double v1, int dw, int dh, bool transparent, bool fast, Pixels& out);
// 3D models (FBX / OBJ / glTF / GLB / STL) live in the same document type, rendered by model3d.cpp
bool    IsModelExt(const std::wstring& path);
bool    VecIsModel(const VecDoc* v);
void    VecOrbit(VecDoc* v, float yawDeg, float pitchDeg);
void    VecViewAngles(const VecDoc* v, float& yawDeg, float& pitchDeg);
void    VecResetView(VecDoc* v);
void    VecSetWire(VecDoc* v, bool on);
bool    VecWire(const VecDoc* v);
std::wstring VecModelInfo(const VecDoc* v, bool* truncated);
const wchar_t* VecFormatName(const VecDoc* v, const std::wstring& path);

// ---------------------------------------------------------------- video.cpp
struct Video;
bool   IsVideoExt(const std::wstring& path);
Video* VideoOpen(const std::wstring& path, HWND notifyWnd, UINT notifyMsg, bool startMuted, std::wstring& err);
void   VideoClose(Video* v);
int    VideoW(const Video* v);
int    VideoH(const Video* v);
bool   VideoTick(Video* v);
bool   VideoHasFrame(const Video* v);
bool   VideoGrab(Video* v, double u0, double v0, double u1, double v1, int dw, int dh, Pixels& out);
void   VideoPlay(Video* v);
void   VideoPause(Video* v);
bool   VideoPaused(const Video* v);
double VideoTime(const Video* v);
double VideoDuration(const Video* v);
void   VideoSeek(Video* v, double t);
void   VideoSetMuted(Video* v, bool m);
void   VideoSetVolume(Video* v, double vol);
double VideoVolume(const Video* v);
void   VideoSetLoop(Video* v, bool l);
bool   VideoLoop(const Video* v);
void   VideoSetRate(Video* v, double r);
double VideoRate(const Video* v);
bool   VideoHasAudio(const Video* v);
void ApplyDarkMode(HWND hwnd);
int  DpiOf(HWND hwnd);
