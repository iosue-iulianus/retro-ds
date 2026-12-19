/* Video clips (issue #28): the last 15 or 30 seconds of both screens and
 * the game's sound, kept encoded in memory while a game plays; Save Clip
 * writes them out as an MP4. Android only (hardware H.264 and AAC through
 * the NDK's media codecs); elsewhere clip_available() is false and the rest
 * does nothing.
 *
 * The picture: each screen's picture is copied into a texture as it's
 * drawn (clip_grab, from ui.c, nothing read back to the CPU); about 30 times
 * a second of play both are drawn, stacked with the band the screenshots
 * have between them, onto the video encoder's own surface (clip_compose).
 * Time is the game's: it stands still while the game is paused. */
#ifndef RETRODS_CLIP_H
#define RETRODS_CLIP_H

#include <stdbool.h>
#include <stdint.h>

#define CLIP_BAND 24              /* the band between the screens, full size: the README's pictures' */
#define CLIP_BAND_RGB 0x2A2A2E    /* its colour */

bool clip_available(void);
/* a game starts (seconds 0: no clips); its sound: stereo 16 bit at
 * audioRate; the clip's frames a second: 30 or 60 */
void clip_start(int seconds, int audioRate, int fps);
void clip_stop(void);
bool clip_running(void);
/* the game ran this long (microseconds of play) */
void clip_advance(int64_t us);
/* the game's sound, as it goes to the speaker (before the volume) */
void clip_audio(const int16_t* stereo, int frames);

/* ui.c, at the start of a frame's drawing: 0 no clips, 1 recording, 2 a
 * clip frame is due this frame (every screen's picture wanted: one that
 * changed since it was last copied is drawn again for it) */
int clip_frame_mode(void);
/* ui.c: screen n's picture, at (x, y) w x h in the current GL surface's
 * own coordinates (from its bottom left), drawn and not yet presented */
void clip_grab(int screen, int x, int y, int w, int h);
/* screen n changed since its picture was last copied (drawn again on a frame that's due) */
bool clip_screen_stale(int screen);
/* ui.c, once every screen is drawn: the clip's frame, if one is due */
void clip_compose(int screens);

/* ui.c, with its own timing lines (every 300 frames): what recording cost
 * since the last call; forced: screens drawn again only for the clip */
void clip_log(int frames, int forced);

/* writes the last seconds to path (an .mp4) on a thread of its own: false
 * if there's nothing to write yet */
bool clip_save(const char* path);
/* a save finished since the last call: 1 written, -1 failed, 0 nothing new */
int clip_poll(char* path, int size);
/* screen n's place in a clip's frame, as shares of the frame from its top left (x, y, w, h, 0
 * to 1); false: no clip's layout yet (#170: a game's gallery plays the game's part of a clip) */
bool clip_screen_place(int screen, float out[4]);
/* how long the last clip written is, seconds */
double clip_saved_seconds(void);

#endif
