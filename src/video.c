/*******************************************
**** VIDEO.C - Video Hardware Emulation ****
*******************************************/

/*-- Include Files -----------------------------------------------------------*/
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <string.h>
#include <math.h>

#include "video.h"
#include "video3d.h"
#include "pacifi3d.h"
#include "settings.h"


/*-- Defines -----------------------------------------------------------------*/
/* width = 224, height= 288*/
#define SCREENWIDTH (28*8)
#define SCREENHEIGHT (36*8)
#define SCREENRATIO (((float)SCREENWIDTH)/((float)SCREENHEIGHT))

/* size of the 2D screen when drawn */
#define PICTUREWIDTH 0.5625f
#define PICTUREHEIGHT 0.875f

#define TOTAL_COLORS 0x80

/*-- Imported Variables ------------------------------------------------------*/


/*-- Global Variables --------------------------------------------------------*/
Uint8 tilerom[0x1000];
Uint8 spriterom[0x1000];
Uint8 prom[0x120];
int colortable[0x80];

/* OpenGL palette*/
float glcolors[0x80][3];
float colors[0x10][3];

Uint32 paldata[0x10];
Uint32 paldata2[0x80];

Uint8 tiles[256][8][8];
Uint8 sprites[64][16][16];


SDL_Window       *window;
SDL_Surface      *video_buffer;
SDL_Surface      *tile_layer;

SDL_Rect         screenrect={0,0,SCREENWIDTH,SCREENHEIGHT};

int flipscreen = 0;
int display_mode=THIRD_PERSON;
static int style=STYLE_SHADED;
static bool fullscreen=false;
static float rotx=-50.0f;   /* tilt and turn of the maze */
static float rotz=-25.0f;
int snap_no=0;

/* Dimensions of our window in pixels. */
static int width = 0;
static int height = 0;

int magictile=255;


/*-- Function Prototypes -----------------------------------------------------*/
int     video_init(void);
void    snapshot_init(void);
void    video_palette_init(void);
void    video_tile_init(void);
void    video_sprite_init(void);

void    video_shutdown(void);
void    video_fullscreen_toggle(void);

void    incframeskip(void);

void    drawtile(int tile, int color, int flipx, int flipy, int x, int y);
void    video_draw_screen(void);
void    video_save_snapshot(void);
void    video_setup(void);

/*----------------------------------------------------------------------------*/
static void video_error( const char *message )
{
    fprintf( stderr, "%s\n", message );
    SDL_ShowSimpleMessageBox( SDL_MESSAGEBOX_ERROR, "Pacifi3D", message, window );
    exit( 1 );
}


static void get_settings( settings *s )
{
    s->style = style;
    s->view = display_mode;
    s->fullscreen = fullscreen;
    s->tilt = rotx;
    s->turn = rotz;
}


void video_save_settings( void )
{
    settings s;

    get_settings( &s );
    settings_save( &s );
}


static void load_settings( void )
{
    settings s;

    get_settings( &s );
    settings_load( &s );
    style = s.style;
    display_mode = s.view;
    fullscreen = s.fullscreen;
    rotx = s.tilt;
    rotz = s.turn;
}


