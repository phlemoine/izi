/*
 */
#ifndef __H_AUDIO_H
#define __H_AUDIO_H

//audio variables and types
//simple WAV header, ignores most fields
typedef struct __attribute__((packed)) {
uint8_t ignore_0[22];
uint16_t num_channels;
uint32_t sample_rate;
uint8_t ignore_1[6];
uint16_t bits_per_sample;
uint8_t ignore_2[4];
uint32_t data_size;
uint8_t data[];
} dumb_wav_header_t;


bool request_playback(char*);
void init_audio();

#endif
