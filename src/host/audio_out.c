/* Copiado de ProjectDivaRecomp (src/host/audio_out.c), MIT, (c) Rhalekey. Sin audio_out_waits, que aquí no se usa. */
/* Plays what the game sends to its audio channels.
 *
 * The game does its own decoding and mixing, then hands finished PCM to a few
 * channels. Each channel gets a queue here, and a thread adds the queues together
 * and feeds them to the sound card with waveOut, which needs no extra libraries.
 *
 * Latency is the point to watch in a rhythm game. The buffers below add about 46 ms.
 * A queue grows by itself: the card's clock is not the computer's, so the game hands
 * over a little more than is played, and whatever time a queue spends empty stays
 * added to it for good. One measured run reached 186 ms in 14 minutes. So a queue past
 * QUEUE_TARGET plays one frame more in each buffer, a change of 0.2% that cannot be
 * heard. That takes many seconds to undo a moment the game was held up, as when a
 * controller is plugged in or a song loads, and meanwhile the sound comes late to the
 * notes. The game hands sound over in bursts, so how long a queue is at one moment says
 * little; the shortest it has been over half a second says what stays. When even that is
 * well past the target, what stays past it is cut at once. While a song plays the queue
 * holds steady and only a hold-up makes it long; the title and its demo are heavier, keep
 * it longer, and late sound does not matter there, so with no song on it is cut only past
 * a fifth of a second. It has to be: a card that keeps running dry fills the queue, and a
 * full one loses its oldest sound at every block, heard as a stutter (issue 6). A queue
 * that runs dry waits for its preroll again: one longer gap sounds better than many short. */

#include "audio_out.h"

#include <psprecomp/hle.h>

#include <psprecomp/port.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#include <mmsystem.h>
#else
#include <SDL3/SDL.h>
#endif

#define RATE          44100
#define SLOTS         16
#define QUEUE_FRAMES  44100
#define QUEUE_TARGET  1536     /* past this a queue is played off a little faster */
#define QUEUE_TRIM    (QUEUE_TARGET * 3 / 2)   /* past this all the time, it is cut back at once */
#define QUEUE_TRIM_MENU (RATE / 5)             /* the same with no song on */
#define TRIM_LOOKS    43       /* buffers looked over for the shortest a queue has been: half a second */
#define PREROLL       1536     /* hold a queue back until it has this much */
#define BUFFERS       4        /* to start with: one more each time the card keeps running dry */
#define MAX_BUFFERS   16
#define BUFFER_FRAMES 512

typedef struct {
    int16_t pcm[QUEUE_FRAMES * 2];
    uint32_t head, count;
    int primed;
    uint32_t shortest, looks;   /* the shortest it has been over the last `looks` buffers */
} queue_t;

static queue_t *g_queue;
static CRITICAL_SECTION g_lock;
static volatile LONGLONG g_underruns;
static volatile LONGLONG g_trims;
static volatile LONG g_queued_now;
static volatile ULONGLONG g_song_seen_ms;   /* when the game last said a song was on */
#define SONG_GONE_MS 500

static void queue_drop(queue_t *q, uint32_t frames) {
    q->head = (q->head + frames) % QUEUE_FRAMES;
    q->count -= frames;
}

void audio_out_submit(int slot, const int16_t *samples, uint32_t frames, int stereo, uint32_t vl, uint32_t vr) {
    if (!g_queue || slot < 0 || slot >= SLOTS) return;
    queue_t *q = &g_queue[slot];
    EnterCriticalSection(&g_lock);
    for (uint32_t i = 0; i < frames; i++) {
        const int32_t l = stereo ? samples[i * 2] : samples[i];
        const int32_t r = stereo ? samples[i * 2 + 1] : samples[i];
        if (q->count == QUEUE_FRAMES) queue_drop(q, 1);
        const uint32_t at = (q->head + q->count) % QUEUE_FRAMES;
        q->pcm[at * 2] = (int16_t)((l * (int32_t)vl) >> 15);
        q->pcm[at * 2 + 1] = (int16_t)((r * (int32_t)vr) >> 15);
        q->count++;
    }
    LeaveCriticalSection(&g_lock);
}