int    video_init(void)
{
    SDL_Rect usable;
    char message[1024];
    float scale;
    int w = 800, h = 600;

    /* First, initialize SDL's video subsystem. */
    if( !SDL_InitSubSystem( SDL_INIT_VIDEO ) ) {
        /* Failed, exit. */
        fprintf( stderr, "Video initialization failed: %s\n", SDL_GetError( ) );
        exit( 1 );
    }

    load_settings( );

    window = render_create_window( VERSION1, w, h,
                                   SDL_WINDOW_RESIZABLE |
                                   SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN );
    if( window == NULL ) {
        snprintf( message, sizeof(message),
                  "Pacifi3D needs OpenGL 3.3 or OpenGL ES 3.0, which could not be started. "
                  "Updating your graphics driver may help.\n\n%s", SDL_GetError( ) );
        video_error( message );
    }

    /* Where window sizes are in physical pixels, enlarge to suit the display */
    scale = SDL_GetWindowDisplayScale( window ) / SDL_GetWindowPixelDensity( window );
    if( scale > 1.0f ) {
        if( SDL_GetDisplayUsableBounds( SDL_GetDisplayForWindow( window ), &usable ) ) {
            scale = SDL_min( scale, 0.9f * usable.w / w );
            scale = SDL_min( scale, 0.9f * usable.h / h );
        }
        if( scale > 1.0f ) {
            SDL_SetWindowSize( window, w * scale, h * scale );
            SDL_SetWindowPosition( window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED );
        }
    }

    /* We keep our own time, as the display may not run at Pac-Man's speed */
    SDL_GL_SetSwapInterval( 0 );

    if( fullscreen ) SDL_SetWindowFullscreen( window, true );
    SDL_ShowWindow( window );
    SDL_SyncWindow( window );
    SDL_GetWindowSizeInPixels( window, &w, &h );
    video_resize( w, h );

    /* create 2D pixel buffers for pacman emulation */
    /* bytes are always in R,G,B order, as OpenGL expects */
    video_buffer = SDL_CreateSurface(SCREENWIDTH, SCREENHEIGHT, SDL_PIXELFORMAT_RGBX32);
    tile_layer = SDL_CreateSurface(SCREENWIDTH, SCREENHEIGHT, SDL_PIXELFORMAT_RGBX32);

    if(video_buffer == NULL) {
        fprintf(stderr, "CreateRGBSurface failed: %s\n", SDL_GetError());
        exit(1);
    }
    
    if(tile_layer == NULL) {
        fprintf(stderr, "CreateRGBSurface failed: %s\n", SDL_GetError());
        exit(1);
    }

    snapshot_init();

    video_palette_init();
    video_tile_init();
    video_sprite_init();

    /* initialise 3d objects */
    init_pacman_3d_objs();

    return 1;
}


void video_resize( int w, int h )
{
    /* nothing to draw on, such as when minimised */
    if( w <= 0 || h <= 0 ) return;

    /* store new width and height */
    width=w;
    height=h;

    render_resize( width, height );
}

/*----------------------------------------------------------------------------*/
void    video_shutdown(void)
{
    /* in case the maze is being dragged */
    if (window != NULL) video_save_settings();

    SDL_DestroySurface( video_buffer );
    SDL_DestroySurface( tile_layer );
    render_shutdown();
    if (window != NULL) SDL_DestroyWindow( window );

}

/*----------------------------------------------------------------------------*/


static void set_fullscreen( bool on )
{
    /* the window's new size arrives as an event */
    if( !SDL_SetWindowFullscreen( window, on ) ) {
        fprintf( stderr, "Could not change fullscreen: %s\n", SDL_GetError( ) );
        return;
    }
    fullscreen = on;
    video_save_settings( );
}


void video_fullscreen_toggle(void)
{
    set_fullscreen( (SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN) == 0 );
}


void video_leave_fullscreen(void)
{
    if( SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN ) set_fullscreen( false );
}


/* the maximize button goes to fullscreen */
void video_maximized(void)
{
    if( SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN ) return;

    /* Otherwise leaving fullscreen would go back to a maximized window, and
     * so straight to fullscreen again */
    SDL_RestoreWindow( window );
    SDL_SyncWindow( window );
    set_fullscreen( true );
}


void video_mode_toggle(void)
{
    display_mode=(display_mode+1)%MAX_VIEWS;
    /* reset control direction if returning to non-first person style mode */
    if (display_mode < FIRST_PERSON) {
       input_direction(NORTH);
    }
    video_save_settings();
}


void video_style_toggle(void)
{
    char title[64];

    style=(style+1)%MAX_STYLES;
    snprintf( title, sizeof(title), VERSION1 " - %s", style_names[style] );
    SDL_SetWindowTitle( window, title );
    video_save_settings();
}


/*----------------------------------------------------------------------------*/
void palette_set_color(int i, int red, int green, int blue) {
    colors[i][0]=((float)red)/255.0;
    colors[i][1]=((float)green)/255.0;
    colors[i][2]=((float)blue)/255.0;
    
    paldata[i]=SDL_MapSurfaceRGB(video_buffer,red,green,blue);
}


