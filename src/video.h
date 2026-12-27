/*******************************************
**** VIDEO.H - Video Hardware Emulation ****
****            Header File             ****
*******************************************/

#ifndef	VIDEO_H
#define VIDEO_H

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

/*-- Global Variables ------------------------------------------------------*/
extern SDL_Window *window;

/*-- video.c functions ----------------------------------------------------*/
int  video_init(void);
void video_shutdown(void);
int  video_set_mode(int);
void video_draw_screen(void);
void video_save_snapshot(void);
void video_setup(void);
void setup_opengl( int width, int height );
void video_fullscreen_toggle(void);
void video_mode_toggle(void);
void video_mouse_rot(float xrel, float yrel);
void video_inc_tile(void);
void video_dec_tile(void);
void incframeskip(void);

// void (*blitter)(void);

extern Uint8 tilerom[0x1000];
extern Uint8 spriterom[0x1000];
extern Uint8 prom[0x120];

enum views {CLASSIC, THIRD_PERSON, FIRST_PERSON, CHASE_VIEW, MAX_VIEWS};


static const GLfloat flipxmatrix[16] = {
    -1.0, 0.0, 0.0, 0.0,
     0.0, 1.0, 0.0, 0.0,
     0.0, 0.0, 1.0, 0.0,
     0.0, 0.0, 0.0, 1.0
};

static const GLfloat flipymatrix[16] = {
     1.0, 0.0, 0.0, 0.0,
     0.0,-1.0, 0.0, 0.0,
     0.0, 0.0, 1.0, 0.0,
     0.0, 0.0, 0.0, 1.0
};

#define FLIPX    (glMultMatrixf(flipxmatrix))
#define FLIPY    (glMultMatrixf(flipymatrix))


#endif /* VIDEO_H */

