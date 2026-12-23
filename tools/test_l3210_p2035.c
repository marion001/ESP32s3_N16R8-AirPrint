#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "printer_driver.h"
const printer_driver_t brother_hl_1110_driver={0},brother_hl_1200_driver={0},brother_hl_2130_driver={0},brother_hl_l2300d_driver={0},brother_dcp_1510_driver={0},brother_dcp_l2520d_driver={0},brother_mfc_l2700d_driver={0},brother_brlaser_driver={0};
static int rows,pages;
static int sink(void *ctx,const uint8_t *p,size_t n){
 (void)ctx;
 assert(pages||n<2||p[0]!=27||p[1]!='*');
 if(n==20&&p[0]==27){assert(p[12]=='i'&&p[15]==1);rows++;}
 if((n==1 && *p==12) || (n==5 && !memcmp(p,"\033*rB\f",5)))pages++;
 return 0;
}
int main(void){
 const printer_driver_t *d=printer_driver_match(0x04b8,0x1188,"CMD:ESCPL2;");
 assert(d&&!strcmp(d->id,"epson-l3210"));
 assert(d==printer_driver_match(0,0,"MFG:EPSON;MDL:L3210 Series;CMD:ESCPL2;"));
 assert(!strcmp(printer_driver_match(0x04b8,0,"MFG:EPSON;MDL:LQ-310;CMD:ESCPL2;")->id,"epson-escp24"));
 printer_io_t io={.write=sink};
 assert(!d->test_page(d,&io,300,"test"));
 fprintf(stderr,"rows %d pages %d\n",rows,pages); assert(rows==3838&&pages==1);
 d=printer_driver_match(0x03f0,0x5d17,"CMD:ACL;FWVER:20081120;");
 assert(d&&!strcmp(d->id,"generic-pcl5-p2035"));
 assert(d==printer_driver_match(0x03f0,0x5d17,"CMD:ZJS,PJL,ACL,PCL;FWVER:20120105;"));
 assert(d==printer_driver_match(0,0,"MFG:Hewlett-Packard;MDL:HP LaserJet P2035;CMD:ACL;"));
 assert(!d->test_page(d,&io,600,"test"));
 assert(pages==2);
 printf("PASS P2035, L3210, LQ-310, A4 %d rows\n",rows);
}