void    video_palette_init(void)
{
    /* palette calc */
    int i;
    Uint8 * color_prom=prom;

    for (i = 0;i < 0x10;i++)
    {
        int bit0,bit1,bit2,r,g,b;


        /* red component */
        bit0 = (*color_prom >> 0) & 0x01;
        bit1 = (*color_prom >> 1) & 0x01;
        bit2 = (*color_prom >> 2) & 0x01;
        r = 0x21 * bit0 + 0x47 * bit1 + 0x97 * bit2;
        /* green component */
        bit0 = (*color_prom >> 3) & 0x01;
        bit1 = (*color_prom >> 4) & 0x01;
        bit2 = (*color_prom >> 5) & 0x01;
        g = 0x21 * bit0 + 0x47 * bit1 + 0x97 * bit2;
        /* blue component */
        bit0 = 0;
        bit1 = (*color_prom >> 6) & 0x01;
        bit2 = (*color_prom >> 7) & 0x01;
        b = 0x21 * bit0 + 0x47 * bit1 + 0x97 * bit2;

        palette_set_color(i,r,g,b);
        color_prom++;
    }

    color_prom += 0x10;
    /* color_prom now points to the beginning of the lookup table */

    /* character lookup table */
    /* sprites use the same color lookup table as characters */
    for (i = 0;i < TOTAL_COLORS;i++) {
        colortable[i] = *(color_prom++) & 0x0f;
	
	paldata2[i]=paldata[colortable[i]];
	
        glcolors[i][0] = colors[colortable[i]][0];
        glcolors[i][1] = colors[colortable[i]][1];
        glcolors[i][2] = colors[colortable[i]][2];
    }
}




/*---------------------------------------------------------------------------*/
/* tiles */

#if 0
static struct GfxLayout tilelayout =
{
    8,8,    /* 8*8 characters */
    256,    /* 256 characters */
    2,  /* 2 bits per pixel */
    { 0, 4 },   /* the two bitplanes for 4 pixels are packed into one byte */
    { 8*8+0, 8*8+1, 8*8+2, 8*8+3, 0, 1, 2, 3 }, /* bits are packed in groups of four */
    { 0*8, 1*8, 2*8, 3*8, 4*8, 5*8, 6*8, 7*8 },
    16*8    /* every char takes 16 bytes */
};
#endif


void video_tile_init (void) {
    int tile, x, y;

    for (tile=0;tile<256;tile++) {
        for (y=0; y<8; y++) {
            for (x=0; x<4; x++) {
                tiles[tile][x][y]=((tilerom[(tile*16)+y]>>x)&0x01) |
                                      ((tilerom[(tile*16)+y]>>(x+3))&0x02);

                tiles[tile][x+4][y]=((tilerom[(tile*16)+y+8]>>x)&0x01) |
                                      ((tilerom[(tile*16)+y+8]>>(x+3))&0x02);
            }
        }
    }
}



void drawtile(int tile, int color, int flipy, int flipx, int y, int x) {
    Uint32 *pixels;
    int i,j,ti;

    x=SCREENWIDTH-x-8;
    color*=4;

    if(SDL_MUSTLOCK(tile_layer))
    SDL_LockSurface(tile_layer);

    pixels=(Uint32*)tile_layer->pixels;
    pixels+=(y*SCREENWIDTH) + x;

    for (i=0;i<8;i++) {
	ti=flipy?i:(7-i);
        for (j=0;j<8;j++) {
           pixels[j]=paldata2[color + tiles[tile][ti][flipx?j:(7-j)]];
        }
        pixels+=SCREENWIDTH;
    }

    if(SDL_MUSTLOCK(tile_layer))
    SDL_UnlockSurface(tile_layer);

}



void video_inc_tile(void) {
  magictile=(magictile+1)%256;
  printf("magictile=%d\n",magictile);
}

void video_dec_tile(void) {
  magictile=(magictile-1);
  if (magictile==-1) magictile=255;
  printf("magictile=%d\n",magictile);
}