static void mix(int16_t *out, uint32_t frames) {
    static int32_t sum[BUFFER_FRAMES * 2];
    int short_of_data = 0;
    uint32_t longest = 0;
    memset(sum, 0, sizeof(int32_t) * frames * 2);

    EnterCriticalSection(&g_lock);
    for (int s = 0; s < SLOTS; s++) {
        queue_t *q = &g_queue[s];
        if (!q->primed) {
            if (q->count < PREROLL) continue;
            q->primed = 1;
        }
        if (!q->looks || q->count < q->shortest) q->shortest = q->count;
        if (++q->looks >= TRIM_LOOKS) {
            if (q->shortest > (GetTickCount64() - g_song_seen_ms < SONG_GONE_MS ? QUEUE_TRIM : QUEUE_TRIM_MENU)) {
                queue_drop(q, q->shortest - QUEUE_TARGET);
                InterlockedIncrement64(&g_trims);
            }
            q->looks = 0;
        }
        if (q->count > longest) longest = q->count;
        /* A little short, as when a block comes a millisecond late: what there is, stretched over the
         * whole buffer, instead of a silence until the preroll is back. */
        const uint32_t take = q->count < frames / 2 ? q->count : frames;
        if (take < frames) {
            short_of_data = 1;
            q->primed = 0;
        }
        /* The `used` frames go smoothly into the `take` to play, and a frame more when it is long. */
        const uint32_t used = q->count > QUEUE_TARGET ? frames + 1 : q->count < frames ? q->count : frames;
        for (uint32_t i = 0; i < take; i++) {
            const uint32_t place = i * (used - 1) * 256 / (take > 1 ? take - 1 : 1);
            const uint32_t next = place >> 8, part = place & 255;
            const uint32_t at = (q->head + next) % QUEUE_FRAMES, after = (at + (next + 1 < used)) % QUEUE_FRAMES;
            sum[i * 2] += (q->pcm[at * 2] * (int32_t)(256 - part) + q->pcm[after * 2] * (int32_t)part) >> 8;
            sum[i * 2 + 1] += (q->pcm[at * 2 + 1] * (int32_t)(256 - part) + q->pcm[after * 2 + 1] * (int32_t)part) >> 8;
        }
        queue_drop(q, used);
    }
    LeaveCriticalSection(&g_lock);

    if (short_of_data) InterlockedIncrement64(&g_underruns);
    InterlockedExchange(&g_queued_now, (LONG)longest);
    for (uint32_t i = 0; i < frames * 2; i++) {
        const int32_t v = sum[i];
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}

#ifdef _WIN32
static unsigned __stdcall audio_thread(void *arg) {
    HANDLE ready = (HANDLE)arg;
    psp_name_host_thread("host audio");
    WAVEFORMATEX fmt = { 0 };
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = RATE;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = RATE * 4;

    HWAVEOUT dev;
    if (waveOutOpen(&dev, WAVE_MAPPER, &fmt, (DWORD_PTR)ready, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        fprintf(stderr, "audio: could not open the sound device; continuing without sound\n");
        return 0;
    }

    static int16_t pcm[MAX_BUFFERS][BUFFER_FRAMES * 2];
    static WAVEHDR hdr[MAX_BUFFERS];
    for (int i = 0; i < MAX_BUFFERS; i++) {
        hdr[i].lpData = (LPSTR)pcm[i];
        hdr[i].dwBufferLength = BUFFER_FRAMES * 4;
        waveOutPrepareHeader(dev, &hdr[i], sizeof hdr[i]);
        hdr[i].dwFlags |= WHDR_DONE;
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    int buffers = BUFFERS, dry = 0;
    ULONGLONG dry_ms = GetTickCount64();
    for (;;) {
        /* Every buffer back at once: the card had nothing left to play. Some devices need more than
         * 46 ms. Three times with under a second between them, as one hold-up of the computer must
         * not add delay for good. */
        int done = 0;
        for (int i = 0; i < buffers; i++) done += (hdr[i].dwFlags & WHDR_DONE) != 0;
        if (done == buffers && buffers < MAX_BUFFERS) {
            const ULONGLONG now = GetTickCount64();
            dry = now - dry_ms < 1000 ? dry + 1 : 1;
            dry_ms = now;
            if (dry == 3) {
                dry = 0;
                fprintf(stderr, "audio: the sound card ran dry; %d buffers now\n", ++buffers);
            }
        }
        for (int i = 0; i < buffers; i++) {
            if (!(hdr[i].dwFlags & WHDR_DONE)) continue;
            mix(pcm[i], BUFFER_FRAMES);
            hdr[i].dwFlags &= ~(DWORD)WHDR_DONE;
            waveOutWrite(dev, &hdr[i], sizeof hdr[i]);
        }
        WaitForSingleObject(ready, 20);
    }
}

void audio_out_start(void) {
    g_queue = (queue_t *)calloc(SLOTS, sizeof *g_queue);
    if (!g_queue) return;
    InitializeCriticalSection(&g_lock);
    HANDLE ready = CreateEventA(NULL, FALSE, FALSE, NULL);
    _beginthreadex(NULL, 0, audio_thread, ready, 0, NULL);
}
#else
/* Elsewhere SDL3 asks for sound when it needs it, and gets it a buffer at a time, as waveOut does
 * above. Small device buffers keep the delay near the Windows one. */
static void SDLCALL feed(void *user, SDL_AudioStream *stream, int wanted, int total) {
    (void)user; (void)total;
    static int16_t pcm[BUFFER_FRAMES * 2];
    for (; wanted > 0; wanted -= (int)sizeof pcm) {
        mix(pcm, BUFFER_FRAMES);
        SDL_PutAudioStreamData(stream, pcm, (int)sizeof pcm);
    }
}

void audio_out_start(void) {
    g_queue = (queue_t *)calloc(SLOTS, sizeof *g_queue);
    if (!g_queue) return;
    InitializeCriticalSection(&g_lock);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, RATE };
    SDL_AudioStream *s = SDL_InitSubSystem(SDL_INIT_AUDIO)
        ? SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL) : NULL;
    if (!s) { fprintf(stderr, "audio: could not open the sound device (%s); continuing without sound\n", SDL_GetError()); return; }
    SDL_ResumeAudioStreamDevice(s);
}
#endif

uint64_t audio_out_underruns(void) { return (uint64_t)g_underruns; }
double audio_out_queued_now(void) { return (double)g_queued_now * 1000.0 / RATE; }
void audio_out_song_frame(void) { g_song_seen_ms = GetTickCount64(); }
uint64_t audio_out_trims(void) { return (uint64_t)g_trims; }
