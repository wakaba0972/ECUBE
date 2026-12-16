#include "../ECUBE_Engine/AutoCycle.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
int main(){
 uint16_t n=42;
 assert(auto_cycle::parse("0",n)&&n==0);
 assert(auto_cycle::parse("1",n)&&n==1);
 assert(auto_cycle::parse("3600",n)&&n==3600);
 for(auto s: {"", "3601", "-1", "+1", "1.5", "1e2", " 1", "1 ", "99999999", "00001"})assert(!auto_cycle::parse(s,n));
 assert(!auto_cycle::parse(nullptr,n));
 assert(!auto_cycle::due(0,UINT32_MAX,0));
 assert(!auto_cycle::due(1,59999,0));assert(auto_cycle::due(1,60000,0));
 assert(!auto_cycle::due(3600,215999999,0));assert(auto_cycle::due(3600,216000000,0));
 uint32_t start=UINT32_MAX-30000u;assert(!auto_cycle::due(1,start+59999u,start));assert(auto_cycle::due(1,start+60000u,start));
 uint8_t order[]={3,0,4,1,2};assert(auto_cycle::next(order,5,3)==0);assert(auto_cycle::next(order,5,2)==3);assert(auto_cycle::next(order,5,5)==3);
 puts("Auto rotation tests passed (bounds, disabled, 60 h, wrap, order)");
}