/* tiles */
/*  
    0 = zero
    16 = pill
    20 = power pill

    38 = Quote
    48 - 57 = zero - nine
    64 = transparent
    65 - 90 = A - Z

    93-95 = PTS (title screen)

    96-109 = nail and torn cloth in the second cutscene

    144-175 = fruit, four tiles each: cherry, strawberry, orange, bell,
              apple, melon, Galaxian, key

    176-181 = ghosts on title screen

    206 = gate right
    207 = gate left
    208 = top right corner
    209 = top left corner
    210 = wall right
    211 = wall left
    212 = bottom right corner
    
    218 = top wall (right side of screen)
    219 = top wall (left side of screen)
    220 = bottom wall (right side of screen)
    221 = bottom wall (left side of screen)
    
    222 = top of object (right side of screen)
    223 = top of object (left side of screen)
    
    228 = bottom of object (right side of screen)
    229 = bottom of object (left side of screen)
    230 = top right corner of object
    231 = top left corner of object
    232 = right side of object
    233 = left side of object
    234 = bottom right of object
    235 = botom left of object

*/

static char textlayer[256]={
    1,1,1,1, 1,1,1,1, 1,1,0,0, 0,0,0,0,            /* 0-15 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,1,1,            /* 16-31 */
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,            /* 32-47 */
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,            /* 48-63 */
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,            /* 64-79 */
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,            /* 80-95 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,            /* 96-111 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,            /* 112-127 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,            /* 128-143 */
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,            /* 144-159 */
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1,            /* 160-175 */
    1,1,1,1, 1,1,0,0, 0,0,0,0, 0,0,0,0,            /* 176-191 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,            /* 192-207 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,            /* 208-223 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,            /* 224-239 */
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0             /* 240-255 */
};

/* These are worked out from the video memory at the start of each frame, rather
 * than from the game's own, so that they suit other versions of the game */
static bool maze_shown;
static int view;             /* usually display_mode */

static bool big_pacman_done;

static bool is_wall(int tile) {
    return tile != 64 && tile < 252 && !textlayer[tile] &&
           tile != 16 && tile != 20 && !IS_NAIL(tile);
}


/* one wall is enough, as other screens have none */
static bool has_maze(void) {
    int offs;

    for (offs = 0; offs < videoram_size; offs++) {
        if (is_wall(videoram[offs])) return true;
    }
    return false;
}


/* Title screens and cutscenes have no maze. Views from inside it make no sense
 * there, as they would miss most of what happens. */
static void choose_view(void) {
    view = display_mode;

    /* only these need to know, the second for its floor */
    maze_shown = (view >= FIRST_PERSON || style == STYLE_NIGHT) && has_maze();

    if (view >= FIRST_PERSON && !maze_shown) view = THIRD_PERSON;
}


void drawtile3d(int tile, int color, int flipy, int flipx, int y, int x) {
    if (view == CLASSIC) return;
    /* transparent tiles */
    if(tile==64 || tile>=252) return;

    x=SCREENWIDTH-x-8;

    matrix_push();

    /* text layer */
    if (textlayer[tile]
       || (y==192 && x==80 && tile==16) /* pill on title screen */
       || (y==208 && x==80 && tile==20) /* power pill on title screen */) {
      
      matrix_identity();
      matrix_scale(2.0/SCREENWIDTH, 2.0/SCREENWIDTH, 2.0/SCREENWIDTH);
      render_material(MATERIAL_TEXT);
    } else if (tile==16 || tile==20 || IS_NAIL(tile)) {
      render_material(MATERIAL_SPRITE);
    } else {
      render_material(MATERIAL_WALL);
    }
    
    color*=4;

    x=x+4-(28*4);
    y=-(y+4-(36*4));
    
    matrix_translate(x,y,0);
    if (flipx) FLIPX;
    if (flipy) FLIPY;
    draw_3d_tile(tile,color);
    matrix_pop();
}


