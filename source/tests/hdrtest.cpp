// The rules in hdr.hpp: is HDR on, and how bright is the HUD. Made-up settings files, no title needed.
// hdrtest.exe <empty folder>
#define NOMINMAX
#include "hdr.hpp"
#include <cstdio>
using namespace speedo;
static int bad=0;
static void T(const char*n,bool got,bool want){printf("%s  %s\n",got==want?"ok  ":"FAIL",n);bad+=got!=want;}
static void W(const wchar_t*p,const char*t){FILE*f;_wfopen_s(&f,p,L"wb");fputs(t,f);fclose(f);}
int wmain(int c,wchar_t**v){
 std::wstring ini=std::wstring(v[1])+L"\\title\\settings.ini";SetEnvironmentVariableW(L"HDRTEST_DATA_DIR",v[1]);SetEnvironmentVariableW(L"HDRTEST_HDR",nullptr);
 W(ini.c_str(),"; hdr = 1\r\ntaa = 0\r\nhdr_tonemap = renodrt\r\n");T("not in settings",hdr_asked(),false);
 W(ini.c_str(),"taa = 0\r\nhdr = 1\r\n");T("on in settings",hdr_asked(),true);
 W(ini.c_str(),"hdr=0 ; off\r\n");T("off in settings",hdr_asked(),false);
 W(ini.c_str(),"hdr = on");T("written as on",hdr_asked(),true);
 SetEnvironmentVariableW(L"HDRTEST_HDR",L"0");T("variable 0 wins",hdr_asked(),false);
 W(ini.c_str(),"hdr = 0");SetEnvironmentVariableW(L"HDRTEST_HDR",L"1");T("variable 1 wins",hdr_asked(),true);
 SetEnvironmentVariableW(L"HDRTEST_HDR",nullptr);SetEnvironmentVariableW(L"HDRTEST_DATA_DIR",L"C:\\nowhere");T("no settings file",hdr_asked(),false);
 SetEnvironmentVariableW(L"HDRTEST_DATA_DIR",v[1]);SetEnvironmentVariableW(L"HDRTEST_HDR_PAPER_WHITE",nullptr);
 {HudWhite h;W(ini.c_str(),"hdr = 1\r\n");T("white: no row, usual 203",h.now()==203,true);
  Sleep(30);W(ini.c_str(),"hdr_paper_white = 300\r\n");T("white: changed while playing",h.now()==300,true);T("white: stays",h.now()==300,true);
  Sleep(30);W(ini.c_str(),"hdr_paper_white = default\r\n");T("white: default",h.now()==203,true);
  Sleep(30);W(ini.c_str(),"hdr_paper_white = 9000\r\n");T("white: held to 500",h.now()==500,true);
  SetEnvironmentVariableW(L"HDRTEST_HDR_PAPER_WHITE",L"250");T("white: variable wins",h.now()==250,true);
  SetEnvironmentVariableW(L"HDRTEST_HDR_PAPER_WHITE",nullptr);SetEnvironmentVariableW(L"HDRTEST_DATA_DIR",L"C:\\nowhere");T("white: no settings file",HudWhite().now()==203,true);}
 SetEnvironmentVariableW(L"HDRTEST_DATA_DIR",v[1]);SetEnvironmentVariableW(L"HDRTEST_HUD_PLACEMENT",nullptr);
 {MapPlacement p;Sleep(30);W(ini.c_str(),"hdr = 1\r\n");T("map: no row, centered",p.at_edge(),false);
  Sleep(30);W(ini.c_str(),"hud_placement = screen edges\r\n");T("map: moved to the edge while playing",p.at_edge(),true);
  Sleep(30);W(ini.c_str(),"hud_placement = default\r\n");T("map: default, centered",p.at_edge(),false);
  SetEnvironmentVariableW(L"HDRTEST_HUD_PLACEMENT",L"Screen Edges");T("map: variable wins",p.at_edge(),true);SetEnvironmentVariableW(L"HDRTEST_HUD_PLACEMENT",nullptr);}
 EnumDisplayMonitors(0,0,[](HMONITOR m,HDC,LPRECT,LPARAM)->BOOL{MONITORINFOEXW i;i.cbSize=sizeof i;GetMonitorInfoW(m,&i);LARGE_INTEGER a,b,q;QueryPerformanceFrequency(&q);QueryPerformanceCounter(&a);bool h=display_in_hdr(m);QueryPerformanceCounter(&b);printf("%ls hdr %d  %.1f ms\n",i.szDevice,h,(b.QuadPart-a.QuadPart)*1e3/q.QuadPart);return TRUE;},0);
 return bad;}
