

#include "driver.h"
#include "streams.h"

#define BUFFERSIZE 8192            /* in samples */
#define FREQUENCY 48000
#define SAMPLES 1024
#define TARGET_FILL (SAMPLES*5/2)  /* samples to keep queued, about 53ms */
#define MAXFRAMETIME 50            /* ms */
static SDL_AudioSpec desired;
static Sint16 play_buffer[BUFFERSIZE];

static int snd_enabled=1;
static int snd_open=0;

/* shared with the audio thread, use SDL_LockAudio */
static int snd_read = 0;
static int snd_fill = 0;           /* samples queued */
static int snd_primed = 0;
static int last_sample = 0;


/* pacman namco interface */
static struct namco_interface namco_interface =
{
	3072000/32,	/* sample rate */
	3,		/* number of voices */
	100,		/* playback volume */
	REGION_SOUND1	/* memory region */
};


static struct MachineSound pacman_machine_sound =
{
	NAMCO,
	&namco_interface,
	"namco"
};

int snd_err=1;

/* Callback for sound (runs on the audio thread) */
static void _snd_callback(void* unused, Uint8 *stream, int len)
{
  Sint16 *out = (Sint16*)stream;
  int count = len / sizeof(Sint16);
  int i;

  /* after running dry, stay quiet until there is a safe amount again */
  if (!snd_primed && snd_fill >= TARGET_FILL) snd_primed = 1;

  for (i=0; i<count; i++) {
    if (snd_primed && snd_fill > 0) {
      last_sample = play_buffer[snd_read];
      snd_read = (snd_read + 1) % BUFFERSIZE;
      snd_fill--;
    } else {
      /* fade out rather than click */
      snd_primed = 0;
      last_sample = last_sample * 63 / 64;
    }
    out[i] = last_sample;
  }
}


/* queue samples for playing */
void sound_write(const Sint16 *data, int count) {
  int i;

  if (!snd_open) return;

  SDL_LockAudio();
  for (i=0; i<count && snd_fill<BUFFERSIZE; i++) {
    /* when muted keep the buffer moving, but with silence */
    play_buffer[(snd_read + snd_fill) % BUFFERSIZE] = snd_enabled ? data[i] : 0;
    snd_fill++;
  }
  SDL_UnlockAudio();
}


/* Number of samples to generate for the next frame.
 *
 * The sound card's clock and our frame rate never match exactly, so follow
 * the measured frame time and nudge the buffer towards TARGET_FILL. This does
 * not alter the pitch as samples are always generated at FREQUENCY. */
int sound_frame_length(void) {
  static float frame_time = REFRESHTIME;   /* smoothed, in ms */
  static Uint32 last_time = 0;
  Uint32 now = SDL_GetTicks();
  int elapsed, fill, count;

  if (last_time != 0) {
    elapsed = now - last_time;
    if (elapsed > MAXFRAMETIME) elapsed = MAXFRAMETIME;
    frame_time += (elapsed - frame_time) / 16.0f;
  }
  last_time = now;

  if (!snd_open) return FREQUENCY / FPS;

  SDL_LockAudio();
  fill = snd_fill;
  SDL_UnlockAudio();

  count = (int)(frame_time * FREQUENCY / 1000.0f) + (TARGET_FILL - fill) / 16;
  return count < 1 ? 1 : count;
}


void sound_init(void) {

  /* set desired sound mode */
  desired.freq = FREQUENCY;
  desired.samples = SAMPLES;
  desired.format = AUDIO_S16SYS;
  desired.channels = 1;
  desired.callback = _snd_callback;
  desired.userdata = NULL;

  if (SDL_InitSubSystem(SDL_INIT_AUDIO) || SDL_OpenAudio(&desired, NULL)) {
    fprintf(stderr,"Couldn't Start Sound: %s\n", SDL_GetError());
  } else {
    snd_open = 1;
  }

  /* start sound hardware */
  streams_sh_start();
  namco_sh_start(&pacman_machine_sound);
  
  /* start soundcard */
  if (snd_open) SDL_PauseAudio(0);
}


void sound_toggle(void) {
  snd_enabled = !snd_enabled;
}


void sound_stop(void) {
  if (snd_open) {
    SDL_CloseAudio();
    snd_open = 0;
  }
  namco_sh_stop();
  streams_sh_stop();
}


void sound_update(void) {
  streams_sh_update();
}

