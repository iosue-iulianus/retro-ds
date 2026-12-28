/* Android's sound API, as much of it as src/mic.c uses (#268), for the desktop
 * Android build: stubs_mic.c is behind it. */
#ifndef STUB_AAUDIO_H
#define STUB_AAUDIO_H

#include <stdint.h>

typedef struct AAudioStream AAudioStream;
typedef struct AAudioStreamBuilder AAudioStreamBuilder;
typedef int32_t aaudio_result_t;
enum { AAUDIO_OK = 0, AAUDIO_DIRECTION_INPUT = 1, AAUDIO_FORMAT_PCM_I16 = 1, AAUDIO_PERFORMANCE_MODE_NONE = 10 };

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** b);
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder* b, int32_t v);
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder* b, int32_t v);
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder* b, int32_t v);
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder* b, int32_t v);
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder* b, int32_t v);
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder* b, AAudioStream** s);
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder* b);
int32_t AAudioStream_getSampleRate(AAudioStream* s);
int32_t AAudioStream_getChannelCount(AAudioStream* s);
int32_t AAudioStream_getFormat(AAudioStream* s);
aaudio_result_t AAudioStream_requestStart(AAudioStream* s);
aaudio_result_t AAudioStream_requestStop(AAudioStream* s);
aaudio_result_t AAudioStream_read(AAudioStream* s, void* to, int32_t frames, int64_t wait_ns);
aaudio_result_t AAudioStream_close(AAudioStream* s);

#endif
