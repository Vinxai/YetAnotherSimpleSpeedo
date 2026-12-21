#define NOMINMAX
#include <windows.h>
static int g_key=0; static bool g_front=true;
static SHORT fakeKey(int k){return k==g_key?(SHORT)0x8000:0;}
static DWORD fakePid(HWND,DWORD*p){*p=g_front?GetCurrentProcessId():1;return 1;}
#define GetAsyncKeyState fakeKey
#define GetWindowThreadProcessId fakePid
#include "menu.hpp"
#include <cstdio>
#include <cstdlib>
using namespace speedo;
static FILE*o;
static void VISE_CALL R(void*,float x,float y,float w,float h,float r,float g,float b,float a,float c){fprintf(o,"R %g %g %g %g %g %g %g %g %g\n",x,y,w,h,r,g,b,a,c);}
static void VISE_CALL O(void*,float x,float y,float w,float h,float r,float g,float b,float a,float c,float t){fprintf(o,"O %g %g %g %g %g %g %g %g %g %g\n",x,y,w,h,r,g,b,a,c,t);}
static void VISE_CALL Li(void*,float x,float y,float w,float h,float r,float g,float b,float a,float t){fprintf(o,"L %g %g %g %g %g %g %g %g %g\n",x,y,w,h,r,g,b,a,t);}
static void VISE_CALL Tx(void*,float x,float y,vise_str_view_t s,float z,int32_t w,float r,float g,float b,float a,int32_t al){fprintf(o,"T %g %g %g %d %g %g %g %g %d %.*s\n",x,y,z,w,r,g,b,a,al,(int)s.len,s.data);}
static void VISE_CALL Me(void*,vise_str_view_t s,float z,int32_t w,float*W,float*H){HDC d=GetDC(0);HFONT f=CreateFontA(-(int)(z*.75+.5),0,0,0,w==2?700:w==1?600:400,0,0,0,0,0,0,0,0,"Segoe UI");auto q=SelectObject(d,f);SIZE k;GetTextExtentPoint32A(d,s.data,(int)s.len,&k);SelectObject(d,q);DeleteObject(f);ReleaseDC(0,d);*W=(float)k.cx;*H=z;}
static int tap(Keys&k,int key,bool ok=true){g_key=key;int r=k.poll(ok);g_key=0;k.poll(ok);return r;}
#define CHECK(x) printf("%s  %s\n",(x)?"ok  ":"FAIL",#x)
int main(int c,char**v){load_settings();printf("ini %ls\n",g_ini);
 Keys k;CHECK(!g_menu_open);tap(k,VK_RIGHT);CHECK(g_options[Enabled].value==1);
 tap(k,VK_END);CHECK(g_menu_open);tap(k,VK_UP);CHECK(g_menu_row==OptionCount-1);tap(k,VK_DOWN);CHECK(g_menu_row==0);
 CHECK(g_options[Knots].value==1&&g_options[Special].value==1);
 tap(k,VK_DOWN);CHECK(tap(k,VK_RIGHT)==Kph);CHECK(g_options[Kph].value==0);tap(k,VK_LEFT);CHECK(g_options[Kph].value==1);
g_menu_row=Size;int s=g_options[Size].value;tap(k,VK_RIGHT);CHECK(g_options[Size].value==(s+1)%6);tap(k,VK_LEFT);CHECK(g_options[Size].value==s);
 g_menu_row=Popup;CHECK(tap(k,VK_LEFT)==Popup&&g_options[Popup].value==2);tap(k,VK_RIGHT);CHECK(g_options[Popup].value==0);
 CHECK(s==1&&value_count(g_options[Size])==6);
 CHECK(!at_screen_edge());g_map_at_edge=true;CHECK(at_screen_edge());g_options[Placement].value=1;CHECK(!at_screen_edge());g_map_at_edge=false;g_options[Placement].value=2;CHECK(at_screen_edge());g_options[Placement].value=0;
 g_menu_row=Style;CHECK(tap(k,VK_RIGHT)==Style&&g_options[Style].value==1);load_settings();CHECK(g_options[Style].value==1);tap(k,VK_RIGHT);CHECK(g_options[Style].value==0);
 g_menu_row=Slip;tap(k,VK_RIGHT);g_options[Slip].value=1;load_settings();CHECK(g_options[Slip].value==0);
 g_menu_row=0;g_key=VK_DOWN;ULONGLONG t=GetTickCount64();int steps=0,last=0;while(GetTickCount64()-t<1000){k.poll(true);if(g_menu_row!=last){last=g_menu_row;steps++;}Sleep(5);}g_key=0;k.poll(true);printf("held 1 s: %d steps\n",steps);
 k.poll(false);CHECK(!g_menu_open);tap(k,VK_END,false);CHECK(!g_menu_open);
 g_front=false;tap(k,VK_END);CHECK(!g_menu_open);g_front=true;
 g_menu_open=true;vise_draw_api_v1 d{};d.size=sizeof d;d.viewport_width=3440;d.viewport_height=1440;d.draw_rect=R;d.draw_rect_outline=O;d.draw_line=Li;d.draw_text_px=Tx;d.measure_text_px=Me;
 g_options[Hdr].value=0;int rows[]={Knots,Special};for(int i=0;i<2;i++){g_menu_row=rows[i];char n[32];sprintf_s(n,"menu%d.txt",i);fopen_s(&o,n,"w");draw_menu(&d);fclose(o);}
 fopen_s(&o,"NUL","w");g_options[Hdr].value=1;LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);d.measure_text_px=[](void*,vise_str_view_t,float,int32_t,float*w,float*h){*w=50;*h=10;};
 d.draw_rect=[](void*,float,float,float,float,float,float,float,float,float){};for(int i=0;i<500;i++)draw_menu(&d);QueryPerformanceCounter(&b);printf("menu draw %.3f ms\n",(b.QuadPart-a.QuadPart)*1e3/f.QuadPart/500);}
