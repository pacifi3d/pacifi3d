

#include "driver.h"
#include "streams.h"

#define BUFFERSIZE 8192            /* in samples */
#define FREQUENCY 48000
#define SAMPLES 1024
#define TARGET_FILL (SAMPLES*5/2)  /* samples to keep queued, about 53ms */
#define MAXFRAMETIME 50            /* ms */
static SDL_AudioStream *snd_stream = NULL;   /* NULL if there is no sound */
static Sint16 play_buffer[BUFFERSIZE];

static int snd_enabled=1;

/* shared with the audio thread, use SDL_LockAudioStream */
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
	REGION_SOUND1,	/* memory region */
	0		/* not stereo */
};


static struct MachineSound pacman_machine_sound =
{
	NAMCO,
	&namco_interface,
	"namco"
};

int snd_err=1;

/* Callback for sound (runs on the audio thread) */
static void SDLCALL _snd_callback(void* unused, SDL_AudioStream *stream, int needed, int total)
{
  Sint16 out[256];
  int count = (needed + sizeof(Sint16) - 1) / sizeof(Sint16);
  int i = 0;

  /* after running dry, stay quiet until there is a safe amount again */
  if (!snd_primed && snd_fill >= TARGET_FILL) snd_primed = 1;

  while (count-- > 0) {
    if (snd_primed && snd_fill > 0) {
      last_sample = play_buffer[snd_read];
      snd_read = (snd_read + 1) % BUFFERSIZE;
      snd_fill--;
    } else {
      /* fade out rather than click */
      snd_primed = 0;
      last_sample = last_sample * 63 / 64;
    }
    out[i++] = last_sample;
    if (i == SDL_arraysize(out) || count == 0) {
      SDL_PutAudioStreamData(stream, out, i * sizeof(Sint16));
      i = 0;
    }
  }
}


/* queue samples for playing */
void sound_write(const Sint16 *data, int count) {
  int i;

  if (snd_stream == NULL) return;

  SDL_LockAudioStream(snd_stream);
  for (i=0; i<count && snd_fill<BUFFERSIZE; i++) {
    /* when muted keep the buffer moving, but with silence */
    play_buffer[(snd_read + snd_fill) % BUFFERSIZE] = snd_enabled ? data[i] : 0;
    snd_fill++;
  }
  SDL_UnlockAudioStream(snd_stream);
}


/* Number of samples to generate for the next frame.
 *
 * The sound card's clock and our frame rate never match exactly, so follow
 * the measured frame time and nudge the buffer towards TARGET_FILL. This does
 * not alter the pitch as samples are always generated at FREQUENCY. */
int sound_frame_length(void) {
  static float frame_time = REFRESHTIME;   /* smoothed, in ms */
  static Uint64 last_time = 0;
  Uint64 now = SDL_GetTicksNS();
  float elapsed;
  int fill, count;

  if (last_time != 0) {
    elapsed = (float)(now - last_time) / SDL_NS_PER_MS;
    if (elapsed > MAXFRAMETIME) elapsed = MAXFRAMETIME;
    frame_time += (elapsed - frame_time) / 16.0f;
  }
  last_time = now;

  if (snd_stream == NULL) return FREQUENCY / FPS;

  SDL_LockAudioStream(snd_stream);
  fill = snd_fill;
  SDL_UnlockAudioStream(snd_stream);

  count = (int)(frame_time * FREQUENCY / 1000.0f) + (TARGET_FILL - fill) / 16;
  return count < 1 ? 1 : count;
}


void sound_init(void) {
  const SDL_AudioSpec desired = { SDL_AUDIO_S16, 1, FREQUENCY };
  char samples[16];

  /* ask for small regular requests, so that TARGET_FILL is enough */
  SDL_snprintf(samples, sizeof(samples), "%d", SAMPLES);
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, samples);

  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    snd_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                           &desired, _snd_callback, NULL);
  }
  if (snd_stream == NULL) {
    fprintf(stderr,"Couldn't Start Sound: %s\n", SDL_GetError());
  }

  /* start sound hardware */
  streams_sh_start();
  namco_sh_start(&pacman_machine_sound);
  
  /* start soundcard */
  if (snd_stream != NULL) SDL_ResumeAudioStreamDevice(snd_stream);
}


void sound_toggle(void) {
  snd_enabled = !snd_enabled;
}


void sound_stop(void) {
  /* also closes the device */
  SDL_DestroyAudioStream(snd_stream);
  snd_stream = NULL;
  namco_sh_stop();
  streams_sh_stop();
}


void sound_update(void) {
  streams_sh_update();
}

