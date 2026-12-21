#include "reader.hpp"
#include "vise.h"
#include <cstdio>
#include <cstdlib>
static uint64_t g_b; static uint32_t g_ts=0x6AF783D4;
static void VISE_CALL lg(void*,vise_log_level_t,vise_str_view_t m){printf("  host log: %.*s\n",(int)m.len,m.data);}
static vise_status_t VISE_CALL ti(void*,vise_target_image_info_v1*o){o->base_address=g_b;o->coff_timestamp=g_ts;return VISE_OK;}
int main(int c,char**v){
  DWORD pid=atoi(v[1]);uint64_t base=strtoull(v[2],0,16);HANDLE h=OpenProcess(0x0410,FALSE,pid);
  speedo::Reader r(h,base);printf("bind %d\n",r.bind());
  LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);double tot=0,mx=0;
  for(int i=0;i<200;i++){QueryPerformanceCounter(&a);auto s=r.sample();QueryPerformanceCounter(&b);double us=(b.QuadPart-a.QuadPart)*1e6/f.QuadPart;tot+=us;if(us>mx)mx=us;
   if(i%50==0)printf("gear %d fuel %.3f nos %.2f on %d dmg %.3f slip %d left %d right %d low %d high %d | ",s.gear,s.fuel,s.nitrous,s.nitrous_active,s.engine_damage,s.wheelspin,s.left,s.right,s.low_beam,s.high_beam),printf("vehicle %d speed %.2f revs %d %.3f paused %d popups %d/%x\n",s.handle!=0,s.speed,s.revs_valid,s.revs,s.paused,s.popups_valid,s.popups);Sleep(10);}
  printf("sample avg %.1f us max %.1f us\n",tot/200,mx);
  HMODULE m=LoadLibraryA(v[3]);auto in=(vise_plugin_entry_fn)GetProcAddress(m,"vise_plugin_init");auto sh=(vise_plugin_shutdown_fn)GetProcAddress(m,"vise_plugin_shutdown");
  vise_host_api_v1 host{};host.size=sizeof host;host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;host.log=lg;host.target_image=ti;host.is_menu_open=[](void*,int32_t*o){*o=0;return VISE_OK;};host.register_tick=[](void*c,vise_tick_fn f,void*u,vise_handle_t*){puts(" tick+");f(u,.01);return VISE_OK;};host.unregister_tick=[](void*,vise_handle_t){puts(" tick-");return VISE_OK;};host.register_hud=[](void*,vise_hud_fn,void*,vise_handle_t*){puts(" hud+");return VISE_OK;};host.unregister_hud=[](void*,vise_handle_t){puts(" hud-");return VISE_OK;};g_b=(uint64_t)GetModuleHandle(0);
  vise_plugin_info_v1 info{};
  for(int k=0;k<3;k++){printf("init %d",in(&host,&info));Sleep(50);printf(" block %.8s state %u",(char*)0x510000000000,*(uint32_t*)0x51000000000C);sh(&host);MEMORY_BASIC_INFORMATION i;VirtualQuery((void*)0x510000000000,&i,sizeof i);printf(" freed %d\n",i.State==MEM_FREE);}
  g_ts=1;printf("wrong build -> %d\n",in(&host,&info));}
