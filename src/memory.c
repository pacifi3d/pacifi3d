/************************
*** Z80 CPU Interface ***
************************/

//-- Include Files ----------------------------------------------------------
#include 	<stdio.h>
#include 	<stdlib.h>
#include	"pacifi3d.h"
#include        "jgz80/z80.h"

/* includes for sound */
#include        "driver.h"
#include        "namco.h"

//-- Variables --------------------------------------------------------------
Uint8		memory[0x10000];
Uint8           soundprom[0x200];
int		videoram_size=0x400;
int		spriteram_size=0x10;
Uint8           dirtybuffer[0x400];
Uint8         * videoram=&memory[0x4000];
Uint8         * colorram=&memory[0x4400];
Uint8	      * spriteram=&memory[0x4ff0];
Uint8         * spriteram_2=&memory[0x5060];

typedef Uint8 (*readhandler)(int Addr);
typedef void (*writehandler)(int Addr,Uint8 Value);

readhandler readmem[0x10000];
writehandler writemem[0x10000];


/* read functions */
Uint8 memory_r (int Addr);
/* write functions */
void memory_w (int Addr,Uint8 Value);
void MWA_NOP (int Addr,Uint8 Value);
void videoram_w (int Addr,Uint8 Value);
void colorram_w (int Addr,Uint8 Value);
void sound_enable_w (int Addr,Uint8 Value);
void sound_w (int Addr,Uint8 Value);


//---------------------------------------------------------------------------
void memory_init(void)
{
    int i;
    /* init memory space */
    for(i=0;i<0x10000;i++) {
        memory[i]=0;
        readmem[i]=memory_r;
        writemem[i]=memory_w;
    }
    
    /* inputs */
    for(i=0x0000;i<=0x003f;i++) {
        readmem[i+0x5000]=input_port_0_r;
        readmem[i+0x5040]=input_port_1_r;
        readmem[i+0x5080]=input_port_2_r;
        readmem[i+0x50c0]=input_port_3_r;
    }
    
    /* video hardware */
    for(i=0x0000;i<=0x03ff;i++) {
        writemem[i+0x4000]=videoram_w;
        writemem[i+0x4400]=colorram_w;
        writemem[i+0xc000]=videoram_w;
        writemem[i+0xc400]=colorram_w;
    }
    
    /* sound hardware */
    writemem[0x5001]=sound_enable_w;
    pengo_soundregs=&memory[0x5040];
    for(i=0x5040; i<=0x505f; i++) {
        writemem[i]=sound_w;
    }
    
    /* other */
    writemem[0x5002]=MWA_NOP;
    writemem[0xffff]=MWA_NOP;
}



/* Memory read Functions */
Uint8 memory_r(int Addr)
{
    return memory[Addr];
}


/* Memory Write Functions */
void MWA_NOP (int Addr, Uint8 Value) {return;}

void memory_w (int Addr, Uint8 Value) {
    memory[(int)Addr]=Value;
}

void videoram_w (int Addr, Uint8 Value) {
    Addr&=0x3ff;
    if (videoram[Addr]!=Value) {
	dirtybuffer[Addr]=1;
        videoram[Addr]=Value;
    }
}

void colorram_w (int Addr, Uint8 Value) {
    Addr=(Addr - 0x400)&0x3ff;
    if (colorram[Addr]!=Value) {
	dirtybuffer[Addr]=1;
        colorram[Addr]=Value;
    }
}

void sound_enable_w (int Addr,Uint8 Value) {
    pengo_sound_enable_w(Addr,Value);
}

void sound_w (int Addr,Uint8 Value) {
    Addr = (Addr - 0x5040) & 0x1f;
    pengo_sound_w(Addr, Value);
}


/* What the Z80 calls */
static uint8_t cpu_read(void *unused, uint16_t addr) {
    return readmem[addr](addr);
}

static void cpu_write(void *unused, uint16_t addr, uint8_t value) {
    writemem[addr](addr, value);
}

/* only the lower half of a port's address is used */
static uint8_t cpu_in(z80 *cpu, uint16_t port) {
    fprintf(stderr,"Unhandled port read address=0x%04x\n",port & 0xff);
    return 0xff;
}

static void cpu_out(z80 *cpu, uint16_t port, uint8_t value) {
    port &= 0xff;
    if (port == 0) {
        set_interrupt_vector(value);
    } else {
        fprintf(stderr,"Unhandled port write address=0x%04x data=0x%02x\n",port,value);
    }
}

void memory_connect(z80 *cpu) {
    cpu->read_byte = cpu_read;
    cpu->write_byte = cpu_write;
    cpu->port_in = cpu_in;
    cpu->port_out = cpu_out;
}