#if 0
static struct GfxLayout spritelayout =
{
    16,16,    /* 16*16 sprites */
    64,    /* 64 sprites */
    2,    /* 2 bits per pixel */
    { 0, 4 },    /* the two bitplanes for 4 pixels are packed into one byte */
    { 8*8, 8*8+1, 8*8+2, 8*8+3, 16*8+0, 16*8+1, 16*8+2, 16*8+3,
            24*8+0, 24*8+1, 24*8+2, 24*8+3, 0, 1, 2, 3 },
    { 0*8, 1*8, 2*8, 3*8, 4*8, 5*8, 6*8, 7*8,
            32*8, 33*8, 34*8, 35*8, 36*8, 37*8, 38*8, 39*8 },
    64*8    /* every sprite takes 64 bytes */
};
#endif



void video_sprite_init (void) {
    int sprite, x, y, ty;

    for (sprite=0;sprite<64;sprite++) {
        for (y=0; y<16; y++) {
            ty=y;
            if(y>7) ty+=24;
            for (x=0; x<4; x++) {
                sprites[sprite][x][y]=((spriterom[(sprite*64)+ty]>>x)&0x01)|
                                       ((spriterom[(sprite*64)+ty]>>(x+3))&0x02);

                sprites[sprite][x+4][y]=((spriterom[(sprite*64)+ty+24]>>x)&0x01)|
                                         ((spriterom[(sprite*64)+ty+24]>>(x+3))&0x02);

                sprites[sprite][x+8][y]=((spriterom[(sprite*64)+ty+16]>>x)&0x01)|
                                         ((spriterom[(sprite*64)+ty+16]>>(x+3))&0x02);

                sprites[sprite][x+12][y]=((spriterom[(sprite*64)+ty+8]>>x)&0x01)|
                                          ((spriterom[(sprite*64)+ty+8]>>(x+3))&0x02);
            }
        }
    }
}

#define MINX 0*8
#define MAXX 28*8-1
#define MINY 2*8
#define MAXY 34*8-1


void drawsprite(int sprite, int color, int flipy, int flipx, int y, int x) {
    Uint32 *pixels;

    int pixel;
    int i=0,j=0,ti=0,tj=0;
    int minx=0, maxx=16;
    int miny=0, maxy=16;

    if (magictile>=0 && magictile < 64) sprite=magictile;

    x=SCREENWIDTH-x-16;
    color*=4;

    /* clip */
    if(x < MINX) minx=MINX-x;
    if(x+16 > MAXX) maxx=MAXX-x;
    if(y+16 > MAXY) maxy=MAXY-y;
    if(y < MINY) miny=MINY-y;

    if(SDL_MUSTLOCK(video_buffer))
    SDL_LockSurface(video_buffer);

    pixels=(Uint32*)video_buffer->pixels;
    pixels+=((y+miny)*SCREENWIDTH) + x;

    for (i=miny;i<maxy;i++) {
        ti=flipy?i:(15-i);
        for (j=minx;j<maxx;j++) {
            tj=flipx?j:(15-j);
            pixel=colortable[color+sprites[sprite][ti][tj]];
            if(pixel)
                pixels[j]=paldata[pixel];
        }
        pixels+=SCREENWIDTH;
    }


    if(SDL_MUSTLOCK(video_buffer))
    SDL_UnlockSurface(video_buffer);

}


void drawsprite3d(int sprite, int color, int flipy, int flipx, int y, int x) {
    if (view == CLASSIC) return;

    if (magictile>=0 && magictile < 64) sprite=magictile;

    /* disable pacman for 1st person view */
    if (view == FIRST_PERSON && color == 9) return;

    if(color==0) return;

    x=SCREENWIDTH-x-16;

	
	if ((x+16)<=0) return;
	if (x>MAXX) return;
	if (y>MAXY) return;
	if ((y+16)<=0) return;

    /* Some of its sprites can be off the screen, so draw all of it with the
     * first that isn't */
    if (IS_BIG_PACMAN(sprite)) {
        if (big_pacman_done) return;
        big_pacman_done = true;
    }

    color*=4;
    x=x+8-(28*4);
    y=-(y+8-(36*4));

    matrix_push();
    matrix_translate(x,y,0);
    if (flipx) FLIPX;
    if (flipy) FLIPY;

    render_material(MATERIAL_SPRITE);
    draw_3d_sprite(sprite, color);
    matrix_pop();
}

