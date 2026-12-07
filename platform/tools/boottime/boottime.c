#include <stdio.h>
int main(void){unsigned long c,f;asm volatile("isb; mrs %0, cntvct_el0":"=r"(c));asm volatile("mrs %0, cntfrq_el0":"=r"(f));
FILE*u=fopen("/proc/uptime","r");double up;fscanf(u,"%lf",&up);
printf("counter %.2fs since reset, linux uptime %.2fs -> kernel started %.2fs after reset\n",(double)c/f,up,(double)c/f-up);return 0;}