/* Pac-Man and the ghosts each carry a lamp of their own color */
static void place_lamps(void) {
    int offs;
    bool big_pacman = false;

    render_lamps_off();
    for (offs = 0; offs < spriteram_size; offs += 2) {
        int sprite = spriteram[offs] >> 2;
        int color = 4 * (spriteram[offs + 1] & 0x1f);
        int x = SCREENWIDTH - (spriteram_2[offs] - 31) - 16;
        int y = 272 - spriteram_2[offs + 1];
        float dx = 0.0, dy = 0.0, z = 4.0;
        const float *rgb;

        if (color == 0 || x <= -16 || x > MAXX || y <= -16 || y > MAXY) continue;
        if (sprite == 28 || sprite == 29) {
            rgb = glcolors[color + 2];                      /* scared ghost */
        } else if ((sprite >= 32 && sprite <= 39) || (sprite >= 44 && sprite <= 62) ||
                   (sprite >= 8 && sprite <= 11)) {
            rgb = glcolors[color + 3];
        } else if (IS_BIG_PACMAN(sprite) && !big_pacman) {
            rgb = glcolors[color + 1];
            big_pacman_middle(sprite, &dx, &dy);
            z = 12.0;
            big_pacman = true;
        } else {
            continue;
        }
        render_lamp(x + 8 - 28*4 + dx, -(y + 8 - 36*4) + dy, z, rgb[0], rgb[1], rgb[2]);
    }
}


/*----------------------------------------------------------------------------*/
void video_emulate_video(void)
{
    int offs;

    big_pacman_done = false;
    for (offs = videoram_size - 1; offs > 0; offs--)
    {
        int mx,my,sx,sy;

        mx = offs % 32;
        my = offs / 32;

        if (my < 2)
        {
            if (mx < 2 || mx >= 30) continue; /* not visible */
            sx = my + 34;
            sy = mx - 2;
        }
        else if (my >= 30)
        {
            if (mx < 2 || mx >= 30) continue; /* not visible */
            sx = my - 30;
            sy = mx - 2;
        }
        else
        {
            sx = mx + 2;
            sy = my - 2;
        }

        if (flipscreen)
        {
            sx = 35 - sx;
            sy = 27 - sy;
        }

        if (dirtybuffer[offs]) {
            dirtybuffer[offs]=0;
            drawtile(videoram[offs],
                 colorram[offs] & 0x1f,
                 flipscreen, flipscreen,
                 sx*8,sy*8);
        }


        drawtile3d(videoram[offs],
                 colorram[offs] & 0x1f,
                 flipscreen, flipscreen,
                 sx*8,sy*8);
    }

    if (style == STYLE_NIGHT && maze_shown) draw_floor();

    /* copy tile layer onto video_buffer */
    SDL_BlitSurface(tile_layer,&screenrect,video_buffer,&screenrect);

    /* Draw the sprites. Note that it is important to draw them exactly in this */
    /* order, to have the correct priorities. */
    for (offs = spriteram_size - 2;offs > 2*2;offs -= 2)
    {
        int sx,sy;

        sx = 272 - spriteram_2[offs + 1];
        sy = spriteram_2[offs] - 31;

        drawsprite(spriteram[offs] >> 2,
                spriteram[offs + 1] & 0x1f,
                spriteram[offs] & 1,spriteram[offs] & 2,
                sx,sy);

        drawsprite3d(spriteram[offs] >> 2,
                spriteram[offs + 1] & 0x1f,
                spriteram[offs] & 1,spriteram[offs] & 2,
                sx,sy);
    }
    /* In the Pac Man based games (NOT Pengo) the first two sprites must be offset */
    /* one pixel to the left to get a more correct placement */
    for (offs = 2*2;offs >= 0;offs -= 2)
    {
        int sx,sy;

        sx = 272 - spriteram_2[offs + 1];
        sy = spriteram_2[offs] - 31;

        drawsprite(spriteram[offs] >> 2,
                spriteram[offs + 1] & 0x1f,
                spriteram[offs] & 1,spriteram[offs] & 2,
                sx,sy + 1);

        drawsprite3d(spriteram[offs] >> 2,
                spriteram[offs + 1] & 0x1f,
                spriteram[offs] & 1,spriteram[offs] & 2,
                sx,sy + 1);
    }
}


void drawpacman2D (void) {
  if(SDL_MUSTLOCK(video_buffer)) SDL_LockSurface(video_buffer);
  render_picture(video_buffer->pixels, SCREENWIDTH, SCREENHEIGHT, PICTUREWIDTH, PICTUREHEIGHT);
  if(SDL_MUSTLOCK(video_buffer)) SDL_UnlockSurface(video_buffer);
}


void video_mouse_rot(float xrel, float yrel) {
    rotx=rotx+yrel/4.0f;
    rotz=rotz+xrel/4.0f;
    
    rotx=SDL_clamp(rotx, MINTILT, MAXTILT);
    rotz=SDL_clamp(rotz, MINTURN, MAXTURN);

}


void video_isometric_view (void) {
  /* setup isometric view */
  matrix_identity();
  matrix_translate(0.0,0.0,-2.75);
  matrix_rotate(rotx, 1, 0 ,0);
  matrix_rotate(rotz, 0, 0, 1);
  matrix_scale(3.75/SCREENWIDTH,3.75/SCREENWIDTH,3.75/SCREENWIDTH);

}




/* horz =
   2c
   2e
   
   
   both =
   30
   
   vert =
   2d
   2f
   
   dying=34-3f
*/
static float olddirection=-90.0;
static float playerx=0.0;
static float playery=0.0;
static float direction=-90.0;
static float playerheight=-8.0;
void video_pacman_view (void) {
    int offs;
    int sprite = 0;
    int flipx = 1;
    int flipy = 1;
    int color = 0;
    int y = SCREENHEIGHT / 2;
    int x = SCREENWIDTH / 2;

    /* Draw the sprites. Note that it is important to draw them exactly in this */
    /* order, to have the correct priorities. */
    for (offs = spriteram_size - 2;offs > 2*2;offs -= 2)
    {
        int sx,sy;

	color  = spriteram[offs + 1] & 0x1f;
	if (color == 9) {
	    sx = 272 - spriteram_2[offs + 1];
            sy = spriteram_2[offs] - 31;
	    sprite = spriteram[offs] >> 2;
	    flipy  = spriteram[offs] & 1;
	    flipx  = spriteram[offs] & 2;
	    y = sx;
	    x = sy;
	    break;
	}
    }
    /* In the Pac Man based games (NOT Pengo) the first two sprites must be offset */
    /* one pixel to the left to get a more correct placement */
    if (color != 9) {
      for (offs = 2*2;offs >= 0;offs -= 2)
      {
          int sx,sy;
	  color  = spriteram[offs + 1] & 0x1f;
	  if (color == 9) {
              sx = 272 - spriteram_2[offs + 1];
              sy = spriteram_2[offs] - 31;

              sprite = spriteram[offs] >> 2;

	      flipy  = spriteram[offs] & 1;
	      flipx  = spriteram[offs] & 2;
	      y = sx;
	      x = sy + 1;
	      break;
	  }
      }
    }

    if (color == 9) {
	x=SCREENWIDTH-x-16;
	playerx=2.0f*((((float)(x+8))/((float)SCREENWIDTH))-0.5)*SCREENRATIO;
	playery=-2.0f*((((float)(y+8))/((float)SCREENHEIGHT))-0.5)/SCREENRATIO;

	playerx=(28*4)-x-8;
	playery=(36*4)-y-8;

	/* face in pacmans directions (north) */
	if(sprite<0x30) {
	   if (sprite & 0x01) {
	     if (flipy) {
	       /* north */
	       direction=0;
	       input_direction(NORTH);
	     } else {
	       /* south */
	       direction=180;
	       input_direction(SOUTH);
	     }
	   } else {
	     if (flipx) {
	       /* west */
	       direction=270;
	       input_direction(WEST);
	     } else {
	       /* east */
	       direction=90;
	       input_direction(EAST);
	     }
	   }
	}

	/* change height on death */
	if (sprite<0x34 || sprite >0x3f) {
	  playerheight= -8.0;
	} else {
	  playerheight= -8.0 * (0x40-sprite) / 12.0f;
	}
    }

    /* scale for sprite and viewer */
    matrix_scale(3.0*8.0,3.0*8.0,3.0*8.0);
    matrix_translate(0,0,-8.0);

    /* chase mode */
    if (view == CHASE_VIEW) {
        /* move slightly behind and up */
        matrix_translate(0,-8,-56.0);
        /* point down a little */
        matrix_rotate(20.0,1,0,0);
    }

    if (olddirection != direction) {
	float diff=direction-olddirection;

	if (diff>180.0 || diff<-180.0) diff=-diff;
	if (diff<0) diff=-9.0;
	else diff=9.0;
    	direction=olddirection+diff;
    	if (direction<0) direction+=360.0;
    	if (direction>360) direction-=360.0;
        olddirection=direction;
    }


    /* rotate to pacmans direction */
    matrix_rotate(direction,0,1,0);

    /* move to pacmans position */
    matrix_translate(playerx,playerheight,playery);

    /* correct plane */
    matrix_rotate(-90,1,0,0);


}


void video_draw_screen (void) {

  choose_view();

  /* Clear the color and depth buffers. */
  render_begin(view == CLASSIC ? STYLE_FLAT : style);
  matrix_identity();

  /* setup view */
  if (display_mode >= FIRST_PERSON) {
    /* follows Pac-Man even when not used, to be in the right place afterwards */
    video_pacman_view();
  }
  if (view == THIRD_PERSON) {
    video_isometric_view();
  }

  /* the light stays still as the view turns */
  render_sun(-0.4, 0.5, 0.8);
  place_lamps();

  /* emulate pacman display hardware */
  video_emulate_video();
  /* The whole maze is seen from further away, so its glow is smaller. Otherwise
   * it fills the paths and hides the walls. */
  if (view == THIRD_PERSON) {
    render_finish(1.4f, 0.25f);
  } else {
    render_finish(1.0f, 1.0f);
  }

  /* draw 2D pacman display */
  if (view != CLASSIC) {
    matrix_identity();
    matrix_translate(-1.40f,1.00f,0.5f);
    matrix_scale(0.75f,0.75f,0.75f);
  } else {
    matrix_translate(-0.9,1.4,0.0);
    matrix_scale(3.2,3.2,1.0);
  }
  drawpacman2D();

  /* render frame */
  SDL_GL_SwapWindow(window);
}



/* SDL can save PNG from 3.4, older ones only BMP */
#if SDL_VERSION_ATLEAST(3, 4, 0)
#define SNAP_NAME "snap%04d.png"
#define SNAP_SAVE SDL_SavePNG
#else
#define SNAP_NAME "snap%04d.bmp"
#define SNAP_SAVE SDL_SaveBMP
#endif

void snapshot_init(void)
{
    /* This function sets up snapshot number */
    char filename[30];
    FILE *fp;

    snap_no=0;

    sprintf(filename,SNAP_NAME, snap_no);

    while((fp=fopen(filename,"r"))!=NULL)
    {
        fclose(fp);
        snap_no++;
        sprintf(filename,SNAP_NAME, snap_no);
    }
}




void video_save_snapshot(void)
{
    SDL_Surface *temp;
    unsigned char *pixels;
    int i;
    char filename[30];
    FILE *fp;

    sprintf(filename,SNAP_NAME, snap_no);
    while((fp=fopen(filename,"r"))!=NULL)
    {
        fclose(fp);
        snap_no++;
        sprintf(filename,SNAP_NAME, snap_no);
    }

    temp = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBX32);
    if (temp == NULL) return;

    pixels = malloc(4 * width * height);
    if (pixels == NULL) {
            SDL_DestroySurface(temp);
            return;
    }

    render_read_pixels(width, height, pixels);

    for (i=0; i<height; i++)
            memcpy(((char *) temp->pixels) + temp->pitch * i, 
                   pixels + 4*width * (height-i-1),
                   width*4);
    free(pixels);

    if (!SNAP_SAVE(temp, filename)) {
            fprintf(stderr, "Could not save %s: %s\n", filename, SDL_GetError());
    }
    SDL_DestroySurface(temp);

}

